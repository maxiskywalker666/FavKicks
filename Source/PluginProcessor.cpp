#include "PluginProcessor.h"

#include <limits>

#include "Parameters.h"
#include "PluginEditor.h"

#include "BinaryData.h"
#include "Dsp/SampleAlign.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr double kMaxSampleSeconds = 10.0;
    constexpr const char* kSamplePathProperty = "samplePath";     // Sessions before kicks: SAMPLE tab, layer A
    constexpr const char* kSamplePathBProperty = "samplePathB";   // Sessions before kicks: SAMPLE tab, layer B
    constexpr const char* kActiveTabProperty = "activeTab";       // Sessions before kicks: selected saved tab
    constexpr const char* kBpmFollowsHostProperty = "bpmFollowsHost";
    const juce::Identifier kSequenceType ("Sequence");
    const juce::Identifier kPatternProperty ("pattern");
    const juce::Identifier kKicksType ("Kicks");
    const juce::Identifier kPatternsType ("Patterns");
    const juce::Identifier kScratchType ("Scratch");
    const juce::Identifier kEditType ("Edit");
    const juce::Identifier kIdProperty ("id");
    const juce::Identifier kActiveProperty ("active");
    const juce::Identifier kActiveModifiedProperty ("activeModified");
    const juce::Identifier kScratchModelProperty ("scratchModel");
    const juce::Identifier kSampleDraftProperty ("sampleDraft");
    const juce::Identifier kModelProperty ("model");
    const char* const kLayerPathProperties[] = { "layerA", "layerB" };

    constexpr int kTimerMs = 10;              // Pattern changes at the loop end need a quick look
    constexpr int kHousekeepingTicks = 10;    // Every 100 ms
    constexpr double kSwitchWindow = 0.45;    // Steps before the loop end where a queued pattern takes over

    constexpr int kTimbreChunk = 32;          // Samples between live timbre updates while the sequencer plays
    constexpr double kPitchBendRange = 0.10;        // ±10 % of the tempo, like LePlayer
    constexpr double kPitchBendRampSeconds = 0.8;   // Time to reach the full bend, like LePlayer
    constexpr double kHoldGapSeconds = 0.05;  // A knob still for longer than this is recorded as held

    constexpr std::uint32_t kAllTimbreLocks = TimbreLock::tone | TimbreLock::drive | TimbreLock::compress | TimbreLock::level
                                            | TimbreLock::filterFreq | TimbreLock::filterReso | TimbreLock::filterEnv;

    // TimbreLock bit of a lockable control, 0 for controls set at trigger time only
    std::uint32_t timbreLockFor (int param)
    {
        switch (param)
        {
            case NoteLocks::tone:       return TimbreLock::tone;
            case NoteLocks::drive:      return TimbreLock::drive;
            case NoteLocks::compress:   return TimbreLock::compress;
            case NoteLocks::level:      return TimbreLock::level;
            case NoteLocks::filterFreq: return TimbreLock::filterFreq;
            case NoteLocks::filterReso: return TimbreLock::filterReso;
            case NoteLocks::filterEnv:  return TimbreLock::filterEnv;
            default:                    return 0;
        }
    }

    // Sets a parameter as one gesture, only if it changes.
    void setParameterValue (juce::AudioProcessorValueTreeState& state, const char* paramId, float value)
    {
        auto* param = state.getParameter (paramId);
        if (param == nullptr)
            return;

        const float normalised = param->convertTo0to1 (value);
        if (std::abs (param->getValue() - normalised) < 1.0e-7f)
            return;

        param->beginChangeGesture();
        param->setValueNotifyingHost (normalised);
        param->endChangeGesture();
    }
}

FavKicksProcessor::FavKicksProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      // State tree type kept from the KickLab days so older sessions still load
      parameters (*this, nullptr, "KickLabState", createParameterLayout()),
      kickLibrary ([this] (const juce::File& file) { return readSampleFile (file); })
{
    modelParam = parameters.getRawParameterValue (ParamIds::model);
    for (int i = 0; i < NoteLocks::numParams; ++i)
        soundParams[static_cast<size_t> (i)] = parameters.getRawParameterValue (NoteLocks::getParamId (i));
    for (int i = 0; i < KickParams::numParams; ++i)
        kickParams[static_cast<size_t> (i)] = parameters.getRawParameterValue (KickParams::getParamId (i));
    noteLocksParam = parameters.getRawParameterValue (ParamIds::noteLocks);
    seqLengthParam = parameters.getRawParameterValue (ParamIds::seqLength);
    seqShuffleParam = parameters.getRawParameterValue (ParamIds::seqShuffle);
    loopSyncParam = parameters.getRawParameterValue (ParamIds::loopSync);
    bpmParam = parameters.getRawParameterValue (ParamIds::bpm);
    keyTrackingParam = parameters.getRawParameterValue (ParamIds::keyTracking);
    volumeParam = parameters.getRawParameterValue (ParamIds::volume);
    muteParam = parameters.getRawParameterValue (ParamIds::mute);

    for (const auto* id : { ParamIds::bpm, ParamIds::seqLength, ParamIds::seqShuffle, ParamIds::noteLocks })
        parameters.addParameterListener (id, this);

    formatManager.registerBasicFormats();
    loadBuiltInSamples();

    // A new kick: every control at its default (the model's original sound)
    for (int i = 0; i < KickParams::numParams; ++i)
        if (auto* param = parameters.getParameter (KickParams::getParamId (i)))
            defaultKick.values[static_cast<size_t> (i)] = param->convertFrom0to1 (param->getDefaultValue());

    for (size_t m = 0; m < kNumModels; ++m)
    {
        scratchKicks[m] = defaultKick;
        scratchKicks[m].model = static_cast<int> (m);
    }
    scratchModel = juce::jlimit (0, getNumKickModels() - 1, juce::roundToInt (modelParam->load()));

    loadSlotsFromDisk();
    kickLibrary.loadFromDisk (defaultKick);
    patternLibrary.loadFromDisk();
    publishActiveKick();
    startTimer (kTimerMs);
}

FavKicksProcessor::~FavKicksProcessor()
{
    for (const auto* id : { ParamIds::bpm, ParamIds::seqLength, ParamIds::seqShuffle, ParamIds::noteLocks })
        parameters.removeParameterListener (id, this);
    stopTimer();
}

void FavKicksProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    currentSampleRate = sampleRate;
    bandAnalyzer.prepare (sampleRate);
    sequencer.prepare (sampleRate);
    sequencerWasRunning = false;
    volumeGain.reset (sampleRate, 0.02);
    volumeGain.setCurrentAndTargetValue (getVolumeGain());
}

float FavKicksProcessor::getVolumeGain() const
{
    const float db = volumeParam->load();
    if (muteParam->load() >= 0.5f || db <= ParamIds::volumeOffDb + 0.05f)
        return 0.0f;
    return juce::Decibels::decibelsToGain (db);
}

void FavKicksProcessor::releaseResources()
{
}

bool FavKicksProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void FavKicksProcessor::applySoundValues (KickControls& c, const SoundValues& v, bool loopSync) const
{
    c.tuneSemitones = v[NoteLocks::tune];
    c.decayScale = v[NoteLocks::decay];
    c.clickScale = v[NoteLocks::click];
    c.toneOctaves = v[NoteLocks::tone];
    c.extraDrive = v[NoteLocks::drive];
    c.levelDb = v[NoteLocks::level];
    c.compressAmount = v[NoteLocks::compress];

    c.ampEnvelope = { v[NoteLocks::ampAttack], v[NoteLocks::ampDecay], v[NoteLocks::ampSustain], v[NoteLocks::ampRelease] };
    c.filterType = static_cast<int> (v[NoteLocks::filterType]);
    c.filterCutoffHz = v[NoteLocks::filterFreq];
    c.filterResonance = v[NoteLocks::filterReso];
    c.filterEnvAmount = v[NoteLocks::filterEnv];
    c.filterEnvelope = { v[NoteLocks::filterAttack], v[NoteLocks::filterDecay], v[NoteLocks::filterSustain], v[NoteLocks::filterRelease] };

    if (loopSync)
    {
        // Synced: a note division of the tempo in use
        const int division = juce::roundToInt (v[NoteLocks::loopDivision]);
        const double bpm = juce::jlimit (20.0, 400.0, static_cast<double> (getCurrentTempo()));
        c.loopLengthMs = static_cast<float> (LoopDivisions::getBeats (division) * 60000.0 / bpm);
    }
    else
    {
        const float loopMs = v[NoteLocks::loopLength];
        c.loopLengthMs = loopMs >= ParamIds::loopLengthOffMs - 0.05f ? 0.0f : loopMs;
    }

    const float loopReleaseMs = v[NoteLocks::loopRelease];
    c.loopReleaseMs = loopReleaseMs >= ParamIds::loopReleaseOffMs - 0.05f ? 0.0f : loopReleaseMs;

    // Crossfades: each depends on the model that plays
    c.sampleMix = v[NoteLocks::sampleBlend];
    c.builtInMix = (c.model == KickModelId::TR707) ? v[NoteLocks::kick707Mix] : 0.0f;
    switch (c.model)
    {
        case KickModelId::TR808: c.layerMix = v[NoteLocks::blend808]; break;
        case KickModelId::TR909: c.layerMix = v[NoteLocks::blend909]; break;
        case KickModelId::TR606: c.layerMix = v[NoteLocks::blend606]; break;
        case KickModelId::LinnDrum:
        case KickModelId::TR707:
        case KickModelId::Sample:
        case KickModelId::Count:
        default:                 c.layerMix = 0.0f; break;
    }
}

