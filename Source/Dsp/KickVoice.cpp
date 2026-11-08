#include "KickVoice.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace
{
    constexpr double kTwoPi = 6.28318530717958647692;
    constexpr float kSilenceThreshold = 1.0e-5f;   // About -100 dB
    constexpr float kAttackMs = 0.5f;              // Avoids a hard step at onset
    constexpr float kFastReleaseMs = 1.5f;         // Fade used when the voice is stolen
    constexpr int kReferenceNote = 36;             // C1: no pitch change with key tracking
    constexpr float kToneBypassHz = 19000.0f;      // Tone cutoffs at or above this skip the filter
    constexpr float kFilterEnvOctaves = 6.0f;      // Filter envelope depth at +/-1
    constexpr int kFilterUpdateInterval = 4;       // Samples between filter coefficient updates
    constexpr float kLoopFadeMs = 1.0f;            // Fade at the end of each loop
    constexpr float kLevelSmoothing = 0.002f;      // Per-sample step of live level changes (about 10 ms)
    constexpr float kDriveSmoothing = 0.002f;      // Same for drive
    constexpr float kCutoffSmoothing = 0.03f;      // Per update (every 4 samples) for live cutoff changes
    constexpr int kToneUpdateInterval = 4;

    // One glide step of a cutoff towards its target, in octaves (even speed across the range)
    float glideCutoff (float current, float target)
    {
        const float next = current * std::exp2 (std::log2 (target / current) * kCutoffSmoothing);
        return std::abs (next - target) < 0.5f ? target : next;
    }

    float dbToGain (float db)
    {
        return std::pow (10.0f, db / 20.0f);
    }

    // Host parameters do not always round-trip exactly (x1 can come back as x0.99999),
    // so scales this close to 1 are treated as exactly 1.
    float snapToUnity (float scale)
    {
        return std::fabs (scale - 1.0f) < 1.0e-3f ? 1.0f : scale;
    }

    // 4-point Hermite interpolation between x1 and x2.
    float hermite (float x0, float x1, float x2, float x3, float t)
    {
        const float c1 = 0.5f * (x2 - x0);
        const float c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
        const float c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
        return ((c3 * t + c2) * t + c1) * t + x1;
    }
}

void KickVoice::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    maxFreqHz = static_cast<float> (sampleRate * 0.45);
    toneFilter.prepare (sampleRate);
    clickHighpass.prepare (sampleRate);
    compressor.prepare (sampleRate);
    filter.prepare (sampleRate);
    filterEnvelope.prepare (sampleRate);
    ampEnvelope.prepare (sampleRate);
    releaseCoeff = exponentialDecayCoeff (kFastReleaseMs, sampleRate);
    active = false;
}

