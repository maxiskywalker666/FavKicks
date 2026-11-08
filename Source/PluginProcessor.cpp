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
    constexpr const char* kSamplePathProperty = "samplePath";     // SAMPLE tab, layer A
    constexpr const char* kSamplePathBProperty = "samplePathB";   // SAMPLE tab, layer B
    constexpr const char* kActiveTabProperty = "activeTab";       // Id of the selected saved tab
    constexpr const char* kBpmFollowsHostProperty = "bpmFollowsHost";
    const juce::Identifier kSequenceType ("Sequence");
    const juce::Identifier kPatternProperty ("pattern");
}

FavKicksProcessor::FavKicksProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      // State tree type kept from the KickLab days so older sessions still load
      parameters (*this, nullptr, "KickLabState", createParameterLayout()),
      sampleTabs ([this] (const juce::File& file) { return readSampleFile (file); })
{
    modelParam = parameters.getRawParameterValue (ParamIds::model);
    for (int i = 0; i < NoteLocks::numParams; ++i)
        soundParams[static_cast<size_t> (i)] = parameters.getRawParameterValue (NoteLocks::getParamId (i));
    noteLocksParam = parameters.getRawParameterValue (ParamIds::noteLocks);
    seqLengthParam = parameters.getRawParameterValue (ParamIds::seqLength);
    seqShuffleParam = parameters.getRawParameterValue (ParamIds::seqShuffle);
    loopSyncParam = parameters.getRawParameterValue (ParamIds::loopSync);
    bpmParam = parameters.getRawParameterValue (ParamIds::bpm);
    parameters.addParameterListener (ParamIds::bpm, this);
    sampleBlendParam = parameters.getRawParameterValue (ParamIds::sampleBlend);

    keyTrackingParam = parameters.getRawParameterValue (ParamIds::keyTracking);

    formatManager.registerBasicFormats();
    loadBuiltInSamples();
    loadSlotsFromDisk();
    sampleTabs.loadSavedTabsFromDisk();
    publishNoteLocks();
    startTimer (1000);
}

FavKicksProcessor::~FavKicksProcessor()
{
    flushTabLocks();
    parameters.removeParameterListener (ParamIds::bpm, this);
    stopTimer();
}

void FavKicksProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    currentSampleRate = sampleRate;
    bandAnalyzer.prepare (sampleRate);
    sequencer.prepare (sampleRate);
    sequencerWasRunning = false;
}

void FavKicksProcessor::releaseResources()
{
}

bool FavKicksProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void FavKicksProcessor::applySoundValues (KickControls& c, const SoundValues& v) const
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

    if (loopSyncParam->load() > 0.5f)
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