void FavKicksProcessor::assignSamples (KickControls& c, const std::shared_ptr<const KickSample>& layerA,
                                       const std::shared_ptr<const KickSample>& layerB) const
{
    // Layer A is the Sample model's first layer, or the sample layered with a synth model.
    if (c.model == KickModelId::Sample)
    {
        c.sample = layerA;
        c.sampleB = layerB;
        c.layerSample = nullptr;
    }
    else
    {
        c.sample = nullptr;
        c.sampleB = nullptr;
        c.layerSample = modelHasSlot (static_cast<int> (c.model)) ? layerA : nullptr;
    }

    if (c.model == KickModelId::LinnDrum)
    {
        c.builtInSampleA = builtInSampleLinnDrum;
        c.builtInSampleB = nullptr;
    }
    else
    {
        c.builtInSampleA = builtInSample707Kick1;
        c.builtInSampleB = builtInSample707Kick2;
    }
}

void FavKicksProcessor::startNote (int note, float velocity, const KickControls& baseControls, int step, double automationPosition)
{
    visualizerFeed.hits.fetch_add (1);
    if (step < 0)
    {
        // Played notes (not sequencer steps) select the P-LOCK note in the editor.
        lastPlayedNote.store (note);
        noteOnCount.fetch_add (1);
    }

    // Locks on top of the base sound: the note's (P-LOCK on), then the step's.
    const bool useNote = noteLocksParam->load() > 0.5f && audioThreadNoteLocks != nullptr && audioThreadNoteLocks->locks.hasAnyLock (note);
    const bool useStep = step >= 0 && audioThreadStepLocks != nullptr && audioThreadStepLocks->locks.hasAnyLock (step);

    KickControls locked = baseControls;
    auto values = baseSoundValues;
    bool loopSync = loopSyncParam->load() > 0.5f;

    // Another kick: its own model, samples and settings replace the playing kick's.
    const auto playKick = [&] (const NoteSource& source)
    {
        locked.model = static_cast<KickModelId> (source.model);
        assignSamples (locked, source.layerA, source.layerB);
        values = source.values;
        loopSync = source.loopSync;
        locked.lockedTimbre = kAllTimbreLocks;   // The playing kick's live timbre is not this one's
    };

    // Order: base sound (or the pattern's kick change), automation, the note's locks, the step's locks.
    bool changedKick = false;
    if (audioThreadKickLane != nullptr && automationPosition >= 0.0)
    {
        const auto& lane = *audioThreadKickLane;
        const int index = findKickChange (lane.changes.data(), lane.count, automationPosition, automationLoopSteps);
        if (index >= 0 && lane.sources[static_cast<size_t> (index)].model >= 0)
        {
            playKick (lane.sources[static_cast<size_t> (index)]);
            changedKick = true;
        }
    }

    const auto beforeAutomation = values;
    applyAutomation (values, automationPosition);
    const bool automated = values != beforeAutomation;
    if (! useNote && ! useStep && ! automated && ! changedKick)
    {
        engine.noteOn (note, velocity);
        return;
    }

    const auto applyLocks = [&] (const PublishedLocks& table, int index)
    {
        const auto& source = table.sources[static_cast<size_t> (index)];
        if (source.model >= 0)
            playKick (source);

        for (int i = 0; i < NoteLocks::numParams; ++i)
        {
            if (! table.locks.has (index, i))
                continue;

            values[static_cast<size_t> (i)] = table.locks.get (index, i);
            locked.lockedTimbre |= timbreLockFor (i);   // Live automation leaves it alone
        }
    };

    if (useNote)
        applyLocks (*audioThreadNoteLocks, note);
    if (useStep)
        applyLocks (*audioThreadStepLocks, step);
    applySoundValues (locked, values, loopSync);

    engine.setControls (locked);
    engine.noteOn (note, velocity);
    engine.setControls (baseControls);   // The voice captured its controls at trigger time
}

KickControls FavKicksProcessor::readControls()
{
    KickControls c;
    c.model = static_cast<KickModelId> (juce::jlimit (0, getNumKickModels() - 1,
                                                      static_cast<int> (modelParam->load())));
    c.keyTracking = keyTrackingParam->load() > 0.5f && noteLocksParam->load() <= 0.5f;   // P-LOCK replaces key tracking

    for (size_t i = 0; i < baseSoundValues.size(); ++i)
        baseSoundValues[i] = soundParams[i]->load();
    applySoundValues (c, baseSoundValues, loopSyncParam->load() > 0.5f);

    // Pick up edited note locks; if the lock is busy, keep the previous ones for this block.
    {
        const juce::SpinLock::ScopedTryLockType lock (noteLockLock);
        if (lock.isLocked())
        {
            audioThreadNoteLocks = publishedNoteLocks;
            audioThreadStepLocks = publishedStepLocks;
            audioThreadKickLane = publishedKickLane;
        }
    }

    // Pick up newly loaded samples; if the lock is busy, keep the previous ones for this block.
    {
        const juce::SpinLock::ScopedTryLockType lock (sampleLock);
        if (lock.isLocked())
        {
            audioThreadLayerA = currentLayerA;
            audioThreadLayerB = currentLayerB;
        }
    }
    assignSamples (c, audioThreadLayerA, audioThreadLayerB);

    return c;
}

void FavKicksProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    float* mono = buffer.getWritePointer (0);

    // Automation is read and recorded under its lock for the whole block. If the message
    // thread holds it (a rare edit), this block plays without automation.
    const juce::SpinLock::ScopedTryLockType automationLock (automation.getLock());
    automationAvailable = automationLock.isLocked();

    const KickControls baseControls = readControls();
    engine.setControls (baseControls);

    if (auditionReleasePending.exchange (false))
        engine.noteOff (36);

    if (auditionPending.exchange (false))
        startNote (36, 1.0f, baseControls, -1, automationPositionAt (0));

    readHostTempo();
    const int numSequencerEvents = renderSequencer (numSamples);
    recordAutomation (numSamples);
    publishAutomationForEditor();

    // Live timbre for the playing voices: base values, with the automation under the playhead.
    // While the sequencer plays, it is refreshed every kTimbreChunk samples (smooth automation).
    updateLiveTimbre (baseControls, 0);

    // Sample-accurate events: host MIDI and sequencer steps, merged in time order
    int position = 0;
    const auto renderUpTo = [&] (int eventPos)
    {
        eventPos = juce::jlimit (0, numSamples, eventPos);
        while (position < eventPos)
        {
            const int chunkEnd = sequencerRunningNow ? juce::jmin (eventPos, (position / kTimbreChunk + 1) * kTimbreChunk) : eventPos;
            if (sequencerRunningNow && position > 0 && position % kTimbreChunk == 0)
                updateLiveTimbre (baseControls, position);

            engine.render (mono + position, chunkEnd - position);
            position = chunkEnd;
        }
    };

    int nextSequencerEvent = 0;
    const auto playSequencerEventsUpTo = [&] (int limit)
    {
        while (nextSequencerEvent < numSequencerEvents && sequencerEvents[static_cast<size_t> (nextSequencerEvent)].samplePosition <= limit)
        {
            const auto& event = sequencerEvents[static_cast<size_t> (nextSequencerEvent++)];
            renderUpTo (event.samplePosition);
            if (event.noteOn)
                startNote (36, 1.0f, baseControls, event.step, static_cast<double> (event.step));   // The step's own point, not a rounded time
            else
                engine.noteOff (36);
        }
    };

    for (const auto metadata : midiMessages)
    {
        playSequencerEventsUpTo (metadata.samplePosition);
        renderUpTo (metadata.samplePosition);

        const auto message = metadata.getMessage();
        if (message.isNoteOn())
            startNote (message.getNoteNumber(), message.getFloatVelocity(), baseControls, -1, automationPositionAt (metadata.samplePosition));
        else if (message.isNoteOff())
            engine.noteOff (message.getNoteNumber());
        else if (message.isAllNotesOff() || message.isAllSoundOff())
            engine.allNotesOff();
        else if (message.isPitchWheel())
        {
            // Pitch wheel: bends the sequencer tempo, centred = no bend
            const double wheel = (message.getPitchWheelValue() - 8192) / 8192.0;
            bendTarget.store (juce::jlimit (-1.0, 1.0, wheel) * kPitchBendRange);
            bendSnap.store (true);
        }
    }
    playSequencerEventsUpTo (numSamples);

    if (position < numSamples)
        engine.render (mono + position, numSamples - position);

    updateVisualizerFeed (mono, numSamples);   // Before the volume: the arcs show the kick itself

    // Master volume, last in the chain
    volumeGain.setTargetValue (getVolumeGain());
    if (volumeGain.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
            mono[i] *= volumeGain.getNextValue();
    }
    else
    {
        juce::FloatVectorOperations::multiply (mono, volumeGain.getTargetValue(), numSamples);
    }

    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);
}

void FavKicksProcessor::updateVisualizerFeed (const float* samples, int numSamples)
{
    float peak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
        peak = std::max (peak, std::abs (samples[i]));

    std::array<float, BandAnalyzer::kNumBands> bands {};
    bandAnalyzer.process (samples, numSamples, bands);

    visualizerFeed.level.store (peak);
    for (size_t b = 0; b < bands.size(); ++b)
        visualizerFeed.bandRms[b].store (bands[b]);
}

VisualizerFeed& FavKicksProcessor::getVisualizerFeed()
{
    return visualizerFeed;
}

void FavKicksProcessor::requestAuditionHit()
{
    auditionPending.store (true);
}

void FavKicksProcessor::requestAuditionRelease()
{
    auditionReleasePending.store (true);
}

void FavKicksProcessor::setPlayerRunning (bool shouldRun)
{
    playerRunning.store (shouldRun);
}

bool FavKicksProcessor::isPlayerRunning() const
{
    return playerRunning.load();
}

void FavKicksProcessor::cueDown()
{
    if (playerRunning.load())
    {
        // Playing: stop and go back to the cue point
        playerRunning.store (false);
        pendingSeek.store (0.0);   // The cue point is the start of the pattern
        cuePreviewing.store (false);
        return;
    }

    // Paused: plays from the start while CUE is held
    pendingSeek.store (0.0);   // The cue point is the start of the pattern
    playerRunning.store (true);
    cuePreviewing.store (true);
}

