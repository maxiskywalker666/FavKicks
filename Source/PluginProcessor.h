#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "Dsp/BandAnalyzer.h"
#include "Dsp/KickEngine.h"
#include "SampleTabs.h"
#include "VisualizerFeed.h"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

class FavKicksProcessor : public juce::AudioProcessor,
                         private juce::Timer,
                         private juce::AudioProcessorValueTreeState::Listener
{
public:
    FavKicksProcessor();
    ~FavKicksProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Called from the editor's audition button and the H key: press plays a note,
    // release ends it (the gate of the envelopes).
    void requestAuditionHit();
    void requestAuditionRelease();

    // Built-in player: one kick per beat (4/4) at the BPM parameter, independent of the host.
    void setPlayerRunning (bool shouldRun);
    bool isPlayerRunning() const;

    // Tempo: follows the host's tempo until the BPM is changed by hand.
    // getHostBpm() returns 0 when the host gives no tempo (standalone).
    bool isBpmFollowingHost() const;
    void setBpmFollowsHost (bool shouldFollow);
    float getHostBpm() const;

    // Tempo in use: the host's when following it, otherwise the BPM parameter.
    float getCurrentTempo() const;

    // SAMPLE tab and saved tabs (message thread only). Each tab has two layers, A (0) and B (1).
    bool loadSampleLayer (int layer, const juce::File& file);
    juce::String getSampleLayerName (int layer) const;
    bool hasSampleLayer (int layer) const;
    int getNumSavedTabs() const;
    juce::String getSavedTabName (int tabIndex) const;
    int getActiveSampleTab() const;                     // SampleTabs::kScratch = the SAMPLE tab
    void selectSampleTab (int tabIndex);                // Also selects the Sample model
    int saveSampleTabAs (const juce::String& name);     // Returns the new tab's index, or -1
    void deleteSavedTab (int tabIndex);
    void renameSavedTab (int tabIndex, const juce::String& newName);

    // Sample slots of the synth models (one per model, message thread only).
    // Loaded files are copied to the user's application data folder and reloaded
    // by every FavKicks instance, so a slot stays filled until it is cleared or replaced.
    static bool modelHasSlot (int modelIndex);
    bool loadModelSlot (int modelIndex, const juce::File& file);
    void clearModelSlot (int modelIndex);
    bool isModelSlotLoaded (int modelIndex) const;
    juce::String getModelSlotName (int modelIndex) const;

    juce::AudioProcessorValueTreeState& getValueTreeState();

    // Read by the editor's arc visualizer
    VisualizerFeed& getVisualizerFeed();

private:
    KickControls readControls();
    std::shared_ptr<const KickSample> readMonoSample (juce::AudioFormatReader& reader) const;
    std::shared_ptr<const KickSample> readSampleFile (const juce::File& file);
    void publishActiveTab();
    void loadBuiltInSamples();
    std::shared_ptr<KickSample> readEmbeddedWav (const void* data, int size) const;
    void addPlayerHits (int numSamples);
    void updateVisualizerFeed (const float* samples, int numSamples);
    void timerCallback() override;
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void readHostTempo();

    static constexpr size_t kNumModels = static_cast<size_t> (KickModelId::Count);
    static juce::File getSlotFolder();
    static juce::String getSlotKey (int modelIndex);
    juce::File findSlotFile (int modelIndex) const;
    void loadSlotsFromDisk();
    void publishSlot (int modelIndex, std::shared_ptr<const KickSample> sample);

    juce::AudioProcessorValueTreeState parameters;
    KickEngine engine;
    std::atomic<bool> auditionPending { false };
    std::atomic<bool> auditionReleasePending { false };
    double samplesUntilPlayerNoteOff = -1.0;   // Gate of the built-in player's notes
    VisualizerFeed visualizerFeed;
    BandAnalyzer bandAnalyzer;

    // Built-in player state (audio thread, except playerRunning)
    std::atomic<bool> playerRunning { false };
    std::atomic<bool> bpmFollowsHost { true };
    std::atomic<float> hostBpm { 0.0f };
    bool playerWasRunning = false;
    double samplesUntilNextBeat = 0.0;
    double currentSampleRate = 44100.0;
    juce::MidiBuffer combinedMidi;   // Host MIDI plus player hits, preallocated

    // Sample handling. The message thread publishes the active tab's layers (currentSampleA/B)
    // under sampleLock; the audio thread copies them with a try-lock (never blocks).
    // retainedSamples keeps every sample alive so none is ever freed on the audio thread.
    juce::AudioFormatManager formatManager;
    juce::SpinLock sampleLock;
    std::shared_ptr<const KickSample> currentSampleA;
    std::shared_ptr<const KickSample> currentSampleB;
    std::shared_ptr<const KickSample> audioThreadSampleA;
    std::shared_ptr<const KickSample> audioThreadSampleB;
    std::vector<std::shared_ptr<const KickSample>> retainedSamples;
    SampleTabs sampleTabs;

    // Synth model slots: modelSlots is guarded by sampleLock, the audio thread copies the
    // selected model's slot into audioThreadLayer with the same try-lock.
    std::array<std::shared_ptr<const KickSample>, kNumModels> modelSlots;
    std::array<juce::String, kNumModels> modelSlotNames;
    std::shared_ptr<const KickSample> audioThreadLayer;
    std::array<std::atomic<float>*, kNumModels> blendParams {};

    // Embedded samples for the 707 model (kick 1 and kick 2), loaded once at construction.
    std::shared_ptr<const KickSample> builtInSample707Kick1;
    std::shared_ptr<const KickSample> builtInSample707Kick2;
    std::shared_ptr<const KickSample> builtInSampleLinnDrum;   // LinnDrum model: single kick

    std::atomic<float>* modelParam = nullptr;
    std::atomic<float>* tuneParam = nullptr;
    std::atomic<float>* decayParam = nullptr;
    std::atomic<float>* clickParam = nullptr;
    std::atomic<float>* toneParam = nullptr;
    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* levelParam = nullptr;
    std::atomic<float>* compressParam = nullptr;
    std::atomic<float>* bpmParam = nullptr;
    std::atomic<float>* kick707MixParam = nullptr;
    std::atomic<float>* sampleBlendParam = nullptr;
    std::atomic<float>* keyTrackingParam = nullptr;
    std::atomic<float>* ampAttackParam = nullptr;
    std::atomic<float>* ampDecayParam = nullptr;
    std::atomic<float>* ampSustainParam = nullptr;
    std::atomic<float>* ampReleaseParam = nullptr;
    std::atomic<float>* filterTypeParam = nullptr;
    std::atomic<float>* filterFreqParam = nullptr;
    std::atomic<float>* filterResoParam = nullptr;
    std::atomic<float>* filterEnvParam = nullptr;
    std::atomic<float>* filterAttackParam = nullptr;
    std::atomic<float>* filterDecayParam = nullptr;
    std::atomic<float>* filterSustainParam = nullptr;
    std::atomic<float>* filterReleaseParam = nullptr;
    std::atomic<float>* loopLengthParam = nullptr;
    std::atomic<float>* loopReleaseParam = nullptr;
    std::atomic<float>* loopSyncParam = nullptr;
    std::atomic<float>* loopDivisionParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FavKicksProcessor)
};