void KickVoice::trigger (const KickControls& controls, float velocity, int midiNote)
{
    const KickModelSpec& spec = getKickModelSpec (controls.model);

    float semitoneOffset = controls.tuneSemitones;
    if (controls.keyTracking)
        semitoneOffset += static_cast<float> (midiNote - kReferenceNote);

    sampleMode = (controls.model == KickModelId::Sample) || spec.usesBuiltInSample;
    const bool canPlay = sampleMode ? setUpSampleBody (spec, controls, semitoneOffset)
                                    : setUpSynthBody (spec, controls, semitoneOffset);
    if (! canPlay)
    {
        active = false;
        return;
    }

    setUpLayer (controls, semitoneOffset);

    pitchEnv = 1.0f;
    pitchEnvCoeff = exponentialDecayCoeff (spec.pitchEnvDecayMs * controls.pitchDecayScale, sampleRate);
    ampEnv = 1.0f;
    attackSamples = std::max (1, static_cast<int> (kAttackMs * 0.001 * sampleRate));
    sampleCounter = 0;

    // Click (level is set by the body set-up)
    clickType = spec.clickType;
    clickEnv = 1.0f;
    clickCoeff = exponentialDecayCoeff (spec.clickDecayMs, sampleRate);
    clickHighpass.setCutoff (spec.clickHighpassHz);
    clickHighpass.reset();
    noise.seed (0x9E3779B9u);   // Same seed every hit, like a sample: consistent attack

    // Output stage
    const float cutoff = spec.toneCutoffHz * std::pow (2.0f, controls.toneOctaves);
    toneEnabled = cutoff < std::min (maxFreqHz, kToneBypassHz);   // Fully open: bypass (keeps Sample transparent)
    toneFilter.setCutoff (cutoff, 0.707f);
    toneFilter.reset();
    toneCutoffHz = cutoff;
    toneCutoffTarget = cutoff;

    const float drive = std::clamp (spec.drive + controls.extraDrive, 0.0f, 1.0f);
    driveEnabled = drive > 0.0f;   // Zero drive must be fully transparent (Sample model)
    driveGain = 1.0f + drive * 8.0f;
    driveNormalise = 1.0f / std::tanh (driveGain);
    driveGainTarget = driveGain;
    driveNormaliseTarget = driveNormalise;

    lofiBits = spec.lofiBits;
    lofiLevels = (lofiBits > 0) ? std::pow (2.0f, static_cast<float> (lofiBits - 1)) : 0.0f;
    lofiPhaseIncrement = (lofiBits > 0) ? static_cast<float> (spec.lofiRateHz / sampleRate) : 1.0f;
    lofiPhase = 1.0f;
    lofiHeld = 0.0f;

    // Compression happens before level and velocity, so it sounds the same at any level.
    compressor.setAmount (controls.compressAmount);
    compressor.reset();

    // Filter: a fully open low-pass without envelope is skipped (keeps the default sound exact).
    const auto type = static_cast<MultiFilter::Type> (std::clamp (controls.filterType, 0, static_cast<int> (MultiFilter::Type::Count) - 1));
    const bool isLowPass = type == MultiFilter::Type::LP2 || type == MultiFilter::Type::LP1;
    filterEnabled = ! (isLowPass && controls.filterCutoffHz >= kToneBypassHz && std::abs (controls.filterEnvAmount) < 1.0e-3f);
    filterCutoffHz = controls.filterCutoffHz;
    filterCutoffTarget = filterCutoffHz;
    filterResonance = controls.filterResonance;
    filterResonanceTarget = filterResonance;
    filterEnvOctaves = controls.filterEnvAmount * kFilterEnvOctaves;
    filterUpdateCounter = 0;
    filter.setType (type);
    filter.reset();
    filterEnvelope.setSettings (controls.filterEnvelope);
    filterEnvelope.noteOn();

    ampEnvelope.setSettings (controls.ampEnvelope);
    ampEnvelope.noteOn();
    playingNote = midiNote;

    // Loop
    loopEnabled = controls.loopLengthMs > 0.0f;
    loopLengthSamples = std::max (2, static_cast<int> (controls.loopLengthMs * 0.001f * static_cast<float> (sampleRate)));
    loopFadeSamples = std::clamp (static_cast<int> (kLoopFadeMs * 0.001f * static_cast<float> (sampleRate)), 1, loopLengthSamples / 4 + 1);
    loopCounter = 0;
    loopGain = 1.0f;
    loopGainCoeff = (loopEnabled && controls.loopReleaseMs > 0.0f)
                  ? exponentialDecayCoeff (controls.loopReleaseMs / 6.9078f, sampleRate)
                  : 1.0f;   // No release: the loop runs until the note ends or a new kick comes in

    // Level and velocity
    velocityGain = 1.0f - controls.velocitySensitivity * (1.0f - std::clamp (velocity, 0.0f, 1.0f));
    outputGain = spec.outputGain * dbToGain (controls.levelDb) * velocityGain;
    outputGainTarget = outputGain;

    // Remembered for live timbre changes
    voiceSpec = &spec;
    lockedTimbre = controls.lockedTimbre;
    currentToneOctaves = controls.toneOctaves;
    currentExtraDrive = controls.extraDrive;
    currentCompress = controls.compressAmount;
    currentLevelDb = controls.levelDb;
    currentFilterType = controls.filterType;

    releasing = false;
    releaseGain = 1.0f;
    active = true;
}