bool FavKicksProcessor::isCuePreviewing() const
{
    return cuePreviewing.load();
}

void FavKicksProcessor::keepPlayingAfterCue()
{
    cuePreviewing.store (false);   // Releasing CUE no longer stops
    playerRunning.store (true);
}

void FavKicksProcessor::cueUp()
{
    if (! cuePreviewing.exchange (false))
        return;

    playerRunning.store (false);
    pendingSeek.store (0.0);   // The cue point is the start of the pattern
}

void FavKicksProcessor::startPitchBend (int direction)
{
    bendTarget.store (direction > 0 ? kPitchBendRange : (direction < 0 ? -kPitchBendRange : 0.0));
}

void FavKicksProcessor::stopPitchBend()
{
    bendTarget.store (0.0);
    bendSnap.store (true);   // Released: straight back to the tempo
}

double FavKicksProcessor::getCurrentPitchBend() const
{
    return bendPublished.load();
}

void FavKicksProcessor::updatePitchBend (int numSamples)
{
    const double target = bendTarget.load();
    if (bendSnap.exchange (false))
    {
        bendAmount = target;
    }
    else if (! juce::approximatelyEqual (bendAmount, target))
    {
        // Reversing (- to + or + to -): drop the old bend at once and ramp from no bend,
        // instead of ramping back through it first
        if (bendAmount * target < 0.0)
            bendAmount = 0.0;

        // Gradual, like a CDJ: the full range takes kPitchBendRampSeconds
        const double step = kPitchBendRange / kPitchBendRampSeconds * static_cast<double> (numSamples) / currentSampleRate;
        bendAmount = bendAmount < target ? juce::jmin (target, bendAmount + step) : juce::jmax (target, bendAmount - step);
    }

    bendPublished.store (bendAmount);
}

void FavKicksProcessor::readHostTempo()
{
    hostIsPlaying = false;
    if (auto* hostPlayHead = getPlayHead())
    {
        if (const auto position = hostPlayHead->getPosition())
        {
            if (const auto bpm = position->getBpm())
                hostBpm.store (static_cast<float> (*bpm));

            if (position->getIsPlaying())
            {
                if (const auto ppq = position->getPpqPosition())
                {
                    hostIsPlaying = true;
                    hostPpq = *ppq;
                }
            }
        }
    }
}

bool FavKicksProcessor::isBpmFollowingHost() const
{
    return bpmFollowsHost.load();
}

void FavKicksProcessor::setBpmFollowsHost (bool shouldFollow)
{
    bpmFollowsHost.store (shouldFollow);
}

float FavKicksProcessor::getHostBpm() const
{
    return hostBpm.load();
}

float FavKicksProcessor::getCurrentTempo() const
{
    const float host = hostBpm.load();
    return (bpmFollowsHost.load() && host > 0.0f) ? host : bpmParam->load();
}

int FavKicksProcessor::renderSequencer (int numSamples)
{
    auto* events = sequencerEvents.data();
    const int maxEvents = static_cast<int> (sequencerEvents.size());

    // In a host the sequencer follows the transport; the standalone app has none.
    const bool standalone = wrapperType == wrapperType_Standalone;
    const bool running = playerRunning.load() && (standalone || hostIsPlaying);

    // A cue jump requested by the editor: back to the start of the pattern
    const double seek = pendingSeek.exchange (-1.0);
    if (seek >= 0.0)
    {
        sequencer.setFreePosition (seek);
        sequencer.setOrigin (0);
    }

    updatePitchBend (numSamples);

    sequencerRunningNow = running;
    automationLoopSteps = juce::jlimit (1, Automation::kMaxSteps, juce::roundToInt (seqLengthParam->load()));
    if (! running)
    {
        sequencerWasRunning = false;
        pendingOriginLoop.store (0);
        pendingOriginRebase.store (0);
        currentStep.store (-1);
        playheadPosition.store (-1.0);
        return sequencer.stop (events, maxEvents);
    }

    sequencerWasRunning = true;   // Resumes where it was paused (CUE moves the position)

    const bool freeRunning = standalone || ! hostIsPlaying;

    // A new pattern starts at the end of the loop that was playing: its step 0 goes there.
    if (const int oldLoop = pendingOriginLoop.exchange (0); oldLoop > 0)
    {
        const double start = freeRunning ? sequencer.getFreePosition() : hostPpq * 4.0;
        const auto origin = sequencer.getOrigin();
        const auto loops = static_cast<long long> (std::round ((start - static_cast<double> (origin)) / oldLoop));
        sequencer.setOrigin (origin + loops * oldLoop);
    }

    // A pattern switched mid-loop carries on from the same step: its step 0 is the start
    // of the loop that was playing.
    if (const int oldLoop = pendingOriginRebase.exchange (0); oldLoop > 0)
    {
        const double start = freeRunning ? sequencer.getFreePosition() : hostPpq * 4.0;
        const auto origin = sequencer.getOrigin();
        const auto loops = static_cast<long long> (std::floor ((start - static_cast<double> (origin)) / oldLoop));
        sequencer.setOrigin (origin + loops * oldLoop);
    }

    StepSequencer::Settings settings;
    settings.pattern = stepPattern.load();
    settings.length = juce::roundToInt (seqLengthParam->load());
    settings.shuffle = seqShuffleParam->load();
    settings.bpm = juce::jlimit (20.0, 400.0, static_cast<double> (getCurrentTempo()));

    if (freeRunning)
        settings.bpm *= 1.0 + bendAmount;   // Pitch bend only moves the free-running sequencer

    const int count = freeRunning ? sequencer.processFree (settings, numSamples, events, maxEvents)
                                  : sequencer.processSynced (settings, hostPpq, numSamples, events, maxEvents);
    currentStep.store (sequencer.getCurrentStep());
    playheadPosition.store (sequencer.getPatternPosition());
    return count;
}

double FavKicksProcessor::automationPositionAt (int samplePosition) const
{
    if (! sequencerRunningNow)
        return -1.0;

    return sequencer.getPatternPosition() + static_cast<double> (samplePosition) / sequencer.getSamplesPerStep();
}

void FavKicksProcessor::applyAutomation (SoundValues& values, double position) const
{
    if (position < 0.0)
        return;

    const auto touched = touchedParams.load();
    for (int i = 0; i < NoteLocks::numParams; ++i)
    {
        float value = 0.0f;
        if ((touched & (1u << i)) == 0 && automationAvailable && automation.getAt (i, position, automationLoopSteps, value))
            values[static_cast<size_t> (i)] = value;
    }
}

void FavKicksProcessor::updateLiveTimbre (const KickControls& baseControls, int samplePosition)
{
    auto liveValues = baseSoundValues;
    applyAutomation (liveValues, automationPositionAt (samplePosition));
    KickControls live = baseControls;
    applySoundValues (live, liveValues, loopSyncParam->load() > 0.5f);
    engine.updateTimbre (live);
}

void FavKicksProcessor::recordAutomation (int numSamples)
{
    // Breakpoints follow the gesture: one where the value changes, and one before it when
    // the value was held (so a held knob stays flat instead of ramping to the next move).
    // Each block also erases the old breakpoints it passes over, which overwrites them.
    const auto touched = touchedParams.load();
    const bool canRecord = sequencerRunningNow && recordArmed.load() && automationAvailable;
    const double samplesPerStep = sequencer.getSamplesPerStep();
    const double start = sequencer.getPatternPosition();   // In steps from the pattern's start
    const double end = start + static_cast<double> (numSamples) / samplesPerStep;
    const auto loop = static_cast<double> (automationLoopSteps);
    const double holdGap = kHoldGapSeconds * currentSampleRate / samplesPerStep;

    const auto wrap = [loop] (double position)
    {
        const double wrapped = std::fmod (position, loop);
        return wrapped < 0.0 ? wrapped + loop : wrapped;
    };

    const auto eraseSpan = [&] (int param)
    {
        const double from = wrap (start);
        const double to = from + juce::jmin (end - start, loop);
        if (to <= loop)
        {
            automation.erase (param, from, to);
        }
        else
        {
            automation.erase (param, from, loop);
            automation.erase (param, 0.0, to - loop);
        }
    };

    for (int i = 0; i < NoteLocks::numParams; ++i)
    {
        auto& pass = recordPasses[static_cast<size_t> (i)];
        const bool recording = canRecord && (touched & (1u << i)) != 0;

        if (! recording)
        {
            // End of a pass: the last value holds until here.
            if (pass.active && sequencerRunningNow && automationAvailable)
                automation.add (i, wrap (start), pass.lastValue);
            pass.active = false;
            continue;
        }

        const float value = baseSoundValues[static_cast<size_t> (i)];
        eraseSpan (i);
        automationRecorded.store (true);

        if (! pass.active)
        {
            automation.add (i, wrap (start), value);
            pass = { true, value, start, start };
        }
        else if (! juce::approximatelyEqual (value, pass.lastValue))
        {
            if (start - pass.lastChange > holdGap)
                automation.add (i, wrap (pass.previousBlock), pass.lastValue);

            automation.add (i, wrap (start), value);
            pass.lastValue = value;
            pass.lastChange = start;
        }

        pass.previousBlock = start;
    }
}

void FavKicksProcessor::publishAutomationForEditor()
{
    if (! automationAvailable)
        return;

    const double position = sequencerRunningNow ? sequencer.getPatternPosition() : -1.0;
    for (int i = 0; i < NoteLocks::numParams; ++i)
    {
        float value = 0.0f;
        const bool exists = automation.hasAny (i);
        automationExists[static_cast<size_t> (i)].store (exists);
        automationNow[static_cast<size_t> (i)].store ((exists && position >= 0.0 && automation.getAt (i, position, automationLoopSteps, value))
                                                          ? value : std::numeric_limits<float>::quiet_NaN());
    }
}