void FavKicksProcessor::assignSamples (KickControls& c, const std::shared_ptr<const KickSample>& sampleA,
                                       const std::shared_ptr<const KickSample>& sampleB) const
{
    c.sample = sampleA;
    c.sampleB = sampleB;
    c.layerSample = audioThreadSlots[static_cast<size_t> (c.model)];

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

namespace
{
    constexpr int kTimbreChunk = 32;          // Samples between live timbre updates while the sequencer plays
    constexpr double kPitchBendRange = 0.05;        // ±5 % of the tempo, like LePlayer
    constexpr double kPitchBendRampSeconds = 1.2;   // Time to reach the full bend
    constexpr double kHoldGapSeconds = 0.05;  // A knob still for longer than this is recorded as held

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
    const auto& noteTable = (baseControls.model == KickModelId::Sample && audioThreadTabLocks != nullptr) ? audioThreadTabLocks
                                                                                                          : audioThreadSessionLocks;
    const bool useNote = noteLocksParam->load() > 0.5f && noteTable != nullptr && noteTable->locks.hasAnyLock (note);
    const bool useStep = step >= 0 && audioThreadStepLocks != nullptr && audioThreadStepLocks->locks.hasAnyLock (step);

    // Order: base sound, automation, the note's locks, the step's locks.
    auto values = baseSoundValues;
    applyAutomation (values, automationPosition);
    const bool automated = values != baseSoundValues;
    if (! useNote && ! useStep && ! automated)
    {
        engine.noteOn (note, velocity);
        return;
    }

    KickControls locked = baseControls;
    const auto applyLocks = [&] (const PublishedLocks& table, int index)
    {
        for (int i = 0; i < NoteLocks::numParams; ++i)
        {
            if (! table.locks.has (index, i))
                continue;

            values[static_cast<size_t> (i)] = table.locks.get (index, i);
            locked.lockedTimbre |= timbreLockFor (i);   // Live automation leaves it alone
        }

        const auto& source = table.sources[static_cast<size_t> (index)];
        if (source.model >= 0)
        {
            locked.model = static_cast<KickModelId> (source.model);
            assignSamples (locked, source.sampleA, source.sampleB);
        }
    };

    if (useNote)
        applyLocks (*noteTable, note);
    if (useStep)
        applyLocks (*audioThreadStepLocks, step);
    applySoundValues (locked, values);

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
    applySoundValues (c, baseSoundValues);

    // Pick up edited note locks; if the lock is busy, keep the previous ones for this block.
    {
        const juce::SpinLock::ScopedTryLockType lock (noteLockLock);
        if (lock.isLocked())
        {
            audioThreadSessionLocks = publishedSessionLocks;
            audioThreadTabLocks = publishedTabLocks;
            audioThreadStepLocks = publishedStepLocks;
        }
    }

    // Pick up newly loaded samples; if the lock is busy, keep the previous ones for this block.
    {
        const juce::SpinLock::ScopedTryLockType lock (sampleLock);
        if (lock.isLocked())
        {
            audioThreadSampleA = currentSampleA;
            audioThreadSampleB = currentSampleB;
            audioThreadSlots = modelSlots;
        }
    }
    assignSamples (c, audioThreadSampleA, audioThreadSampleB);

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

    updateVisualizerFeed (mono, numSamples);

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
        pendingSeek.store (cuePosition.load());
        cuePreviewing.store (false);
        return;
    }

    // Paused: plays from the start while CUE is held
    pendingSeek.store (cuePosition.load());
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
    pendingSeek.store (cuePosition.load());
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

void FavKicksProcessor::parameterChanged (const juce::String& parameterID, float)
{
    // The BPM parameter is never written by the plugin while following the host,
    // so any change comes from the user (or host automation): stop following.
    if (parameterID == ParamIds::bpm)
        bpmFollowsHost.store (false);
}

int FavKicksProcessor::renderSequencer (int numSamples)
{
    auto* events = sequencerEvents.data();
    const int maxEvents = static_cast<int> (sequencerEvents.size());

    // In a host the sequencer follows the transport; the standalone app has none.
    const bool standalone = wrapperType == wrapperType_Standalone;
    const bool running = playerRunning.load() && (standalone || hostIsPlaying);

    // A cue jump requested by the editor
    const double seek = pendingSeek.exchange (-1.0);
    if (seek >= 0.0)
        sequencer.setFreePosition (seek);

    updatePitchBend (numSamples);

    sequencerRunningNow = running;
    automationLoopSteps = juce::jlimit (1, Automation::kMaxSteps, juce::roundToInt (seqLengthParam->load()));
    if (! running)
    {
        sequencerWasRunning = false;
        currentStep.store (-1);
        playheadPosition.store (-1.0);
        return sequencer.stop (events, maxEvents);
    }

    sequencerWasRunning = true;   // Resumes where it was paused (CUE moves the position)

    StepSequencer::Settings settings;
    settings.pattern = stepPattern.load();
    settings.length = juce::roundToInt (seqLengthParam->load());
    settings.shuffle = seqShuffleParam->load();
    settings.bpm = juce::jlimit (20.0, 400.0, static_cast<double> (getCurrentTempo()));

    const bool freeRunning = standalone || ! hostIsPlaying;
    if (freeRunning)
        settings.bpm *= 1.0 + bendAmount;   // Pitch bend only moves the free-running sequencer

    const int count = freeRunning ? sequencer.processFree (settings, numSamples, events, maxEvents)
                                  : sequencer.processSynced (settings, hostPpq, numSamples, events, maxEvents);
    freePositionNow.store (sequencer.getFreePosition());
    currentStep.store (sequencer.getCurrentStep());
    playheadPosition.store (sequencer.getBlockStartPosition());
    return count;
}

double FavKicksProcessor::automationPositionAt (int samplePosition) const
{
    if (! sequencerRunningNow)
        return -1.0;

    return sequencer.getBlockStartPosition() + static_cast<double> (samplePosition) / sequencer.getSamplesPerStep();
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
    applySoundValues (live, liveValues);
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
    const double start = sequencer.getBlockStartPosition();   // Absolute, in steps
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

    const double position = sequencerRunningNow ? sequencer.getBlockStartPosition() : -1.0;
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
        const juce::SpinLock::ScopedLockType lock (automation.getLock());
        automation.extend (lastSequenceLength, length);
    }
    lastSequenceLength = length;
}

