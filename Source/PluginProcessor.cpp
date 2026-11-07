#include "PluginProcessor.h"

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
}

KickLabProcessor::KickLabProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "KickLabState", createParameterLayout()),
      sampleTabs ([this] (const juce::File& file) { return readSampleFile (file); })
{
    modelParam = parameters.getRawParameterValue (ParamIds::model);
    tuneParam = parameters.getRawParameterValue (ParamIds::tune);
    decayParam = parameters.getRawParameterValue (ParamIds::decay);
    pitchAmountParam = parameters.getRawParameterValue (ParamIds::pitchAmount);
    pitchDecayParam = parameters.getRawParameterValue (ParamIds::pitchDecay);
    clickParam = parameters.getRawParameterValue (ParamIds::click);
    toneParam = parameters.getRawParameterValue (ParamIds::tone);
    driveParam = parameters.getRawParameterValue (ParamIds::drive);
    levelParam = parameters.getRawParameterValue (ParamIds::level);
    velocityParam = parameters.getRawParameterValue (ParamIds::velocity);
    compressParam = parameters.getRawParameterValue (ParamIds::compress);
    bpmParam = parameters.getRawParameterValue (ParamIds::bpm);
    kick707MixParam = parameters.getRawParameterValue (ParamIds::kick707Mix);
    sampleBlendParam = parameters.getRawParameterValue (ParamIds::sampleBlend);

    for (size_t i = 0; i < kNumModels; ++i)
        if (const char* id = ParamIds::blendParamForModel (static_cast<int> (i)))
            blendParams[i] = parameters.getRawParameterValue (id);
    keyTrackingParam = parameters.getRawParameterValue (ParamIds::keyTracking);

    formatManager.registerBasicFormats();
    loadBuiltInSamples();
    loadSlotsFromDisk();
    sampleTabs.loadSavedTabsFromDisk();
    startTimer (1000);
}

KickLabProcessor::~KickLabProcessor()
{
    stopTimer();
}

void KickLabProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    currentSampleRate = sampleRate;
    bandAnalyzer.prepare (sampleRate);
    playerWasRunning = false;
    combinedMidi.ensureSize (4096);
}

void KickLabProcessor::releaseResources()
{
}

bool KickLabProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

KickControls KickLabProcessor::readControls()
{
    KickControls c;
    c.model = static_cast<KickModelId> (juce::jlimit (0, getNumKickModels() - 1,
                                                      static_cast<int> (modelParam->load())));
    c.tuneSemitones = tuneParam->load();
    c.decayScale = decayParam->load();
    c.pitchAmountScale = pitchAmountParam->load();
    c.pitchDecayScale = pitchDecayParam->load();
    c.clickScale = clickParam->load();
    c.toneOctaves = toneParam->load();
    c.extraDrive = driveParam->load();
    c.levelDb = levelParam->load();
    c.velocitySensitivity = velocityParam->load();
    c.compressAmount = compressParam->load();
    c.keyTracking = keyTrackingParam->load() > 0.5f;

    // Pick up newly loaded samples; if the lock is busy, keep the previous ones for this block.
    const auto modelIndex = static_cast<size_t> (c.model);
    {
        const juce::SpinLock::ScopedTryLockType lock (sampleLock);
        if (lock.isLocked())
        {
            audioThreadSampleA = currentSampleA;
            audioThreadSampleB = currentSampleB;
            audioThreadLayer = modelSlots[modelIndex];
        }
    }
    c.sample = audioThreadSampleA;
    c.sampleB = audioThreadSampleB;
    c.sampleMix = sampleBlendParam->load();
    c.layerSample = audioThreadLayer;
    c.layerMix = (blendParams[modelIndex] != nullptr) ? blendParams[modelIndex]->load() : 0.0f;
    c.builtInSampleA = builtInSample707Kick1;
    c.builtInSampleB = builtInSample707Kick2;
    c.builtInMix = kick707MixParam->load();

    return c;
}

void KickLabProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    float* mono = buffer.getWritePointer (0);

    engine.setControls (readControls());

    if (auditionPending.exchange (false))
    {
        engine.noteOn (36, 1.0f);
        visualizerFeed.hits.fetch_add (1);
    }

    combinedMidi.clear();
    combinedMidi.addEvents (midiMessages, 0, numSamples, 0);
    addPlayerHits (numSamples);

    // Sample-accurate MIDI handling
    int position = 0;
    for (const auto metadata : combinedMidi)
    {
        const int eventPos = juce::jlimit (0, numSamples, metadata.samplePosition);
        if (eventPos > position)
        {
            engine.render (mono + position, eventPos - position);
            position = eventPos;
        }

        const auto message = metadata.getMessage();
        if (message.isNoteOn())
        {
            engine.noteOn (message.getNoteNumber(), message.getFloatVelocity());
            visualizerFeed.hits.fetch_add (1);
        }
        else if (message.isAllNotesOff() || message.isAllSoundOff())
            engine.allNotesOff();
    }

    if (position < numSamples)
        engine.render (mono + position, numSamples - position);

    updateVisualizerFeed (mono, numSamples);

    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);
}