bool FavKicksProcessor::isStepOn (int step) const
{
    return step >= 0 && step < StepSequencer::kNumSteps && ((stepPattern.load() >> step) & 1u) != 0;
}

int FavKicksProcessor::getSequenceLength() const
{
    return juce::roundToInt (seqLengthParam->load());
}

void FavKicksProcessor::setRecordArmed (bool shouldRecord)
{
    recordArmed.store (shouldRecord);
}

bool FavKicksProcessor::isRecordArmed() const
{
    return recordArmed.load();
}

void FavKicksProcessor::setParamTouched (int param, bool isTouched)
{
    if (param < 0 || param >= NoteLocks::numParams)
        return;

    if (isTouched)
        touchedParams.fetch_or (1u << param);
    else
        touchedParams.fetch_and (~(1u << param));
}

bool FavKicksProcessor::hasAutomation (int param) const
{
    return param >= 0 && param < NoteLocks::numParams && automationExists[static_cast<size_t> (param)].load();
}

bool FavKicksProcessor::getAutomatedValueNow (int param, float& value) const
{
    if (param < 0 || param >= NoteLocks::numParams)
        return false;

    const float now = automationNow[static_cast<size_t> (param)].load();
    if (std::isnan (now))
        return false;

    value = now;
    return true;
}

void FavKicksProcessor::clearAutomation (int param)
{
    if (param < 0 || param >= NoteLocks::numParams)
        return;

    const juce::SpinLock::ScopedLockType lock (automation.getLock());
    if (automation.hasAny (param))
        markPatternEdited();
    automation.clear (param);
    automationExists[static_cast<size_t> (param)].store (false);
    automationNow[static_cast<size_t> (param)].store (std::numeric_limits<float>::quiet_NaN());
}

void FavKicksProcessor::clearAllAutomation()
{
    for (int i = 0; i < NoteLocks::numParams; ++i)
        clearAutomation (i);
}

void FavKicksProcessor::syncAutomationLength()
{
    const int length = getSequenceLength();
    if (length > lastSequenceLength)
    {
        {
            const juce::SpinLock::ScopedLockType lock (automation.getLock());
            automation.extend (lastSequenceLength, length);
        }
        extendKickChanges (lastSequenceLength, length);
    }
    lastSequenceLength = length;
}

void FavKicksProcessor::setStepOn (int step, bool shouldBeOn)
{
    if (step < 0 || step >= StepSequencer::kNumSteps || isStepOn (step) == shouldBeOn)
        return;

    const auto bit = std::uint64_t { 1 } << step;
    if (shouldBeOn)
        stepPattern.fetch_or (bit);
    else
        stepPattern.fetch_and (~bit);
    markPatternEdited();
}

int FavKicksProcessor::getCurrentStep() const
{
    return currentStep.load();
}

std::shared_ptr<const KickSample> FavKicksProcessor::readMonoSample (juce::AudioFormatReader& reader) const
{
    if (reader.lengthInSamples <= 0 || reader.sampleRate <= 0.0 || reader.numChannels == 0)
        return nullptr;

    const auto maxLength = static_cast<juce::int64> (kMaxSampleSeconds * reader.sampleRate);
    const int numSamples = static_cast<int> (juce::jmin (reader.lengthInSamples, maxLength));
    const int numChannels = static_cast<int> (reader.numChannels);

    juce::AudioBuffer<float> fileBuffer (numChannels, numSamples);
    if (! reader.read (&fileBuffer, 0, numSamples, 0, true, true))
        return nullptr;

    // Mix down to mono
    auto newSample = std::make_shared<KickSample>();
    newSample->sampleRate = reader.sampleRate;
    newSample->data.assign (static_cast<size_t> (numSamples), 0.0f);

    const float channelGain = 1.0f / static_cast<float> (numChannels);
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float* source = fileBuffer.getReadPointer (ch);
        for (int i = 0; i < numSamples; ++i)
            newSample->data[static_cast<size_t> (i)] += source[i] * channelGain;
    }

    return newSample;
}

std::shared_ptr<KickSample> FavKicksProcessor::readEmbeddedWav (const void* data, int size) const
{
    auto stream = std::make_unique<juce::MemoryInputStream> (data, static_cast<size_t> (size), false);
    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::AudioFormatReader> reader (wavFormat.createReaderFor (stream.release(), true));

    if (reader == nullptr)
        return nullptr;

    const auto decoded = readMonoSample (*reader);
    return decoded != nullptr ? std::make_shared<KickSample> (*decoded) : nullptr;
}

void FavKicksProcessor::loadBuiltInSamples()
{
    auto kick1 = readEmbeddedWav (BinaryData::TR707Kick_wav, BinaryData::TR707Kick_wavSize);
    auto kick2 = readEmbeddedWav (BinaryData::TR707Kick2_wav, BinaryData::TR707Kick2_wavSize);
    jassert (kick1 != nullptr && kick2 != nullptr);   // An embedded 707 sample could not be decoded

    // Line kick 2 up with kick 1 so the crossfade does not phase.
    if (kick1 != nullptr && kick2 != nullptr)
        kick2->data = alignToReference (kick1->data, kick2->data, 256);

    builtInSample707Kick1 = kick1;
    builtInSample707Kick2 = kick2;

    builtInSampleLinnDrum = readEmbeddedWav (BinaryData::LinnDrumKick_wav, BinaryData::LinnDrumKick_wavSize);
    jassert (builtInSampleLinnDrum != nullptr);   // The embedded LinnDrum sample could not be decoded
}

std::shared_ptr<const KickSample> FavKicksProcessor::readSampleFile (const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    return reader != nullptr ? readMonoSample (*reader) : nullptr;
}

// --- Kicks

KickSettings* FavKicksProcessor::activeKickSettings()
{
    if (auto* kick = kickLibrary.getCurrent (activeKick))
        return kick;
    return &scratchKicks[static_cast<size_t> (scratchModel)];
}

const KickSettings* FavKicksProcessor::activeKickSettings() const
{
    if (const auto* kick = kickLibrary.getCurrent (activeKick))
        return kick;
    return &scratchKicks[static_cast<size_t> (scratchModel)];
}

const KickSettings* FavKicksProcessor::findKick (int model, int savedIndex) const
{
    if (savedIndex >= 0)
        return kickLibrary.getCurrent (savedIndex);
    if (model < 0 || model >= static_cast<int> (kNumModels))
        return nullptr;
    return &scratchKicks[static_cast<size_t> (model)];
}

KickSettings FavKicksProcessor::readLiveKick() const
{
    auto kick = *activeKickSettings();
    kick.model = juce::jlimit (0, getNumKickModels() - 1, juce::roundToInt (modelParam->load()));
    for (size_t i = 0; i < kickParams.size(); ++i)
        kick.values[i] = kickParams[i]->load();
    return kick;
}

void FavKicksProcessor::captureActiveKick()
{
    const int model = juce::jlimit (0, getNumKickModels() - 1, juce::roundToInt (modelParam->load()));

    // The model changed from outside (host automation) while a model key plays: that
    // model's key takes over, with its own samples.
    if (activeKick == kScratchKick && model != scratchModel)
    {
        scratchModel = model;
        publishActiveKick();
    }

    auto* kick = activeKickSettings();
    kick->model = model;
    for (size_t i = 0; i < kickParams.size(); ++i)
        kick->values[i] = kickParams[i]->load();
}

void FavKicksProcessor::applyKickToParameters (const KickSettings& settings)
{
    setParameterValue (parameters, ParamIds::model, static_cast<float> (settings.model));
    for (int i = 0; i < KickParams::numParams; ++i)
        setParameterValue (parameters, KickParams::getParamId (i), settings.values[static_cast<size_t> (i)]);
}

void FavKicksProcessor::switchToKick (int savedIndex, int model)
{
    captureActiveKick();

    activeKick = (savedIndex >= 0 && savedIndex < kickLibrary.getNumKicks()) ? savedIndex : kScratchKick;
    if (activeKick == kScratchKick)
        scratchModel = juce::jlimit (0, getNumKickModels() - 1, model);

    const auto settings = *activeKickSettings();
    publishActiveKick();
    applyKickToParameters (settings);
    lastCapturedValues = settings.values;
}

int FavKicksProcessor::getNumSavedKicks() const
{
    return kickLibrary.getNumKicks();
}

juce::String FavKicksProcessor::getSavedKickName (int index) const
{
    return kickLibrary.getName (index);
}

int FavKicksProcessor::getSavedKickModel (int index) const
{
    if (index == activeKick)
        return juce::roundToInt (modelParam->load());
    const auto* kick = kickLibrary.getCurrent (index);
    return kick != nullptr ? kick->model : -1;
}

bool FavKicksProcessor::isSavedKickModified (int index) const
{
    if (index >= 0 && index == activeKick)
    {
        const auto* saved = kickLibrary.getSaved (index);
        return saved != nullptr && ! readLiveKick().sameSoundAs (*saved);
    }
    return kickLibrary.isModified (index);
}

int FavKicksProcessor::getActiveKick() const
{
    return activeKick;
}

void FavKicksProcessor::selectScratchKick (int model)
{
    switchToKick (kScratchKick, model);
}

void FavKicksProcessor::selectSavedKick (int index)
{
    switchToKick (index, scratchModel);
}

int FavKicksProcessor::saveKickAs (const juce::String& name)
{
    captureActiveKick();
    const auto settings = *activeKickSettings();
    const int index = kickLibrary.add (name, settings);
    if (index < 0)
        return -1;

    // The edits went into the new kick: a saved kick it came from goes back to its saved
    // state, and the Sample draft closes.
    if (activeKick >= 0)
        kickLibrary.revert (activeKick);
    else if (scratchModel == static_cast<int> (KickModelId::Sample))
        resetSampleDraft();

    activeKick = index;
    publishActiveKick();
    return index;
}

bool FavKicksProcessor::saveActiveKick()
{
    if (activeKick < 0)
        return false;

    captureActiveKick();
    const bool saved = kickLibrary.save (activeKick);
    publishActiveKick();
    return saved;
}