void FavKicksProcessor::setStepOn (int step, bool shouldBeOn)
{
    if (step < 0 || step >= StepSequencer::kNumSteps)
        return;

    const auto bit = std::uint64_t { 1 } << step;
    if (shouldBeOn)
        stepPattern.fetch_or (bit);
    else
        stepPattern.fetch_and (~bit);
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

void FavKicksProcessor::publishActiveTab()
{
    auto layerA = sampleTabs.getLayer (0);
    auto layerB = sampleTabs.getLayer (1);

    for (const auto& sample : { layerA, layerB })
        if (sample != nullptr && std::find (retainedSamples.begin(), retainedSamples.end(), sample) == retainedSamples.end())
            retainedSamples.push_back (sample);

    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        currentSampleA = std::move (layerA);
        currentSampleB = std::move (layerB);
    }

    publishNoteLocks();   // Notes locked to a tab follow its new samples
}

bool FavKicksProcessor::loadSampleLayer (int layer, const juce::File& file)
{
    if (! sampleTabs.loadLayer (layer, file))
        return false;

    publishActiveTab();
    return true;
}

juce::String FavKicksProcessor::getSampleLayerName (int layer) const
{
    return sampleTabs.getLayerName (layer);
}

bool FavKicksProcessor::hasSampleLayer (int layer) const
{
    return sampleTabs.getLayer (layer) != nullptr;
}

int FavKicksProcessor::getNumSavedTabs() const
{
    return sampleTabs.getNumSaved();
}

juce::String FavKicksProcessor::getSavedTabName (int tabIndex) const
{
    return sampleTabs.getSavedName (tabIndex);
}

int FavKicksProcessor::getActiveSampleTab() const
{
    return sampleTabs.getActive();
}

void FavKicksProcessor::selectSampleTab (int tabIndex)
{
    flushTabLocks();
    sampleTabs.setActive (tabIndex);
    publishActiveTab();
    loadTabLocks();

    // Each tab remembers its A/B blend.
    if (auto* param = parameters.getParameter (ParamIds::sampleBlend))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (sampleTabs.getBlend()));
        param->endChangeGesture();
    }

    if (auto* param = parameters.getParameter (ParamIds::model))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (KickModelId::Sample)));
        param->endChangeGesture();
    }
}

int FavKicksProcessor::saveSampleTabAs (const juce::String& name)
{
    // The new tab copies the active one: its samples, blend and note locks.
    sampleTabs.setBlend (sampleBlendParam->load());
    flushTabLocks();
    const auto& locks = sampleTabs.getActive() == SampleTabs::kScratch ? sessionLocks : tabLocks;
    const int index = sampleTabs.saveActiveAs (name, locks.toValueTree());
    if (index >= 0)
        selectSampleTab (index);
    return index;
}

void FavKicksProcessor::renameSavedTab (int tabIndex, const juce::String& newName)
{
    sampleTabs.renameSaved (tabIndex, newName);
}

void FavKicksProcessor::deleteSavedTab (int tabIndex)
{
    const bool wasActive = (sampleTabs.getActive() == tabIndex);
    if (wasActive)
        tabLocksDirty = false;   // Its folder is about to go
    else
        flushTabLocks();
    sampleTabs.deleteSaved (tabIndex);

    if (wasActive)
        selectSampleTab (SampleTabs::kScratch);
    else
        publishActiveTab();
    loadTabLocks();
}

bool FavKicksProcessor::modelHasSlot (int modelIndex)
{
    return ParamIds::blendParamForModel (modelIndex) != nullptr;
}