bool KickVoice::setUpSynthBody (const KickModelSpec& spec, const KickControls& controls, float semitoneOffset)
{
    baseFreqHz = spec.baseFreqHz * std::pow (2.0f, semitoneOffset / 12.0f);
    pitchEnvSemitones = spec.pitchEnvSemitones * controls.pitchAmountScale;
    clickLevel = spec.clickLevel * controls.clickScale;

    // Waveshaping of the body (tanh, normalised so the peak stays at 1)
    shapeAmount = 1.0f + spec.waveShape * 5.0f;
    shapeNormalise = 1.0f / std::tanh (shapeAmount);

    // Amplitude envelope: decay60 / ln(1000) gives the time constant
    const float decay60Ms = spec.ampDecay60Ms * controls.decayScale;
    ampCoeff = exponentialDecayCoeff (decay60Ms / 6.9078f, sampleRate);

    phase = 0.0;
    return true;
}

void KickVoice::setUpLayer (const KickControls& controls, float semitoneOffset)
{
    layer = nullptr;
    layerGain = 0.0f;
    synthGain = 1.0f;
    layerFinished = true;

    const float mix = std::clamp (controls.layerMix, 0.0f, 1.0f);
    if (sampleMode || mix <= 0.0f || controls.layerSample == nullptr || controls.layerSample->data.size() < 4)
        return;

    layer = controls.layerSample;
    layerGain = mix;
    synthGain = 1.0f - mix;
    layerFinished = false;
    layerPosition = 0.0;

    // The layer follows Tune like a sampler (speed), but not the synth's pitch envelope.
    layerIncrement = (layer->sampleRate / sampleRate) * std::pow (2.0, static_cast<double> (semitoneOffset) / 12.0);

    // Decay below x1 shortens the layer the same way it shortens a sample.
    layerEnv = 1.0f;
    layerEnvCoeff = 1.0f;
    const float decayScale = snapToUnity (controls.decayScale);
    if (decayScale < 1.0f)
    {
        const double layerLengthMs = 1000.0 * static_cast<double> (layer->data.size() - 1) / layer->sampleRate;
        layerEnvCoeff = exponentialDecayCoeff (static_cast<float> (layerLengthMs) * decayScale / 6.9078f, sampleRate);
    }
}

float KickVoice::nextLayerSample()
{
    if (layerFinished)
        return 0.0f;

    if (layerPosition >= static_cast<double> (layer->data.size() - 1))
    {
        layerFinished = true;
        return 0.0f;
    }

    const float value = readSample (*layer, layerPosition) * layerEnv;
    layerPosition += layerIncrement;
    layerEnv *= layerEnvCoeff;
    return value;
}