void FavKicksProcessor::revertActiveKick()
{
    if (activeKick < 0)
        return;

    kickLibrary.revert (activeKick);
    const auto settings = *activeKickSettings();
    publishActiveKick();
    applyKickToParameters (settings);
    lastCapturedValues = settings.values;
}

void FavKicksProcessor::renameSavedKick (int index, const juce::String& newName)
{
    kickLibrary.rename (index, newName);
}

void FavKicksProcessor::deleteSavedKick (int index)
{
    if (index < 0 || index >= kickLibrary.getNumKicks())
        return;

    // Deleting the playing kick: its model key takes over with the same sound.
    if (index == activeKick)
    {
        captureActiveKick();
        auto settings = *activeKickSettings();
        scratchModel = settings.model;
        auto& scratch = scratchKicks[static_cast<size_t> (scratchModel)];
        const auto slotLayers = scratch.layers;
        const auto slotNames = scratch.layerNames;
        const auto slotFiles = scratch.layerFiles;
        scratch.values = settings.values;
        if (modelHasSlot (scratchModel))
        {
            // The model key's layered sample is shared by every instance: it stays.
            scratch.layers = slotLayers;
            scratch.layerNames = slotNames;
            scratch.layerFiles = slotFiles;
        }
        else
        {
            scratch.layers = settings.layers;
            scratch.layerNames = settings.layerNames;
            scratch.layerFiles = settings.layerFiles;
        }
        activeKick = kScratchKick;
        if (scratchModel == static_cast<int> (KickModelId::Sample))
            sampleDraftOpen = true;   // The deleted kick's sound stays, as an unsaved Sample tab
    }
    else if (activeKick > index)
    {
        --activeKick;
    }

    kickLibrary.remove (index);
    publishActiveKick();
}

bool FavKicksProcessor::isSampleDraftOpen() const
{
    // Also open when the Sample model plays without a saved kick (host automation, old sessions)
    return sampleDraftOpen || (activeKick == kScratchKick && scratchModel == static_cast<int> (KickModelId::Sample));
}

bool FavKicksProcessor::isSampleDraftModified() const
{
    const auto sampleModel = static_cast<size_t> (KickModelId::Sample);
    const bool playing = activeKick == kScratchKick && scratchModel == static_cast<int> (KickModelId::Sample);
    const auto draft = playing ? readLiveKick() : scratchKicks[sampleModel];

    auto fresh = defaultKick;
    fresh.model = static_cast<int> (KickModelId::Sample);
    return ! draft.sameSoundAs (fresh);
}

void FavKicksProcessor::resetSampleDraft()
{
    auto& draft = scratchKicks[static_cast<size_t> (KickModelId::Sample)];
    draft = defaultKick;
    draft.model = static_cast<int> (KickModelId::Sample);
    sampleDraftOpen = false;
}

void FavKicksProcessor::openSampleDraft()
{
    if (! isSampleDraftOpen())
    {
        kickBeforeDraft = activeKick;
        modelBeforeDraft = scratchModel;
        resetSampleDraft();
    }

    sampleDraftOpen = true;
    switchToKick (kScratchKick, static_cast<int> (KickModelId::Sample));
}

void FavKicksProcessor::closeSampleDraft()
{
    const bool wasPlaying = activeKick == kScratchKick && scratchModel == static_cast<int> (KickModelId::Sample);
    if (wasPlaying)
    {
        // Back to the kick played before, or the first model key
        const bool savedStillThere = kickBeforeDraft >= 0 && kickBeforeDraft < kickLibrary.getNumKicks();
        const int model = modelBeforeDraft != static_cast<int> (KickModelId::Sample) ? modelBeforeDraft : 0;
        switchToKick (savedStillThere ? kickBeforeDraft : kScratchKick, model);
    }

    resetSampleDraft();
    publishActiveKick();
}

bool FavKicksProcessor::modelHasSlot (int modelIndex)
{
    return ParamIds::blendParamForModel (modelIndex) != nullptr;
}

bool FavKicksProcessor::loadKickLayer (int layer, const juce::File& file)
{
    if (layer < 0 || layer >= KickSettings::kNumLayers)
        return false;

    captureActiveKick();
    auto* kick = activeKickSettings();
    const bool isSample = kick->model == static_cast<int> (KickModelId::Sample);
    if (! isSample && (layer != 0 || ! modelHasSlot (kick->model)))
        return false;

    auto sample = readSampleFile (file);
    if (sample == nullptr)
        return false;

    // A synth model key's layered sample is kept for every instance.
    if (activeKick == kScratchKick && ! isSample)
        storeSlotFile (kick->model, file);

    const auto index = static_cast<size_t> (layer);
    kick->layers[index] = std::move (sample);
    kick->layerNames[index] = file.getFileName();
    kick->layerFiles[index] = file;
    publishActiveKick();
    return true;
}

void FavKicksProcessor::clearKickLayer (int layer)
{
    if (layer < 0 || layer >= KickSettings::kNumLayers)
        return;

    auto* kick = activeKickSettings();
    const auto index = static_cast<size_t> (layer);
    kick->layers[index] = nullptr;
    kick->layerNames[index].clear();
    kick->layerFiles[index] = juce::File();

    if (activeKick == kScratchKick && kick->model != static_cast<int> (KickModelId::Sample))
        if (const auto slotFile = findSlotFile (kick->model); slotFile.existsAsFile())
            slotFile.deleteFile();

    publishActiveKick();
}

bool FavKicksProcessor::hasKickLayer (int layer) const
{
    return layer >= 0 && layer < KickSettings::kNumLayers && activeKickSettings()->layers[static_cast<size_t> (layer)] != nullptr;
}

juce::String FavKicksProcessor::getKickLayerName (int layer) const
{
    if (layer < 0 || layer >= KickSettings::kNumLayers)
        return {};
    return activeKickSettings()->layerNames[static_cast<size_t> (layer)];
}

bool FavKicksProcessor::hasKickLayerOf (int model, int savedIndex, int layer) const
{
    const auto* kick = findKick (model, savedIndex);
    return kick != nullptr && layer >= 0 && layer < KickSettings::kNumLayers && kick->layers[static_cast<size_t> (layer)] != nullptr;
}

juce::String FavKicksProcessor::getKickLayerNameOf (int model, int savedIndex, int layer) const
{
    const auto* kick = findKick (model, savedIndex);
    return (kick != nullptr && layer >= 0 && layer < KickSettings::kNumLayers) ? kick->layerNames[static_cast<size_t> (layer)] : juce::String();
}

void FavKicksProcessor::retainSample (const std::shared_ptr<const KickSample>& sample)
{
    if (sample != nullptr && std::find (retainedSamples.begin(), retainedSamples.end(), sample) == retainedSamples.end())
        retainedSamples.push_back (sample);
}

void FavKicksProcessor::publishActiveKick()
{
    const auto* kick = activeKickSettings();
    auto layerA = kick->layers[0];
    auto layerB = kick->layers[1];
    retainSample (layerA);
    retainSample (layerB);

    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        currentLayerA = std::move (layerA);
        currentLayerB = std::move (layerB);
    }

    publishNoteLocks();   // Notes playing a kick follow its new samples and settings
}

// --- Model key slots (the layered sample of each synth model, shared by every instance)

juce::File FavKicksProcessor::getSlotFolder()
{
    return KickLibrary::getAppDataFolder().getChildFile ("Slots");
}

juce::String FavKicksProcessor::getSlotKey (int modelIndex)
{
    // File-safe model name, e.g. "TR-808" -> "TR808"
    return juce::String (getKickModelSpec (modelIndex).name).retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
}

juce::File FavKicksProcessor::findSlotFile (int modelIndex)
{
    // A slot file is stored as "<key>__<original file name>".
    const auto prefix = getSlotKey (modelIndex) + "__";
    for (const auto& entry : juce::RangedDirectoryIterator (getSlotFolder(), false, prefix + "*", juce::File::findFiles))
        return entry.getFile();

    return {};
}

void FavKicksProcessor::loadSlotsFromDisk()
{
    for (int model = 0; model < static_cast<int> (kNumModels); ++model)
    {
        if (! modelHasSlot (model))
            continue;

        const auto file = findSlotFile (model);
        if (! file.existsAsFile())
            continue;

        if (auto sample = readSampleFile (file))
        {
            auto& kick = scratchKicks[static_cast<size_t> (model)];
            kick.layers[0] = sample;
            kick.layerNames[0] = file.getFileName().fromFirstOccurrenceOf ("__", false, false);
            kick.layerFiles[0] = file;
        }
    }
}

bool FavKicksProcessor::storeSlotFile (int modelIndex, const juce::File& file)
{
    // Keep a copy on disk, replacing the previous one of this model.
    const auto folder = getSlotFolder();
    folder.createDirectory();
    const auto copy = folder.getChildFile (getSlotKey (modelIndex) + "__" + file.getFileName());
    if (copy == file)
        return true;

    if (const auto previous = findSlotFile (modelIndex); previous.existsAsFile())
        previous.deleteFile();

    if (! file.copyFileTo (copy))
    {
        DBG ("FavKicks: could not copy the slot sample to " + copy.getFullPathName());
        return false;
    }
    return true;
}

// --- Patterns

PatternData FavKicksProcessor::capturePattern()
{
    PatternData data;
    data.steps = stepPattern.load();
    data.length = getSequenceLength();
    data.shuffle = seqShuffleParam->load();
    data.noteLockMode = noteLocksParam->load() > 0.5f;
    data.noteLocks = noteLocks;
    data.stepLocks = stepLocks;
    data.kickChanges = kickChanges;

    const juce::SpinLock::ScopedLockType lock (automation.getLock());
    data.automation = automation.toValueTree();
    return data;
}