juce::File FavKicksProcessor::getSlotFolder()
{
    return SampleTabs::getAppDataFolder().getChildFile ("Slots");
}

juce::String FavKicksProcessor::getSlotKey (int modelIndex)
{
    // File-safe model name, e.g. "TR-808" -> "TR808"
    return juce::String (getKickModelSpec (modelIndex).name).retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
}

juce::File FavKicksProcessor::findSlotFile (int modelIndex) const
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

        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
        if (reader == nullptr)
            continue;

        if (auto sample = readMonoSample (*reader))
        {
            publishSlot (model, sample);
            modelSlotNames[static_cast<size_t> (model)] = file.getFileName().fromFirstOccurrenceOf ("__", false, false);
        }
    }
}

void FavKicksProcessor::publishSlot (int modelIndex, std::shared_ptr<const KickSample> sample)
{
    if (sample != nullptr)
        retainedSamples.push_back (sample);

    const juce::SpinLock::ScopedLockType lock (sampleLock);
    modelSlots[static_cast<size_t> (modelIndex)] = std::move (sample);
}

bool FavKicksProcessor::loadModelSlot (int modelIndex, const juce::File& file)
{
    if (! modelHasSlot (modelIndex))
        return false;

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr)
        return false;

    auto sample = readMonoSample (*reader);
    if (sample == nullptr)
        return false;

    // Keep a copy on disk, replacing the previous one of this model.
    const auto folder = getSlotFolder();
    folder.createDirectory();
    if (const auto previous = findSlotFile (modelIndex); previous.existsAsFile())
        previous.deleteFile();

    const auto copy = folder.getChildFile (getSlotKey (modelIndex) + "__" + file.getFileName());
    if (! file.copyFileTo (copy))
    {
        DBG ("FavKicks: could not copy the slot sample to " + copy.getFullPathName());
    }

    publishSlot (modelIndex, sample);
    modelSlotNames[static_cast<size_t> (modelIndex)] = file.getFileName();
    return true;
}

void FavKicksProcessor::clearModelSlot (int modelIndex)
{
    if (! modelHasSlot (modelIndex))
        return;

    if (const auto file = findSlotFile (modelIndex); file.existsAsFile())
        file.deleteFile();

    publishSlot (modelIndex, nullptr);
    modelSlotNames[static_cast<size_t> (modelIndex)].clear();
}

bool FavKicksProcessor::isModelSlotLoaded (int modelIndex) const
{
    return modelHasSlot (modelIndex) && modelSlotNames[static_cast<size_t> (modelIndex)].isNotEmpty();
}

juce::String FavKicksProcessor::getModelSlotName (int modelIndex) const
{
    return modelHasSlot (modelIndex) ? modelSlotNames[static_cast<size_t> (modelIndex)] : juce::String();
}

void FavKicksProcessor::timerCallback()
{
    // Release samples that nobody uses any more: only this list still holds them,
    // and they are no longer current, so the audio thread cannot pick them up again.
    // Keep the active tab's blend in the tab (saved tabs write it to disk).
    sampleTabs.setBlend (sampleBlendParam->load());

    std::shared_ptr<const KickSample> current;
    std::shared_ptr<const KickSample> currentB;
    std::array<std::shared_ptr<const KickSample>, kNumModels> slots;
    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        current = currentSampleA;
        currentB = currentSampleB;
        slots = modelSlots;
    }

    const auto isInUse = [&] (const std::shared_ptr<const KickSample>& s)
    {
        return s == current || s == currentB || std::find (slots.begin(), slots.end(), s) != slots.end();
    };

    syncAutomationLength();

    // Note locks: write pending tab edits, release copies the audio thread no longer holds.
    flushTabLocks();
    std::shared_ptr<const PublishedLocks> currentSessionLocks;
    std::shared_ptr<const PublishedLocks> currentTabLocks;
    std::shared_ptr<const PublishedLocks> currentStepLocks;
    {
        const juce::SpinLock::ScopedLockType lock (noteLockLock);
        currentSessionLocks = publishedSessionLocks;
        currentTabLocks = publishedTabLocks;
        currentStepLocks = publishedStepLocks;
    }
    retainedNoteLocks.erase (std::remove_if (retainedNoteLocks.begin(), retainedNoteLocks.end(),
                                             [&] (const auto& l)
                                             {
                                                 return l != currentSessionLocks && l != currentTabLocks
                                                     && l != currentStepLocks && l.use_count() == 1;
                                             }),
                             retainedNoteLocks.end());

    // use_count() == 1 also counts our local copies, so in-use samples are checked first.
    retainedSamples.erase (std::remove_if (retainedSamples.begin(), retainedSamples.end(),
                                           [&] (const auto& s) { return ! isInUse (s) && s.use_count() == 1; }),
                           retainedSamples.end());
}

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