void KickLabProcessor::updateVisualizerFeed (const float* samples, int numSamples)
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

VisualizerFeed& KickLabProcessor::getVisualizerFeed()
{
    return visualizerFeed;
}

void KickLabProcessor::requestAuditionHit()
{
    auditionPending.store (true);
}

void KickLabProcessor::setPlayerRunning (bool shouldRun)
{
    playerRunning.store (shouldRun);
}

bool KickLabProcessor::isPlayerRunning() const
{
    return playerRunning.load();
}

void KickLabProcessor::addPlayerHits (int numSamples)
{
    if (! playerRunning.load())
    {
        playerWasRunning = false;
        return;
    }

    // First beat right away when the player starts
    if (! playerWasRunning)
    {
        samplesUntilNextBeat = 0.0;
        playerWasRunning = true;
    }

    const double bpm = juce::jlimit (40.0, 300.0, static_cast<double> (bpmParam->load()));
    const double beatInterval = currentSampleRate * 60.0 / bpm;

    while (samplesUntilNextBeat < static_cast<double> (numSamples))
    {
        combinedMidi.addEvent (juce::MidiMessage::noteOn (1, 36, 1.0f), static_cast<int> (samplesUntilNextBeat));
        samplesUntilNextBeat += beatInterval;
    }

    samplesUntilNextBeat -= static_cast<double> (numSamples);
}

std::shared_ptr<const KickSample> KickLabProcessor::readMonoSample (juce::AudioFormatReader& reader) const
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

std::shared_ptr<KickSample> KickLabProcessor::readEmbeddedWav (const void* data, int size) const
{
    auto stream = std::make_unique<juce::MemoryInputStream> (data, static_cast<size_t> (size), false);
    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::AudioFormatReader> reader (wavFormat.createReaderFor (stream.release(), true));

    if (reader == nullptr)
        return nullptr;

    const auto decoded = readMonoSample (*reader);
    return decoded != nullptr ? std::make_shared<KickSample> (*decoded) : nullptr;
}

void KickLabProcessor::loadBuiltInSamples()
{
    auto kick1 = readEmbeddedWav (BinaryData::TR707Kick_wav, BinaryData::TR707Kick_wavSize);
    auto kick2 = readEmbeddedWav (BinaryData::TR707Kick2_wav, BinaryData::TR707Kick2_wavSize);
    jassert (kick1 != nullptr && kick2 != nullptr);   // An embedded 707 sample could not be decoded

    // Line kick 2 up with kick 1 so the crossfade does not phase.
    if (kick1 != nullptr && kick2 != nullptr)
        kick2->data = alignToReference (kick1->data, kick2->data, 256);

    builtInSample707Kick1 = kick1;
    builtInSample707Kick2 = kick2;
}

std::shared_ptr<const KickSample> KickLabProcessor::readSampleFile (const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    return reader != nullptr ? readMonoSample (*reader) : nullptr;
}

void KickLabProcessor::publishActiveTab()
{
    auto layerA = sampleTabs.getLayer (0);
    auto layerB = sampleTabs.getLayer (1);

    for (const auto& sample : { layerA, layerB })
        if (sample != nullptr && std::find (retainedSamples.begin(), retainedSamples.end(), sample) == retainedSamples.end())
            retainedSamples.push_back (sample);

    const juce::SpinLock::ScopedLockType lock (sampleLock);
    currentSampleA = std::move (layerA);
    currentSampleB = std::move (layerB);
}

bool KickLabProcessor::loadSampleLayer (int layer, const juce::File& file)
{
    if (! sampleTabs.loadLayer (layer, file))
        return false;

    publishActiveTab();
    return true;
}

juce::String KickLabProcessor::getSampleLayerName (int layer) const
{
    return sampleTabs.getLayerName (layer);
}

bool KickLabProcessor::hasSampleLayer (int layer) const
{
    return sampleTabs.getLayer (layer) != nullptr;
}

int KickLabProcessor::getNumSavedTabs() const
{
    return sampleTabs.getNumSaved();
}

juce::String KickLabProcessor::getSavedTabName (int tabIndex) const
{
    return sampleTabs.getSavedName (tabIndex);
}

int KickLabProcessor::getActiveSampleTab() const
{
    return sampleTabs.getActive();
}