void FavKicksProcessor::applyPattern (const PatternData& data)
{
    applyingPattern.store (true);

    stepPattern.store (data.steps);
    lastSequenceLength = data.length;   // The pattern's automation already fits its length
    setParameterValue (parameters, ParamIds::seqLength, static_cast<float> (data.length));
    setParameterValue (parameters, ParamIds::seqShuffle, data.shuffle);
    setParameterValue (parameters, ParamIds::noteLocks, data.noteLockMode ? 1.0f : 0.0f);

    noteLocks = data.noteLocks;
    stepLocks = data.stepLocks;
    kickChanges = data.kickChanges;
    publishNoteLocks();

    {
        const juce::SpinLock::ScopedLockType lock (automation.getLock());
        automation.loadFrom (data.automation);
        for (int i = 0; i < NoteLocks::numParams; ++i)
            automationExists[static_cast<size_t> (i)].store (automation.hasAny (i));
    }

    applyingPattern.store (false);
}

void FavKicksProcessor::switchToPattern (int index)
{
    if (index < 0 || index >= patternLibrary.getNumPatterns())
        index = kScratchPattern;

    // The outgoing pattern keeps its edits (still pending for a saved one).
    const auto outgoing = capturePattern();
    if (activePattern == kScratchPattern)
        scratchPattern = outgoing;
    else
        patternLibrary.setCurrent (activePattern, outgoing, isPatternModified (activePattern));

    activePattern = index;
    queuedPattern = kNoPattern;
    activePatternStartsModified = index >= 0 && patternLibrary.isModified (index);
    applyPattern (index == kScratchPattern ? scratchPattern : *patternLibrary.getCurrent (index));
    cleanRevision = patternRevision.load();
}

void FavKicksProcessor::markPatternEdited()
{
    patternRevision.fetch_add (1);
}

void FavKicksProcessor::checkQueuedPattern()
{
    if (queuedPattern == kNoPattern)
        return;

    const double position = playheadPosition.load();
    if (position < 0.0)
    {
        // Stopped meanwhile: right away, from the start
        switchToPattern (queuedPattern);
        pendingSeek.store (0.0);
        return;
    }

    // On the last step of the loop (past any shuffle), the next pattern takes over.
    const int length = juce::jmax (1, getSequenceLength());
    double local = std::fmod (position, static_cast<double> (length));
    if (local < 0.0)
        local += static_cast<double> (length);
    if (local < static_cast<double> (length) - kSwitchWindow)
        return;

    pendingOriginLoop.store (length);
    switchToPattern (queuedPattern);
}

int FavKicksProcessor::getNumSavedPatterns() const
{
    return patternLibrary.getNumPatterns();
}

juce::String FavKicksProcessor::getSavedPatternName (int index) const
{
    return patternLibrary.getName (index);
}

bool FavKicksProcessor::isPatternModified (int index) const
{
    if (index == kScratchPattern)
        return false;
    if (index == activePattern)
        return activePatternStartsModified || patternRevision.load() != cleanRevision;
    return patternLibrary.isModified (index);
}

int FavKicksProcessor::getActivePattern() const
{
    return activePattern;
}

int FavKicksProcessor::getQueuedPattern() const
{
    return queuedPattern;
}

void FavKicksProcessor::selectPattern (int index)
{
    if (index != kScratchPattern && (index < 0 || index >= patternLibrary.getNumPatterns()))
        return;

    if (index == activePattern)
    {
        queuedPattern = kNoPattern;   // Changed one's mind: stay on this one
        return;
    }

    if (playheadPosition.load() < 0.0)
    {
        // Stopped: right away, from the start
        switchToPattern (index);
        pendingSeek.store (0.0);
        return;
    }

    queuedPattern = index;
}

void FavKicksProcessor::selectPatternNow (int index)
{
    if (index != kScratchPattern && (index < 0 || index >= patternLibrary.getNumPatterns()))
        return;

    if (playheadPosition.load() < 0.0)
    {
        selectPattern (index);
        return;
    }

    // Playing: the new pattern takes over right away, from the step under the playhead.
    if (index != activePattern)
    {
        pendingOriginRebase.store (juce::jmax (1, getSequenceLength()));
        switchToPattern (index);
    }
    queuedPattern = kNoPattern;
}

int FavKicksProcessor::savePatternAs (const juce::String& name)
{
    const auto data = capturePattern();
    const int index = patternLibrary.add (name, data);
    if (index < 0)
        return -1;

    // The edits went into the new pattern: the one it came from keeps its saved state.
    if (activePattern == kScratchPattern)
        scratchPattern = data;
    else
        patternLibrary.revert (activePattern);

    activePattern = index;
    activePatternStartsModified = false;
    cleanRevision = patternRevision.load();
    return index;
}

bool FavKicksProcessor::saveActivePattern()
{
    if (activePattern < 0)
        return false;

    const bool saved = patternLibrary.save (activePattern, capturePattern());
    if (saved)
    {
        activePatternStartsModified = false;
        cleanRevision = patternRevision.load();
    }
    return saved;
}

void FavKicksProcessor::revertActivePattern()
{
    if (activePattern < 0)
        return;

    patternLibrary.revert (activePattern);
    applyPattern (*patternLibrary.getSaved (activePattern));
    activePatternStartsModified = false;
    cleanRevision = patternRevision.load();
}

void FavKicksProcessor::renameSavedPattern (int index, const juce::String& newName)
{
    patternLibrary.rename (index, newName);
}

void FavKicksProcessor::deleteSavedPattern (int index)
{
    if (index < 0 || index >= patternLibrary.getNumPatterns())
        return;

    if (queuedPattern == index)
        queuedPattern = kNoPattern;
    else if (queuedPattern > index)
        --queuedPattern;

    // Deleting the playing pattern: PATTERN takes over with the same content.
    if (activePattern == index)
    {
        scratchPattern = capturePattern();
        activePattern = kScratchPattern;
        activePatternStartsModified = false;
    }
    else if (activePattern > index)
    {
        --activePattern;
    }

    patternLibrary.remove (index);
}

// --- Kick changes

int FavKicksProcessor::findKickChange (const KickChange* changes, int count, double position, int loopSteps)
{
    // The last change at or before the position, around the loop (changes are sorted by step).
    const auto loop = static_cast<double> (juce::jmax (1, loopSteps));
    double wrapped = std::fmod (position, loop);
    if (wrapped < 0.0)
        wrapped += loop;

    int found = -1;
    int last = -1;
    for (int i = 0; i < count; ++i)
    {
        if (changes[i].step >= loopSteps)
            break;   // Beyond a shortened loop

        last = i;
        if (static_cast<double> (changes[i].step) <= wrapped + 1.0e-6)
            found = i;
    }

    return found >= 0 ? found : last;
}

std::shared_ptr<const FavKicksProcessor::PublishedKickLane> FavKicksProcessor::makePublishedKickLane() const
{
    auto lane = std::make_shared<PublishedKickLane>();
    const auto live = readLiveKick();

    for (const auto& change : kickChanges)
    {
        if (lane->count >= static_cast<int> (lane->changes.size()))
            break;

        const auto index = static_cast<size_t> (lane->count++);
        lane->changes[index] = change;
        if (! change.isDefault)
            resolveKick (change.model, change.kickId, live, lane->sources[index]);   // A deleted kick plays the default
    }

    return lane;
}

bool FavKicksProcessor::recordKickChange (int model, int savedIndex)
{
    const double position = playheadPosition.load();
    if (position < 0.0)
        return false;

    // At the nearest step: a change made just after a beat still lands on it
    const int length = juce::jmax (1, getSequenceLength());
    const int step = ((juce::roundToInt (position) % length) + length) % length;

    KickChange change;
    change.step = step;
    const bool isActive = savedIndex >= 0 ? savedIndex == activeKick
                                          : (activeKick == kScratchKick && model == scratchModel);
    if (isActive)
    {
        change.isDefault = true;
    }
    else if (savedIndex >= 0)
    {
        const auto* kick = kickLibrary.getCurrent (savedIndex);
        if (kick == nullptr)
            return false;
        change.model = kick->model;
        change.kickId = kickLibrary.getId (savedIndex);
    }
    else
    {
        change.model = juce::jlimit (0, getNumKickModels() - 1, model);
    }

    // One change per step: the new one replaces what was there
    kickChanges.erase (std::remove_if (kickChanges.begin(), kickChanges.end(), [step] (const KickChange& c) { return c.step == step; }),
                       kickChanges.end());
    kickChanges.push_back (change);
    std::sort (kickChanges.begin(), kickChanges.end(), [] (const KickChange& a, const KickChange& b) { return a.step < b.step; });

    publishNoteLocks();
    markPatternEdited();
    return true;
}

void FavKicksProcessor::clearKickChanges()
{
    if (kickChanges.empty())
        return;

    kickChanges.clear();
    publishNoteLocks();
    markPatternEdited();
}

bool FavKicksProcessor::hasKickChanges() const
{
    return ! kickChanges.empty();
}

bool FavKicksProcessor::getKickChangeNow (int& model, int& savedIndex) const
{
    const double position = playheadPosition.load();
    if (position < 0.0 || kickChanges.empty())
        return false;

    const int index = findKickChange (kickChanges.data(), static_cast<int> (kickChanges.size()), position, getSequenceLength());
    if (index < 0)
        return false;

    const auto& change = kickChanges[static_cast<size_t> (index)];
    if (change.isDefault)
        return false;

    if (change.kickId.isNotEmpty())
    {
        savedIndex = kickLibrary.findById (change.kickId);
        if (savedIndex < 0)
            return false;   // Deleted: the default plays
        model = getSavedKickModel (savedIndex);
    }
    else
    {
        savedIndex = kScratchKick;
        model = change.model;
    }
    return true;
}