bool FavKicksProcessor::locksFollowTab() const
{
    const int model = juce::roundToInt (modelParam->load());
    return model == static_cast<int> (KickModelId::Sample) && sampleTabs.getActive() != SampleTabs::kScratch;
}

NoteLocks& FavKicksProcessor::editableLocks()
{
    return locksFollowTab() ? tabLocks : sessionLocks;
}

const NoteLocks& FavKicksProcessor::editableLocks() const
{
    return locksFollowTab() ? tabLocks : sessionLocks;
}

NoteLocks& FavKicksProcessor::locksForKey (int key)
{
    return key >= kStepKeyBase ? stepLocks : editableLocks();
}

const NoteLocks& FavKicksProcessor::locksForKey (int key) const
{
    return key >= kStepKeyBase ? stepLocks : editableLocks();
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
    if (locksFollowTab())
        tabLocksDirty = true;   // Written to disk by the timer, not on every knob move

    publishNoteLocks();
}

void FavKicksProcessor::publishNoteLocks()
{
    const bool tabActive = sampleTabs.getActive() != SampleTabs::kScratch;

    auto session = makePublished (sessionLocks);
    auto tab = tabActive ? makePublished (tabLocks) : nullptr;
    auto steps = makePublished (stepLocks);
    retainedNoteLocks.push_back (session);
    retainedNoteLocks.push_back (steps);
    if (tab != nullptr)
        retainedNoteLocks.push_back (tab);

    const juce::SpinLock::ScopedLockType lock (noteLockLock);
    publishedSessionLocks = std::move (session);
    publishedTabLocks = std::move (tab);
    publishedStepLocks = std::move (steps);
}

std::shared_ptr<const FavKicksProcessor::PublishedLocks> FavKicksProcessor::makePublished (const NoteLocks& locks) const
{
    auto published = std::make_shared<PublishedLocks>();
    published->locks = locks;

    for (int note = 0; note < NoteLocks::kNumNotes; ++note)
    {
        if (! locks.hasSource (note))
            continue;

        auto& source = published->sources[static_cast<size_t> (note)];
        source.model = locks.getSourceModel (note);
        if (source.model == static_cast<int> (KickModelId::Sample))
        {
            // A deleted tab falls back to the base sound's source.
            const auto tabId = locks.getSourceTabId (note);
            const int tab = tabId.isEmpty() ? SampleTabs::kScratch : sampleTabs.findSavedById (tabId);
            if (tabId.isNotEmpty() && tab < 0)
            {
                source.model = -1;
                continue;
            }
            source.sampleA = sampleTabs.getLayerOf (tab, 0);
            source.sampleB = sampleTabs.getLayerOf (tab, 1);
        }
    }

    return published;
}

void FavKicksProcessor::setNoteSource (int key, int model, int tabIndex)
{
    auto& locks = locksForKey (key);
    const int index = lockIndex (key);
    const bool isSample = model == static_cast<int> (KickModelId::Sample);
    locks.setSource (index, model, isSample ? sampleTabs.getSavedId (tabIndex) : juce::String());

    // The tab's own A/B blend goes with it.
    if (isSample)
        locks.set (index, NoteLocks::sampleBlend, sampleTabs.getBlendOf (tabIndex));

    markLocksEdited();
}

void FavKicksProcessor::clearNoteSource (int key)
{
    locksForKey (key).clearSource (lockIndex (key));
    markLocksEdited();
}

int FavKicksProcessor::getNoteSourceModel (int key) const
{
    return locksForKey (key).getSourceModel (lockIndex (key));
}