void KickLabProcessor::selectSampleTab (int tabIndex)
{
    sampleTabs.setActive (tabIndex);
    publishActiveTab();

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

int KickLabProcessor::saveSampleTabAs (const juce::String& name)
{
    sampleTabs.setBlend (sampleBlendParam->load());
    const int index = sampleTabs.saveScratchAs (name);
    if (index >= 0)
        selectSampleTab (index);
    return index;
}

void KickLabProcessor::renameSavedTab (int tabIndex, const juce::String& newName)
{
    sampleTabs.renameSaved (tabIndex, newName);
}

void KickLabProcessor::deleteSavedTab (int tabIndex)
{
    const bool wasActive = (sampleTabs.getActive() == tabIndex);
    sampleTabs.deleteSaved (tabIndex);

    if (wasActive)
        selectSampleTab (SampleTabs::kScratch);
    else
        publishActiveTab();
}

bool KickLabProcessor::modelHasSlot (int modelIndex)
{
    return ParamIds::blendParamForModel (modelIndex) != nullptr;
}

juce::File KickLabProcessor::getSlotFolder()
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile ("KickLab").getChildFile ("Slots");
}

juce::String KickLabProcessor::getSlotKey (int modelIndex)
{
    // File-safe model name, e.g. "CR-78" -> "CR78"
    return juce::String (getKickModelSpec (modelIndex).name).retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
}

juce::File KickLabProcessor::findSlotFile (int modelIndex) const
{
    // A slot file is stored as "<key>__<original file name>".
    const auto prefix = getSlotKey (modelIndex) + "__";
    for (const auto& entry : juce::RangedDirectoryIterator (getSlotFolder(), false, prefix + "*", juce::File::findFiles))
        return entry.getFile();

    return {};
}

void KickLabProcessor::loadSlotsFromDisk()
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

void KickLabProcessor::publishSlot (int modelIndex, std::shared_ptr<const KickSample> sample)
{
    if (sample != nullptr)
        retainedSamples.push_back (sample);

    const juce::SpinLock::ScopedLockType lock (sampleLock);
    modelSlots[static_cast<size_t> (modelIndex)] = std::move (sample);
}

bool KickLabProcessor::loadModelSlot (int modelIndex, const juce::File& file)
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
        DBG ("KickLab: could not copy the slot sample to " + copy.getFullPathName());

    publishSlot (modelIndex, sample);
    modelSlotNames[static_cast<size_t> (modelIndex)] = file.getFileName();
    return true;
}

void KickLabProcessor::clearModelSlot (int modelIndex)
{
    if (! modelHasSlot (modelIndex))
        return;

    if (const auto file = findSlotFile (modelIndex); file.existsAsFile())
        file.deleteFile();

    publishSlot (modelIndex, nullptr);
    modelSlotNames[static_cast<size_t> (modelIndex)].clear();
}

bool KickLabProcessor::isModelSlotLoaded (int modelIndex) const
{
    return modelHasSlot (modelIndex) && modelSlotNames[static_cast<size_t> (modelIndex)].isNotEmpty();
}

juce::String KickLabProcessor::getModelSlotName (int modelIndex) const
{
    return modelHasSlot (modelIndex) ? modelSlotNames[static_cast<size_t> (modelIndex)] : juce::String();
}

void KickLabProcessor::timerCallback()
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

    // use_count() == 1 also counts our local copies, so in-use samples are checked first.
    retainedSamples.erase (std::remove_if (retainedSamples.begin(), retainedSamples.end(),
                                           [&] (const auto& s) { return ! isInUse (s) && s.use_count() == 1; }),
                           retainedSamples.end());
}

juce::AudioProcessorValueTreeState& KickLabProcessor::getValueTreeState()
{
    return parameters;
}

juce::AudioProcessorEditor* KickLabProcessor::createEditor()
{
    return new KickLabEditor (*this);
}

bool KickLabProcessor::hasEditor() const
{
    return true;
}

const juce::String KickLabProcessor::getName() const
{
    return JucePlugin_Name;
}

bool KickLabProcessor::acceptsMidi() const
{
    return true;
}

bool KickLabProcessor::producesMidi() const
{
    return false;
}

bool KickLabProcessor::isMidiEffect() const
{
    return false;
}

double KickLabProcessor::getTailLengthSeconds() const
{
    return 4.0;
}

int KickLabProcessor::getNumPrograms()
{
    return 1;
}

int KickLabProcessor::getCurrentProgram()
{
    return 0;
}

void KickLabProcessor::setCurrentProgram (int)
{
}

const juce::String KickLabProcessor::getProgramName (int)
{
    return {};
}

void KickLabProcessor::changeProgramName (int, const juce::String&)
{
}

void KickLabProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    state.setProperty (kSamplePathProperty, sampleTabs.getScratchFile (0).getFullPathName(), nullptr);
    state.setProperty (kSamplePathBProperty, sampleTabs.getScratchFile (1).getFullPathName(), nullptr);
    state.setProperty (kActiveTabProperty, sampleTabs.getSavedId (sampleTabs.getActive()), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void KickLabProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    const auto state = juce::ValueTree::fromXml (*xml);
    parameters.replaceState (state);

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
}

// Plugin entry point
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KickLabProcessor();
}