bool KickVoice::setUpSampleBody (const KickModelSpec& spec, const KickControls& controls, float semitoneOffset)
{
    const auto& source = spec.usesBuiltInSample ? controls.builtInSampleA : controls.sample;
    if (source == nullptr || source->data.size() < 4)
        return false;

    sample = source;
    sampleB = nullptr;
    sampleGainA = 1.0f;
    sampleGainB = 0.0f;
    positionScaleB = 1.0;
    playLength = static_cast<double> (sample->data.size() - 1);

    // Optional second layer: the 707's kick 2, or layer B of the Sample model (linear crossfade).
    const auto& sourceB = spec.usesBuiltInSample ? controls.builtInSampleB : controls.sampleB;
    const float mix = std::clamp (spec.usesBuiltInSample ? controls.builtInMix : controls.sampleMix, 0.0f, 1.0f);
    if (mix > 0.0f && sourceB != nullptr && sourceB->data.size() >= 4)
    {
        sampleB = sourceB;
        sampleGainA = 1.0f - mix;
        sampleGainB = mix;
        positionScaleB = sampleB->sampleRate / sample->sampleRate;
        playLength = std::max (playLength, static_cast<double> (sampleB->data.size() - 1) / positionScaleB);
    }

    // Tune changes the playback speed, like a vintage sampler.
    sampleIncrement = (sample->sampleRate / sampleRate) * std::pow (2.0, static_cast<double> (semitoneOffset) / 12.0);

    // Knobs at x1 leave the sample untouched; the spec gives the amount reached at x2.
    pitchEnvSemitones = spec.pitchEnvSemitones * (snapToUnity (controls.pitchAmountScale) - 1.0f);
    clickLevel = spec.clickLevel * std::max (0.0f, snapToUnity (controls.clickScale) - 1.0f);

    // Decay can only shorten the sample: below x1, it fades out over a fraction of its length.
    const float decayScale = snapToUnity (controls.decayScale);
    if (decayScale < 1.0f)
    {
        const double sampleLengthMs = 1000.0 * playLength / sample->sampleRate;
        const float decay60Ms = static_cast<float> (sampleLengthMs) * decayScale;
        ampCoeff = exponentialDecayCoeff (decay60Ms / 6.9078f, sampleRate);
    }
    else
    {
        ampCoeff = 1.0f;
    }

    samplePosition = 0.0;
    sampleFinished = false;
    return true;
}

void KickVoice::updateTimbre (const KickControls& live)
{
    if (! active || voiceSpec == nullptr)
        return;

    const auto& spec = *voiceSpec;
    const auto isFree = [this] (std::uint32_t bit) { return (lockedTimbre & bit) == 0; };

    if (isFree (TimbreLock::tone) && live.toneOctaves != currentToneOctaves)
    {
        currentToneOctaves = live.toneOctaves;
        toneCutoffTarget = spec.toneCutoffHz * std::pow (2.0f, currentToneOctaves);
        toneEnabled = toneEnabled || toneCutoffTarget < std::min (maxFreqHz, kToneBypassHz);   // Never cut off mid-note
    }

    if (isFree (TimbreLock::drive) && live.extraDrive != currentExtraDrive)
    {
        currentExtraDrive = live.extraDrive;
        const float drive = std::clamp (spec.drive + currentExtraDrive, 0.0f, 1.0f);
        if (! driveEnabled && drive > 0.0f)
        {
            // Turning drive on mid-note: start from no drive (gain 1) and glide up.
            driveEnabled = true;
            driveGain = 1.0f;
            driveNormalise = 1.0f / std::tanh (1.0f);
        }
        driveGainTarget = 1.0f + drive * 8.0f;
        driveNormaliseTarget = 1.0f / std::tanh (driveGainTarget);
    }

    if (isFree (TimbreLock::compress) && live.compressAmount != currentCompress)
    {
        currentCompress = live.compressAmount;
        compressor.setAmount (currentCompress);
    }

    if (isFree (TimbreLock::level) && live.levelDb != currentLevelDb)
    {
        currentLevelDb = live.levelDb;
        outputGainTarget = spec.outputGain * dbToGain (currentLevelDb) * velocityGain;
    }

    // Filter: the type stays the trigger's; cutoff, resonance and envelope depth follow.
    bool filterChanged = false;
    if (isFree (TimbreLock::filterFreq) && live.filterCutoffHz != filterCutoffTarget)
    {
        filterCutoffTarget = live.filterCutoffHz;   // filterCutoffHz glides to it
        filterChanged = true;
    }
    if (isFree (TimbreLock::filterReso) && live.filterResonance != filterResonanceTarget)
    {
        filterResonanceTarget = live.filterResonance;   // filterResonance glides to it
        filterChanged = true;
    }
    if (isFree (TimbreLock::filterEnv) && live.filterEnvAmount * kFilterEnvOctaves != filterEnvOctaves)
    {
        filterEnvOctaves = live.filterEnvAmount * kFilterEnvOctaves;
        filterChanged = true;
    }

    if (filterChanged)
    {
        const auto type = static_cast<MultiFilter::Type> (std::clamp (currentFilterType, 0, static_cast<int> (MultiFilter::Type::Count) - 1));
        const bool isLowPass = type == MultiFilter::Type::LP2 || type == MultiFilter::Type::LP1;
        const bool wasEnabled = filterEnabled;
        filterEnabled = ! (isLowPass && filterCutoffTarget >= kToneBypassHz && filterCutoffHz >= kToneBypassHz
                           && std::abs (filterEnvOctaves) < 1.0e-3f * kFilterEnvOctaves);
        if (filterEnabled && ! wasEnabled)
            filter.reset();
        filterUpdateCounter = 0;   // New coefficients on the next sample
    }
}