void FavKicksProcessor::extendKickChanges (int oldSteps, int newSteps)
{
    // The longer loop repeats the old one, like the automation.
    if (oldSteps <= 0 || kickChanges.empty())
        return;

    std::vector<KickChange> repeated;
    for (const auto& change : kickChanges)
    {
        if (change.step >= oldSteps)
            continue;
        for (int step = change.step + oldSteps; step < newSteps; step += oldSteps)
        {
            const bool taken = std::any_of (kickChanges.begin(), kickChanges.end(), [step] (const KickChange& c) { return c.step == step; });
            if (! taken)
            {
                auto copy = change;
                copy.step = step;
                repeated.push_back (copy);
            }
        }
    }

    if (repeated.empty())
        return;

    kickChanges.insert (kickChanges.end(), repeated.begin(), repeated.end());
    std::sort (kickChanges.begin(), kickChanges.end(), [] (const KickChange& a, const KickChange& b) { return a.step < b.step; });
    publishNoteLocks();
}

// --- Note locks

bool FavKicksProcessor::isNoteLockModeOn() const
{
    return noteLocksParam->load() > 0.5f;
}

int FavKicksProcessor::getLastPlayedNote() const
{
    return lastPlayedNote.load();
}

int FavKicksProcessor::getNoteOnCount() const
{
    return noteOnCount.load();
}

NoteLocks& FavKicksProcessor::locksForKey (int key)
{
    return key >= kStepKeyBase ? stepLocks : noteLocks;
}

const NoteLocks& FavKicksProcessor::locksForKey (int key) const
{
    return key >= kStepKeyBase ? stepLocks : noteLocks;
}

int FavKicksProcessor::lockIndex (int key)
{
    return key >= kStepKeyBase ? key - kStepKeyBase : key;
}

bool FavKicksProcessor::hasNoteLock (int key, int param) const
{
    return locksForKey (key).has (lockIndex (key), param);
}

float FavKicksProcessor::getNoteLock (int key, int param) const
{
    return locksForKey (key).get (lockIndex (key), param);
}

void FavKicksProcessor::setNoteLock (int key, int param, float value)
{
    locksForKey (key).set (lockIndex (key), param, value);
    markLocksEdited();
}

void FavKicksProcessor::clearNoteLock (int key, int param)
{
    locksForKey (key).clear (lockIndex (key), param);
    markLocksEdited();
}

void FavKicksProcessor::clearNoteLocks (int key)
{
    locksForKey (key).clearNote (lockIndex (key));
    markLocksEdited();
}

void FavKicksProcessor::clearAllNoteLocks (int key)
{
    locksForKey (key).clearAll();
    markLocksEdited();
}

int FavKicksProcessor::countNoteLocks (int key) const
{
    return locksForKey (key).countLocks (lockIndex (key));
}

void FavKicksProcessor::markLocksEdited()
{
    publishNoteLocks();
    markPatternEdited();
}

void FavKicksProcessor::publishNoteLocks()
{
    auto notes = makePublished (noteLocks);
    auto steps = makePublished (stepLocks);
    auto lane = makePublishedKickLane();
    retainedNoteLocks.push_back (notes);
    retainedNoteLocks.push_back (steps);
    retainedKickLanes.push_back (lane);

    // Samples of the kicks the locks and changes play stay alive while a voice may hold them.
    const auto retainSources = [this] (const auto& sources)
    {
        for (const auto& source : sources)
        {
            retainSample (source.layerA);
            retainSample (source.layerB);
        }
    };
    retainSources (notes->sources);
    retainSources (steps->sources);
    retainSources (lane->sources);

    const juce::SpinLock::ScopedLockType lock (noteLockLock);
    publishedNoteLocks = std::move (notes);
    publishedStepLocks = std::move (steps);
    publishedKickLane = std::move (lane);
}

bool FavKicksProcessor::resolveKick (int model, const juce::String& kickId, const KickSettings& live, NoteSource& source) const
{
    // A saved kick (by id), or a model key; the playing one as it sounds now
    const KickSettings* kick = nullptr;
    if (kickId.isNotEmpty())
    {
        const int index = kickLibrary.findById (kickId);
        if (index < 0)
            return false;
        kick = (index == activeKick) ? &live : kickLibrary.getCurrent (index);
    }
    else
    {
        model = juce::jlimit (0, getNumKickModels() - 1, model);
        kick = (activeKick == kScratchKick && model == scratchModel) ? &live : &scratchKicks[static_cast<size_t> (model)];
    }

    if (kick == nullptr)
        return false;

    source.model = kick->model;
    source.layerA = kick->layers[0];
    source.layerB = kick->layers[1];
    std::copy_n (kick->values.begin(), NoteLocks::numParams, source.values.begin());
    source.loopSync = kick->values[KickParams::loopSync] > 0.5f;
    return true;
}

std::shared_ptr<const FavKicksProcessor::PublishedLocks> FavKicksProcessor::makePublished (const NoteLocks& locks) const
{
    auto published = std::make_shared<PublishedLocks>();
    published->locks = locks;
    const auto live = readLiveKick();   // The playing kick, as it sounds now

    for (int note = 0; note < NoteLocks::kNumNotes; ++note)
    {
        if (! locks.hasSource (note))
            continue;

        // A deleted kick falls back to the base sound.
        resolveKick (locks.getSourceModel (note), locks.getSourceTabId (note), live, published->sources[static_cast<size_t> (note)]);
    }

    return published;
}

void FavKicksProcessor::setNoteSource (int key, int model, int savedIndex)
{
    const auto* kick = savedIndex >= 0 ? kickLibrary.getCurrent (savedIndex) : nullptr;
    locksForKey (key).setSource (lockIndex (key), kick != nullptr ? kick->model : model,
                                 kick != nullptr ? kickLibrary.getId (savedIndex) : juce::String());
    markLocksEdited();
}

void FavKicksProcessor::clearNoteSource (int key)
{
    locksForKey (key).clearSource (lockIndex (key));
    markLocksEdited();
}

int FavKicksProcessor::getNoteSourceModel (int key) const
{
    const auto& locks = locksForKey (key);
    const int index = lockIndex (key);
    if (! locks.hasSource (index))
        return -1;

    const auto kickId = locks.getSourceTabId (index);
    if (kickId.isNotEmpty())
        return getSavedKickModel (kickLibrary.findById (kickId));
    return locks.getSourceModel (index);
}

int FavKicksProcessor::getNoteSourceKick (int key) const
{
    const auto kickId = locksForKey (key).getSourceTabId (lockIndex (key));
    return kickId.isEmpty() ? kScratchKick : kickLibrary.findById (kickId);
}

// --- Housekeeping

void FavKicksProcessor::timerCallback()
{
    checkQueuedPattern();
    if (automationRecorded.exchange (false))
        markPatternEdited();

    if (--housekeepingCountdown <= 0)
    {
        housekeepingCountdown = kHousekeepingTicks;
        housekeeping();
    }
}

void FavKicksProcessor::housekeeping()
{
    syncAutomationLength();

    // Notes playing the active kick follow its knobs.
    captureActiveKick();
    if (activeKickSettings()->values != lastCapturedValues)
    {
        lastCapturedValues = activeKickSettings()->values;
        publishNoteLocks();
    }

    // Release what nobody uses any more: only these lists still hold it, and it is no
    // longer published, so the audio thread cannot pick it up again.
    std::shared_ptr<const KickSample> currentA;
    std::shared_ptr<const KickSample> currentB;
    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        currentA = currentLayerA;
        currentB = currentLayerB;
    }

    std::shared_ptr<const PublishedLocks> currentNotes;
    std::shared_ptr<const PublishedLocks> currentSteps;
    std::shared_ptr<const PublishedKickLane> currentLane;
    {
        const juce::SpinLock::ScopedLockType lock (noteLockLock);
        currentNotes = publishedNoteLocks;
        currentSteps = publishedStepLocks;
        currentLane = publishedKickLane;
    }
    retainedKickLanes.erase (std::remove_if (retainedKickLanes.begin(), retainedKickLanes.end(),
                                             [&] (const auto& l) { return l != currentLane && l.use_count() == 1; }),
                             retainedKickLanes.end());
    retainedNoteLocks.erase (std::remove_if (retainedNoteLocks.begin(), retainedNoteLocks.end(),
                                             [&] (const auto& l) { return l != currentNotes && l != currentSteps && l.use_count() == 1; }),
                             retainedNoteLocks.end());

    // use_count() == 1 also counts our local copies, so the current samples are checked first.
    retainedSamples.erase (std::remove_if (retainedSamples.begin(), retainedSamples.end(),
                                           [&] (const auto& s) { return s != currentA && s != currentB && s.use_count() == 1; }),
                           retainedSamples.end());
}

void FavKicksProcessor::parameterChanged (const juce::String& parameterID, float)
{
    // The BPM parameter is never written by the plugin while following the host,
    // so any change comes from the user (or host automation): stop following.
    if (parameterID == ParamIds::bpm)
        bpmFollowsHost.store (false);
    else if (! applyingPattern.load())
        markPatternEdited();   // Length, shuffle or P-LOCK of the pattern
}

juce::AudioProcessorValueTreeState& FavKicksProcessor::getValueTreeState()
{
    return parameters;
}

juce::AudioProcessorEditor* FavKicksProcessor::createEditor()
{
    return new FavKicksEditor (*this);
}

bool FavKicksProcessor::hasEditor() const
{
    return true;
}

const juce::String FavKicksProcessor::getName() const
{
    return JucePlugin_Name;
}

bool FavKicksProcessor::acceptsMidi() const
{
    return true;
}

bool FavKicksProcessor::producesMidi() const
{
    return false;
}

bool FavKicksProcessor::isMidiEffect() const
{
    return false;
}

double FavKicksProcessor::getTailLengthSeconds() const
{
    return 4.0;
}

int FavKicksProcessor::getNumPrograms()
{
    return 1;
}

int FavKicksProcessor::getCurrentProgram()
{
    return 0;
}

void FavKicksProcessor::setCurrentProgram (int)
{
}

const juce::String FavKicksProcessor::getProgramName (int)
{
    return {};
}

