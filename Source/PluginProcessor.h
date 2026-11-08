#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "Dsp/BandAnalyzer.h"
#include "Dsp/KickEngine.h"
#include "SampleTabs.h"
#include "NoteLocks.h"
#include "Automation.h"
#include "Dsp/StepSequencer.h"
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

    // Step sequencer, started by PLAY. In a host it follows the transport (it plays while
    // the host plays); in the standalone app it runs at the BPM.
    void setPlayerRunning (bool shouldRun);   // Play / pause: pausing keeps the position
    bool isPlayerRunning() const;

    // CUE, like a CD player, with the cue point at the start of the sequence: while
    // playing, stops and goes back to the start; while paused, plays from the start as
    // long as it is held. Play pressed meanwhile keeps the playback going.
    void cueDown();
    void cueUp();
    bool isCuePreviewing() const;
    void keepPlayingAfterCue();

    // Pitch bend, to line the sequencer up with another player by ear: while held, the
    // tempo moves up or down (gradually, up to the bend range); released, it snaps back.
    // A MIDI pitch wheel does the same. Only the free-running sequencer (standalone) bends.
    void startPitchBend (int direction);   // -1 slower, +1 faster
    void stopPitchBend();
    double getCurrentPitchBend() const;    // -0.05 .. 0.05
    bool isStepOn (int step) const;
    void setStepOn (int step, bool shouldBeOn);
    int getCurrentStep() const;   // -1 when not playing
    int getSequenceLength() const;

    // Automation (message thread): with record armed, the sound controls being touched are
    // recorded over the sequencer loop while it plays, replacing what was there.
    void setRecordArmed (bool shouldRecord);
    bool isRecordArmed() const;
    void setParamTouched (int param, bool isTouched);   // NoteLocks param, from a knob drag
    bool hasAutomation (int param) const;
    bool getAutomatedValueNow (int param, float& value) const;   // Under the playhead, while playing
    void clearAutomation (int param);
    void clearAllAutomation();
    void syncAutomationLength();   // Repeats the automation when the sequence gets longer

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

    // Locks (message thread). A key is a MIDI note (0..127, P-LOCK) or a sequencer step
    // (kStepKeyBase + step). Note locks are those of the active saved tab when the Sample
    // model plays a saved tab, otherwise the session's; step locks belong to the session.
    static constexpr int kStepKeyBase = NoteLocks::kNumNotes;
    bool isNoteLockModeOn() const;
    int getLastPlayedNote() const;   // -1 before the first note
    int getNoteOnCount() const;      // Increases with every note played, to spot repeated notes
    bool hasNoteLock (int note, int param) const;
    float getNoteLock (int note, int param) const;
    void setNoteLock (int note, int param, float value);
    void clearNoteLock (int note, int param);
    void clearNoteLocks (int note);
    void clearAllNoteLocks (int key);   // Every note (a note key) or every step (a step key)
    int countNoteLocks (int note) const;

    // Source lock: the note plays another model, or another tab of the Sample model
    // (tabIndex: SampleTabs::kScratch or a saved tab). Locking a tab also locks its A/B blend.
    void setNoteSource (int note, int model, int tabIndex);
    void clearNoteSource (int note);
    int getNoteSourceModel (int note) const;   // -1 without a source lock
    int getNoteSourceTab (int note) const;     // kScratch, or the saved tab's index

    // Layers of any tab (SampleTabs::kScratch or a saved index), for the editor
    bool hasTabLayer (int tabIndex, int layer) const;
    juce::String getTabLayerName (int tabIndex, int layer) const;

    juce::AudioProcessorValueTreeState& getValueTreeState();

    // Read by the editor's arc visualizer
    VisualizerFeed& getVisualizerFeed();