void KickVoice::restartBody()
{
    // Body, click and layer start again; the tone, filter, compressor and the
    // envelopes keep running, so the repeats flow through the same processing.
    phase = 0.0;
    samplePosition = 0.0;
    sampleFinished = false;
    pitchEnv = 1.0f;
    ampEnv = 1.0f;
    sampleCounter = 0;

    clickEnv = 1.0f;
    clickHighpass.reset();
    noise.seed (0x9E3779B9u);

    if (layer != nullptr)
    {
        layerPosition = 0.0;
        layerEnv = 1.0f;
        layerFinished = false;
    }
}

void KickVoice::noteOff (int note)
{
    if (active && note == playingNote)
    {
        ampEnvelope.noteOff();
        filterEnvelope.noteOff();
    }
}

void KickVoice::beginFastRelease()
{
    if (active)
        releasing = true;
}

bool KickVoice::isActive() const
{
    return active;
}

void KickVoice::render (float* output, int numSamples)
{
    for (int i = 0; i < numSamples && active; ++i)
        output[i] += renderSample();
}

float KickVoice::nextSynthBody()
{
    // Body oscillator with exponential pitch drop
    const float freq = std::min (baseFreqHz * std::exp2 (pitchEnvSemitones * pitchEnv / 12.0f), maxFreqHz);

    phase += static_cast<double> (freq) / sampleRate;
    if (phase >= 1.0)
        phase -= 1.0;

    const float sine = static_cast<float> (std::sin (kTwoPi * phase));
    return std::tanh (shapeAmount * sine) * shapeNormalise;
}

float KickVoice::readSample (const KickSample& source, double position)
{
    const auto& data = source.data;
    if (position < 0.0 || position >= static_cast<double> (data.size() - 1))
        return 0.0f;

    const auto index = static_cast<size_t> (position);
    const float t = static_cast<float> (position - static_cast<double> (index));
    const float x0 = (index > 0) ? data[index - 1] : data[index];
    const float x1 = data[index];
    const float x2 = data[index + 1];
    const float x3 = (index + 2 < data.size()) ? data[index + 2] : x2;

    return hermite (x0, x1, x2, x3, t);
}

float KickVoice::nextSampleBody()
{
    if (samplePosition >= playLength)
    {
        sampleFinished = true;
        return 0.0f;
    }

    float value = readSample (*sample, samplePosition);
    if (sampleB != nullptr)
        value = sampleGainA * value + sampleGainB * readSample (*sampleB, samplePosition * positionScaleB);

    // The pitch envelope bends the playback speed.
    samplePosition += sampleIncrement * std::exp2 (static_cast<double> (pitchEnvSemitones * pitchEnv) / 12.0);

    return value;
}