int FavKicksProcessor::getNoteSourceTab (int key) const
{
    const auto tabId = locksForKey (key).getSourceTabId (lockIndex (key));
    return tabId.isEmpty() ? SampleTabs::kScratch : sampleTabs.findSavedById (tabId);
}

bool FavKicksProcessor::hasTabLayer (int tabIndex, int layer) const
{
    return sampleTabs.getLayerOf (tabIndex, layer) != nullptr;
}

juce::String FavKicksProcessor::getTabLayerName (int tabIndex, int layer) const
{
    return sampleTabs.getLayerNameOf (tabIndex, layer);
}

void FavKicksProcessor::flushTabLocks()
{
    if (! tabLocksDirty)
        return;

    tabLocksDirty = false;
    if (sampleTabs.getActive() != SampleTabs::kScratch)
        sampleTabs.setLocks (tabLocks.toValueTree());
}

void FavKicksProcessor::loadTabLocks()
{
    tabLocks = NoteLocks::fromValueTree (sampleTabs.getLocks());
    tabLocksDirty = false;
    publishNoteLocks();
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

void FavKicksProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    state.setProperty (kSamplePathProperty, sampleTabs.getScratchFile (0).getFullPathName(), nullptr);
    state.setProperty (kSamplePathBProperty, sampleTabs.getScratchFile (1).getFullPathName(), nullptr);
    state.setProperty (kActiveTabProperty, sampleTabs.getSavedId (sampleTabs.getActive()), nullptr);
    state.setProperty (kBpmFollowsHostProperty, bpmFollowsHost.load(), nullptr);
    state.appendChild (sessionLocks.toValueTree(), nullptr);   // Saved tabs keep their own locks on disk

    // Step sequencer: pattern and step locks
    juce::ValueTree sequence (kSequenceType);
    sequence.setProperty (kPatternProperty, static_cast<juce::int64> (stepPattern.load()), nullptr);
    sequence.appendChild (stepLocks.toValueTree(), nullptr);
    {
        const juce::SpinLock::ScopedLockType lock (automation.getLock());
        sequence.appendChild (automation.toValueTree(), nullptr);
    }
    state.appendChild (sequence, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void FavKicksProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);

    // Session note locks travel with the state but are not parameters.
    const auto locksTree = state.getChildWithName (NoteLocks::treeType);
    sessionLocks = NoteLocks::fromValueTree (locksTree);
    if (locksTree.isValid())
        state.removeChild (locksTree, nullptr);

    const auto sequence = state.getChildWithName (kSequenceType);
    stepPattern.store (static_cast<std::uint64_t> (static_cast<juce::int64> (sequence.getProperty (kPatternProperty, 0x1111))));
    stepLocks = NoteLocks::fromValueTree (sequence.getChildWithName (NoteLocks::treeType));
    {
        const juce::SpinLock::ScopedLockType lock (automation.getLock());
        automation.loadFrom (sequence.getChildWithName (Automation::treeType));
        for (int i = 0; i < NoteLocks::numParams; ++i)
            automationExists[static_cast<size_t> (i)].store (automation.hasAny (i));
    }
    if (sequence.isValid())
        state.removeChild (sequence, nullptr);

    flushTabLocks();
    parameters.replaceState (state);

    // Restoring the BPM parameter looks like a manual change: put the saved choice back.
    bpmFollowsHost.store (static_cast<bool> (state.getProperty (kBpmFollowsHostProperty, true)));

    // Reload the SAMPLE tab's files, if they are still on disk, then the selected tab.
    sampleTabs.setActive (SampleTabs::kScratch);

    const char* const pathProperties[] = { kSamplePathProperty, kSamplePathBProperty };
    for (int layer = 0; layer < SampleTabs::kNumLayers; ++layer)
    {
        const juce::String path = state.getProperty (pathProperties[layer]).toString();
        const juce::File file (path);
        if (path.isNotEmpty() && file.existsAsFile())
            sampleTabs.loadLayer (layer, file);
    }

    sampleTabs.setActive (sampleTabs.findSavedById (state.getProperty (kActiveTabProperty).toString()));
    publishActiveTab();
    loadTabLocks();
    lastSequenceLength = getSequenceLength();   // The saved automation already fits the saved length
}

// Plugin entry point
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FavKicksProcessor();
}