private:
    using SoundValues = std::array<float, NoteLocks::numParams>;

    KickControls readControls();
    void applySoundValues (KickControls& controls, const SoundValues& values) const;
    void startNote (int note, float velocity, const KickControls& baseControls, int step = -1, double automationPosition = -1.0);
    void updateLiveTimbre (const KickControls& baseControls, int samplePosition);
    void recordAutomation (int numSamples);
    void publishAutomationForEditor();
    void applyAutomation (SoundValues& values, double position) const;   // Recorded values of the controls not being touched
    double automationPositionAt (int samplePosition) const;              // In steps; -1 when the sequencer is not running
    void assignSamples (KickControls& controls, const std::shared_ptr<const KickSample>& sampleA,
                        const std::shared_ptr<const KickSample>& sampleB) const;

    bool locksFollowTab() const;
    NoteLocks& editableLocks();
    const NoteLocks& editableLocks() const;
    NoteLocks& locksForKey (int key);               // Note or step locks
    const NoteLocks& locksForKey (int key) const;
    static int lockIndex (int key);                 // Note number or step index
    void markLocksEdited();
    void publishNoteLocks();
    void flushTabLocks();   // Writes pending edits of the active saved tab's locks to disk
    void loadTabLocks();
    std::shared_ptr<const KickSample> readMonoSample (juce::AudioFormatReader& reader) const;
    std::shared_ptr<const KickSample> readSampleFile (const juce::File& file);
    void publishActiveTab();
    void loadBuiltInSamples();
    std::shared_ptr<KickSample> readEmbeddedWav (const void* data, int size) const;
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
    VisualizerFeed visualizerFeed;
    BandAnalyzer bandAnalyzer;

    // Built-in player state (audio thread, except playerRunning)
    std::atomic<bool> playerRunning { false };
    std::atomic<bool> bpmFollowsHost { true };
    std::atomic<float> hostBpm { 0.0f };
    bool sequencerWasRunning = false;
    std::atomic<double> freePositionNow { 0.0 };   // Free-running position, for cueDown
    std::atomic<double> cuePosition { 0.0 };
    std::atomic<double> pendingSeek { -1.0 };      // Applied by the audio thread (-1: none)
    std::atomic<bool> cuePreviewing { false };

    // Pitch bend (see startPitchBend)
    std::atomic<double> bendTarget { 0.0 };
    std::atomic<bool> bendSnap { false };
    std::atomic<double> bendPublished { 0.0 };
    double bendAmount = 0.0;   // Audio thread
    void updatePitchBend (int numSamples);
    bool hostIsPlaying = false;     // Read at the start of each block
    double hostPpq = 0.0;
    StepSequencer sequencer;
    std::array<StepSequencer::Event, 64> sequencerEvents {};
    std::atomic<std::uint64_t> stepPattern { 0x1111u };   // Kick on every beat
    std::atomic<int> currentStep { -1 };
    std::atomic<float>* seqLengthParam = nullptr;
    std::atomic<float>* seqShuffleParam = nullptr;
    int renderSequencer (int numSamples);

    // Automation
    Automation automation;
    std::atomic<bool> recordArmed { false };
    std::atomic<std::uint32_t> touchedParams { 0 };
    bool sequencerRunningNow = false;          // Audio thread, this block
    int automationLoopSteps = 16;              // Audio thread, this block
    std::atomic<double> playheadPosition { -1.0 };   // In steps, for the editor (-1: stopped)
    bool automationAvailable = false;          // Audio thread: automation lock held this block

    // One recording pass per control (audio thread)
    struct RecordPass
    {
        bool active = false;
        float lastValue = 0.0f;
        double lastChange = 0.0;      // Absolute positions, in steps
        double previousBlock = 0.0;
    };
    std::array<RecordPass, NoteLocks::numParams> recordPasses {};

    // For the editor, written by the audio thread
    std::array<std::atomic<bool>, NoteLocks::numParams> automationExists {};
    std::array<std::atomic<float>, NoteLocks::numParams> automationNow {};
    int lastSequenceLength = 16;               // Message thread, see syncAutomationLength
    double currentSampleRate = 44100.0;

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
    // slots into audioThreadSlots with the same try-lock (locked notes may play another model).
    std::array<std::shared_ptr<const KickSample>, kNumModels> modelSlots;
    std::array<juce::String, kNumModels> modelSlotNames;
    std::array<std::shared_ptr<const KickSample>, kNumModels> audioThreadSlots;

    // Embedded samples for the 707 model (kick 1 and kick 2), loaded once at construction.
    std::shared_ptr<const KickSample> builtInSample707Kick1;
    std::shared_ptr<const KickSample> builtInSample707Kick2;
    std::shared_ptr<const KickSample> builtInSampleLinnDrum;   // LinnDrum model: single kick

    // What the audio thread needs for a note's source lock, resolved on the message thread
    struct NoteSource
    {
        int model = -1;
        std::shared_ptr<const KickSample> sampleA;
        std::shared_ptr<const KickSample> sampleB;
    };

    struct PublishedLocks
    {
        NoteLocks locks;
        std::array<NoteSource, NoteLocks::kNumNotes> sources;
    };

    std::shared_ptr<const PublishedLocks> makePublished (const NoteLocks& locks) const;

    // Note locks: edited on the message thread, published as immutable copies under
    // noteLockLock; the audio thread takes them with a try-lock. retainedNoteLocks keeps
    // every published copy alive until the audio thread has let go of it.
    NoteLocks sessionLocks;
    NoteLocks tabLocks;
    bool tabLocksDirty = false;
    juce::SpinLock noteLockLock;
    std::shared_ptr<const PublishedLocks> publishedSessionLocks;
    std::shared_ptr<const PublishedLocks> publishedTabLocks;
    std::shared_ptr<const PublishedLocks> audioThreadSessionLocks;
    std::shared_ptr<const PublishedLocks> audioThreadTabLocks;
    NoteLocks stepLocks;
    std::shared_ptr<const PublishedLocks> publishedStepLocks;
    std::shared_ptr<const PublishedLocks> audioThreadStepLocks;
    std::vector<std::shared_ptr<const PublishedLocks>> retainedNoteLocks;
    std::array<std::atomic<float>*, NoteLocks::numParams> soundParams {};
    SoundValues baseSoundValues {};
    std::atomic<int> lastPlayedNote { -1 };
    std::atomic<int> noteOnCount { 0 };
    std::atomic<float>* noteLocksParam = nullptr;

    std::atomic<float>* modelParam = nullptr;
    std::atomic<float>* bpmParam = nullptr;
    std::atomic<float>* sampleBlendParam = nullptr;
    std::atomic<float>* keyTrackingParam = nullptr;
    std::atomic<float>* loopSyncParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FavKicksProcessor)
};