void FavKicksProcessor::changeProgramName (int, const juce::String&)
{
}

// --- Session state

void FavKicksProcessor::writeKicksState (juce::ValueTree& state)
{
    captureActiveKick();

    juce::ValueTree kicks (kKicksType);
    kicks.setProperty (kActiveProperty, kickLibrary.getId (activeKick), nullptr);
    kicks.setProperty (kScratchModelProperty, scratchModel, nullptr);
    kicks.setProperty (kSampleDraftProperty, isSampleDraftOpen(), nullptr);

    // Model keys, and the pending edits of saved kicks
    for (const auto& scratch : scratchKicks)
        kicks.appendChild (scratch.toValueTree (kScratchType), nullptr);

    for (int i = 0; i < kickLibrary.getNumKicks(); ++i)
    {
        if (! kickLibrary.isModified (i))
            continue;

        auto edit = kickLibrary.getCurrent (i)->toValueTree (kEditType);
        edit.setProperty (kIdProperty, kickLibrary.getId (i), nullptr);
        kicks.appendChild (edit, nullptr);
    }

    state.appendChild (kicks, nullptr);
}

void FavKicksProcessor::loadLayerFromPath (KickSettings& settings, int layer, const juce::String& path, const KickSettings* saved)
{
    const auto index = static_cast<size_t> (layer);
    settings.layers[index] = nullptr;
    settings.layerNames[index].clear();
    settings.layerFiles[index] = juce::File();
    if (path.isEmpty())
        return;

    // The saved kick's own layer, or a file loaded since
    if (saved != nullptr && saved->layers[index] != nullptr && saved->layerFiles[index].getFullPathName() == path)
    {
        settings.layers[index] = saved->layers[index];
        settings.layerNames[index] = saved->layerNames[index];
        settings.layerFiles[index] = saved->layerFiles[index];
        return;
    }

    const juce::File file (path);
    if (! file.existsAsFile())
        return;

    if (auto sample = readSampleFile (file))
    {
        settings.layers[index] = sample;
        settings.layerNames[index] = file.getFileName();
        settings.layerFiles[index] = file;
    }
}

void FavKicksProcessor::readKicksState (const juce::ValueTree& kicks, const juce::ValueTree& state)
{
    // Model keys start from the defaults; synth ones keep their shared layered sample.
    for (size_t m = 0; m < kNumModels; ++m)
    {
        auto& scratch = scratchKicks[m];
        const auto layers = scratch.layers;
        const auto names = scratch.layerNames;
        const auto files = scratch.layerFiles;
        scratch = defaultKick;
        scratch.model = static_cast<int> (m);
        if (modelHasSlot (static_cast<int> (m)))
        {
            scratch.layers = layers;
            scratch.layerNames = names;
            scratch.layerFiles = files;
        }
    }

    for (int i = 0; i < kickLibrary.getNumKicks(); ++i)
        kickLibrary.revert (i);

    const int model = juce::jlimit (0, getNumKickModels() - 1, juce::roundToInt (modelParam->load()));
    const auto sampleModel = static_cast<size_t> (KickModelId::Sample);
    sampleDraftOpen = false;

    if (kicks.isValid())
    {
        for (const auto& child : kicks)
        {
            if (child.hasType (kScratchType))
            {
                const int m = juce::jlimit (0, getNumKickModels() - 1, static_cast<int> (child.getProperty (kModelProperty, 0)));
                auto& scratch = scratchKicks[static_cast<size_t> (m)];
                scratch.loadValuesFrom (child);
                scratch.model = m;
                if (! modelHasSlot (m))
                    for (int layer = 0; layer < KickSettings::kNumLayers; ++layer)
                        loadLayerFromPath (scratch, layer, child.getProperty (kLayerPathProperties[layer]).toString(), nullptr);
            }
            else if (child.hasType (kEditType))
            {
                const int index = kickLibrary.findById (child.getProperty (kIdProperty).toString());
                auto* current = kickLibrary.getCurrent (index);
                if (current == nullptr)
                    continue;

                current->loadValuesFrom (child);
                for (int layer = 0; layer < KickSettings::kNumLayers; ++layer)
                    loadLayerFromPath (*current, layer, child.getProperty (kLayerPathProperties[layer]).toString(), kickLibrary.getSaved (index));
            }
        }

        activeKick = kickLibrary.findById (kicks.getProperty (kActiveProperty).toString());
        sampleDraftOpen = static_cast<bool> (kicks.getProperty (kSampleDraftProperty, false));
    }
    else
    {
        // A session from before kicks: the SAMPLE tab's files, and the selected saved tab
        auto& sampleKick = scratchKicks[sampleModel];
        loadLayerFromPath (sampleKick, 0, state.getProperty (kSamplePathProperty).toString(), nullptr);
        loadLayerFromPath (sampleKick, 1, state.getProperty (kSamplePathBProperty).toString(), nullptr);

        const int tab = kickLibrary.findById (state.getProperty (kActiveTabProperty).toString());
        activeKick = (model == static_cast<int> (KickModelId::Sample)) ? tab : kScratchKick;
    }

    if (activeKick < 0)
        activeKick = kScratchKick;

    // The parameters hold the playing kick as it was.
    scratchModel = model;
    captureActiveKick();
    lastCapturedValues = activeKickSettings()->values;
    publishActiveKick();
}

void FavKicksProcessor::writePatternsState (juce::ValueTree& state)
{
    juce::ValueTree patterns (kPatternsType);
    patterns.setProperty (kActiveProperty, patternLibrary.getId (activePattern), nullptr);
    patterns.setProperty (kActiveModifiedProperty, isPatternModified (activePattern), nullptr);

    // The playing pattern is the session's sequence; the others are kept here.
    if (activePattern != kScratchPattern)
        patterns.appendChild (scratchPattern.toValueTree (kScratchType), nullptr);

    for (int i = 0; i < patternLibrary.getNumPatterns(); ++i)
    {
        if (i == activePattern || ! patternLibrary.isModified (i))
            continue;

        auto edit = patternLibrary.getCurrent (i)->toValueTree (kEditType);
        edit.setProperty (kIdProperty, patternLibrary.getId (i), nullptr);
        patterns.appendChild (edit, nullptr);
    }

    state.appendChild (patterns, nullptr);
}

void FavKicksProcessor::readPatternsState (const juce::ValueTree& patterns)
{
    for (int i = 0; i < patternLibrary.getNumPatterns(); ++i)
        patternLibrary.revert (i);

    scratchPattern = PatternData();
    activePattern = kScratchPattern;
    queuedPattern = kNoPattern;
    activePatternStartsModified = false;

    if (patterns.isValid())
    {
        for (const auto& child : patterns)
        {
            if (child.hasType (kScratchType))
            {
                scratchPattern = PatternData::fromValueTree (child);
            }
            else if (child.hasType (kEditType))
            {
                const int index = patternLibrary.findById (child.getProperty (kIdProperty).toString());
                if (index >= 0)
                    patternLibrary.setCurrent (index, PatternData::fromValueTree (child), true);
            }
        }

        const int active = patternLibrary.findById (patterns.getProperty (kActiveProperty).toString());
        if (active >= 0)
        {
            activePattern = active;
            activePatternStartsModified = static_cast<bool> (patterns.getProperty (kActiveModifiedProperty, false));
        }
    }

    cleanRevision = patternRevision.load();
}

void FavKicksProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    state.setProperty (kBpmFollowsHostProperty, bpmFollowsHost.load(), nullptr);
    writeKicksState (state);

    // The playing pattern: P-LOCK note locks, then steps, step locks and automation
    state.appendChild (noteLocks.toValueTree(), nullptr);
    juce::ValueTree sequence (kSequenceType);
    sequence.setProperty (kPatternProperty, static_cast<juce::int64> (stepPattern.load()), nullptr);
    sequence.appendChild (stepLocks.toValueTree(), nullptr);
    {
        const juce::SpinLock::ScopedLockType lock (automation.getLock());
        sequence.appendChild (automation.toValueTree(), nullptr);
    }
    sequence.appendChild (KickChanges::toValueTree (kickChanges), nullptr);
    state.appendChild (sequence, nullptr);
    writePatternsState (state);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void FavKicksProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);

    // Kicks, patterns, locks and the sequence travel with the state but are not parameters.
    const auto takeChild = [&state] (const juce::Identifier& type)
    {
        auto child = state.getChildWithName (type);
        if (child.isValid())
            state.removeChild (child, nullptr);
        return child;
    };

    const auto kicks = takeChild (kKicksType);
    const auto patterns = takeChild (kPatternsType);
    const auto locksTree = takeChild (NoteLocks::treeType);
    const auto sequence = takeChild (kSequenceType);

    applyingPattern.store (true);
    parameters.replaceState (state);
    applyingPattern.store (false);

    // Restoring the BPM parameter looks like a manual change: put the saved choice back.
    bpmFollowsHost.store (static_cast<bool> (state.getProperty (kBpmFollowsHostProperty, true)));

    noteLocks = NoteLocks::fromValueTree (locksTree);
    stepPattern.store (static_cast<std::uint64_t> (static_cast<juce::int64> (sequence.getProperty (kPatternProperty, 0x1111))));
    stepLocks = NoteLocks::fromValueTree (sequence.getChildWithName (NoteLocks::treeType));
    kickChanges = KickChanges::fromValueTree (sequence.getChildWithName (KickChanges::treeType));
    {
        const juce::SpinLock::ScopedLockType lock (automation.getLock());
        automation.loadFrom (sequence.getChildWithName (Automation::treeType));
        for (int i = 0; i < NoteLocks::numParams; ++i)
            automationExists[static_cast<size_t> (i)].store (automation.hasAny (i));
    }

    readKicksState (kicks, state);   // Also publishes the note locks
    readPatternsState (patterns);
    lastSequenceLength = getSequenceLength();   // The saved automation already fits the saved length
}

// Plugin entry point
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FavKicksProcessor();
}