float KickVoice::renderSample()
{
    // Loop: fade out just before the end of the loop, then start the kick again.
    float loopFade = 1.0f;
    if (loopEnabled)
    {
        if (loopCounter >= loopLengthSamples)
        {
            loopCounter = 0;
            restartBody();
        }

        const int remaining = loopLengthSamples - loopCounter;
        if (remaining < loopFadeSamples)
            loopFade = static_cast<float> (remaining) / static_cast<float> (loopFadeSamples);
        ++loopCounter;
    }

    const float body = sampleMode ? nextSampleBody() : nextSynthBody();
    pitchEnv *= pitchEnvCoeff;

    const float attackGain = std::min (1.0f, static_cast<float> (sampleCounter) / static_cast<float> (attackSamples));
    ++sampleCounter;

    float x = body * ampEnv * attackGain;
    ampEnv *= ampCoeff;

    if (layer != nullptr)
        x = synthGain * x + layerGain * nextLayerSample() * attackGain;

    x *= loopFade;

    // Attack click
    if (clickEnv > kSilenceThreshold)
    {
        float clickSource = 0.0f;
        switch (clickType)
        {
            case ClickType::Pulse:         clickSource = clickEnv; break;
            case ClickType::Noise:         clickSource = noise.next() * clickEnv; break;
            case ClickType::PulseAndNoise: clickSource = 0.6f * clickEnv + 0.4f * noise.next() * clickEnv; break;
        }

        x += clickHighpass.process (clickSource) * clickLevel;
        clickEnv *= clickCoeff;
    }

    // Tone, drive, lo-fi (live changes glide to their targets)
    if (toneEnabled)
    {
        if (toneCutoffHz != toneCutoffTarget && toneUpdateCounter-- <= 0)
        {
            toneUpdateCounter = kToneUpdateInterval - 1;
            toneCutoffHz = glideCutoff (toneCutoffHz, toneCutoffTarget);
            toneFilter.setCutoff (toneCutoffHz, 0.707f);
        }
        x = toneFilter.process (x);
    }

    if (driveEnabled)
    {
        if (driveGain != driveGainTarget)
        {
            driveGain += (driveGainTarget - driveGain) * kDriveSmoothing;
            driveNormalise += (driveNormaliseTarget - driveNormalise) * kDriveSmoothing;
            if (std::abs (driveGainTarget - driveGain) < 1.0e-4f)
            {
                driveGain = driveGainTarget;
                driveNormalise = driveNormaliseTarget;
            }
        }
        x = std::tanh (driveGain * x) * driveNormalise;
    }

    if (lofiBits > 0)
    {
        lofiPhase += lofiPhaseIncrement;
        if (lofiPhase >= 1.0f)
        {
            lofiPhase -= 1.0f;
            lofiHeld = std::round (x * lofiLevels) / lofiLevels;
        }
        x = lofiHeld;
    }

    x = compressor.process (x);

    if (filterEnabled)
    {
        const float envelope = filterEnvelope.next();
        if (filterUpdateCounter-- <= 0)
        {
            filterUpdateCounter = kFilterUpdateInterval - 1;
            if (filterCutoffHz != filterCutoffTarget)
                filterCutoffHz = glideCutoff (filterCutoffHz, filterCutoffTarget);
            if (filterResonance != filterResonanceTarget)
            {
                filterResonance += (filterResonanceTarget - filterResonance) * kCutoffSmoothing;
                if (std::abs (filterResonanceTarget - filterResonance) < 1.0e-4f)
                    filterResonance = filterResonanceTarget;
            }
            filter.setCutoff (filterCutoffHz * std::exp2 (filterEnvOctaves * envelope), filterResonance);
        }
        x = filter.process (x);
    }

    x *= ampEnvelope.next();
    outputGain += (outputGainTarget - outputGain) * kLevelSmoothing;
    x *= outputGain;

    // Loop release: the repeats fade out, then the voice ends.
    if (loopEnabled)
    {
        x *= loopGain;
        loopGain *= loopGainCoeff;
        if (loopGain < kSilenceThreshold)
            active = false;
    }

    // Voice stealing fade
    if (releasing)
    {
        x *= releaseGain;
        releaseGain *= releaseCoeff;
        if (releaseGain < kSilenceThreshold)
            active = false;
    }

    const bool bodyDone = sampleMode ? (sampleFinished || ampEnv < kSilenceThreshold)
                                     : (ampEnv < kSilenceThreshold && (layer == nullptr || layerFinished));
    if ((bodyDone && clickEnv < kSilenceThreshold && ! loopEnabled) || ! ampEnvelope.isActive())
        active = false;

    return x;
}
