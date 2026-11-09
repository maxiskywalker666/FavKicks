#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "Dsp/BandAnalyzer.h"
#include "Dsp/KickEngine.h"
#include "KickLibrary.h"
#include "PatternLibrary.h"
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
    double getCurrentPitchBend() const;    // -0.10 .. 0.10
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

    // Kicks (message thread). A kick is a model with all its sound settings and samples.
    // The model keys are unsaved starting points (one per model, kept with the session);
    // saved kicks are the user's favourites, shared by every FavKicks instance. Edits of a
    // saved kick stay pending (modified) until it is saved or reverted.
    static constexpr int kScratchKick = -1;
    int getNumSavedKicks() const;
    juce::String getSavedKickName (int index) const;
    int getSavedKickModel (int index) const;
    bool isSavedKickModified (int index) const;
    int getActiveKick() const;   // Saved index, or kScratchKick (the model key of the model param)
    void selectScratchKick (int model);
    void selectSavedKick (int index);
    int saveKickAs (const juce::String& name);   // New saved kick from the one playing; returns its index or -1
    bool saveActiveKick();
    void revertActiveKick();
    void renameSavedKick (int index, const juce::String& newName);
    void deleteSavedKick (int index);

    // The Sample draft: a new, unsaved kick of the Sample model, opened by "+ Add" as a
    // "Sample" tab. Saving it (with a name) makes it a saved kick and closes the draft.
    bool isSampleDraftOpen() const;
    bool isSampleDraftModified() const;   // Has samples or settings of its own
    void openSampleDraft();               // Opens it if needed, and plays it
    void closeSampleDraft();              // Discards it; the kick played before comes back

    // Samples of the playing kick: layer A (0) is the Sample model's first layer, or the
    // sample layered with a synth model; layer B (1) is the Sample model's second layer.
    // The model keys of synth models share their layered sample with every instance.
    static bool modelHasSlot (int modelIndex);   // Synth models that can layer a sample
    bool loadKickLayer (int layer, const juce::File& file);
    void clearKickLayer (int layer);
    bool hasKickLayer (int layer) const;
    juce::String getKickLayerName (int layer) const;

    // Same, for any kick (savedIndex: kScratchKick for the model key of model)
    bool hasKickLayerOf (int model, int savedIndex, int layer) const;
    juce::String getKickLayerNameOf (int model, int savedIndex, int layer) const;

    // Patterns (message thread). A pattern holds the steps, length, shuffle, P-LOCK mode,
    // note and step locks and the automation. PATTERN is the unsaved starting point; saved
    // patterns live in a library shared by every instance. While the sequencer plays, a
    // selected pattern takes over at the end of the loop.
    static constexpr int kScratchPattern = -1;
    static constexpr int kNoPattern = -2;
    int getNumSavedPatterns() const;
    juce::String getSavedPatternName (int index) const;
    bool isPatternModified (int index) const;
    int getActivePattern() const;
    int getQueuedPattern() const;   // kNoPattern when none waits for the loop end
    void selectPattern (int index);
    void selectPatternNow (int index);   // Without waiting for the loop end, in step with the playhead
    int savePatternAs (const juce::String& name);
    bool saveActivePattern();
    void revertActivePattern();
    void renameSavedPattern (int index, const juce::String& newName);
    void deleteSavedPattern (int index);

    // Kick changes (message thread), part of the pattern: with record armed while the
    // sequencer plays, choosing a kick records it at the nearest step instead of changing
    // the default kick. Choosing the default kick records a return to it. From a change on,
    // the notes play that kick, with its own settings (automation and locks apply on top).
    bool recordKickChange (int model, int savedIndex);   // False when the sequencer is not playing
    void clearKickChanges();
    bool hasKickChanges() const;
    bool getKickChangeNow (int& model, int& savedIndex) const;   // The pattern's kick under the playhead, if not the default

    // Locks (message thread), part of the pattern. A key is a MIDI note (0..127, P-LOCK)
    // or a sequencer step (kStepKeyBase + step).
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

    // Source lock: the note plays another kick (a model key or a saved kick), with that
    // kick's own settings; the note's other locks apply on top.
    void setNoteSource (int note, int model, int savedIndex);
    void clearNoteSource (int note);
    int getNoteSourceModel (int note) const;   // -1 without a source lock
    int getNoteSourceKick (int note) const;    // Saved index, or kScratchKick

    juce::AudioProcessorValueTreeState& getValueTreeState();

    // Read by the editor's arc visualizer
    VisualizerFeed& getVisualizerFeed();

private:
    using SoundValues = std::array<float, NoteLocks::numParams>;

    KickControls readControls();
    void applySoundValues (KickControls& controls, const SoundValues& values, bool loopSync) const;
    void startNote (int note, float velocity, const KickControls& baseControls, int step = -1, double automationPosition = -1.0);
    void updateLiveTimbre (const KickControls& baseControls, int samplePosition);
    void recordAutomation (int numSamples);
    void publishAutomationForEditor();
    void applyAutomation (SoundValues& values, double position) const;   // Recorded values of the controls not being touched
    double automationPositionAt (int samplePosition) const;              // In pattern steps; -1 when the sequencer is not running
    void assignSamples (KickControls& controls, const std::shared_ptr<const KickSample>& layerA,
                        const std::shared_ptr<const KickSample>& layerB) const;

    // Kicks
    KickSettings* activeKickSettings();
    const KickSettings* activeKickSettings() const;
    const KickSettings* findKick (int model, int savedIndex) const;   // The playing one is captured first
    KickSettings readLiveKick() const;      // Model and values from the parameters, layers of the active kick
    void captureActiveKick();               // Parameters -> active kick
    void applyKickToParameters (const KickSettings& settings);
    void switchToKick (int savedIndex, int scratchModel);
    void publishActiveKick();               // Samples of the active kick to the audio thread
    void retainSample (const std::shared_ptr<const KickSample>& sample);
    void writeKicksState (juce::ValueTree& state);
    void readKicksState (const juce::ValueTree& kicks, const juce::ValueTree& state);
    void loadLayerFromPath (KickSettings& settings, int layer, const juce::String& path, const KickSettings* saved);

    // Patterns
    PatternData capturePattern();
    void applyPattern (const PatternData& data);
    void switchToPattern (int index);
    void markPatternEdited();
    void checkQueuedPattern();
    void writePatternsState (juce::ValueTree& state);
    void readPatternsState (const juce::ValueTree& patterns);

    // Note locks
    NoteLocks& locksForKey (int key);               // Note or step locks
    const NoteLocks& locksForKey (int key) const;
    static int lockIndex (int key);                 // Note number or step index
    void markLocksEdited();
    void publishNoteLocks();
    std::shared_ptr<const KickSample> readMonoSample (juce::AudioFormatReader& reader) const;
    std::shared_ptr<const KickSample> readSampleFile (const juce::File& file);
    void loadBuiltInSamples();
    std::shared_ptr<KickSample> readEmbeddedWav (const void* data, int size) const;
    void updateVisualizerFeed (const float* samples, int numSamples);
    void timerCallback() override;
    void housekeeping();
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void readHostTempo();

    static constexpr size_t kNumModels = static_cast<size_t> (KickModelId::Count);
    static juce::File getSlotFolder();
    static juce::String getSlotKey (int modelIndex);
    static juce::File findSlotFile (int modelIndex);
    void loadSlotsFromDisk();
    bool storeSlotFile (int modelIndex, const juce::File& file);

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
    std::atomic<int> pendingOriginLoop { 0 };   // Next pattern starts after this loop length (0: none)
    std::atomic<int> pendingOriginRebase { 0 };   // Pattern switched mid-loop: keep the step, counted from this loop length's start
    std::atomic<float>* seqLengthParam = nullptr;
    std::atomic<float>* seqShuffleParam = nullptr;
    int renderSequencer (int numSamples);

    // Automation
    Automation automation;
    std::atomic<bool> recordArmed { false };
    std::atomic<std::uint32_t> touchedParams { 0 };
    std::atomic<bool> automationRecorded { false };   // Set by the audio thread, marks the pattern edited
    bool sequencerRunningNow = false;          // Audio thread, this block
    int automationLoopSteps = 16;              // Audio thread, this block
    std::atomic<double> playheadPosition { -1.0 };   // In pattern steps, for the editor (-1: stopped)
    bool automationAvailable = false;          // Audio thread: automation lock held this block

    // One recording pass per control (audio thread)
    struct RecordPass
    {
        bool active = false;
        float lastValue = 0.0f;
        double lastChange = 0.0;      // Pattern positions, in steps
        double previousBlock = 0.0;
    };
    std::array<RecordPass, NoteLocks::numParams> recordPasses {};

    // For the editor, written by the audio thread
    std::array<std::atomic<bool>, NoteLocks::numParams> automationExists {};
    std::array<std::atomic<float>, NoteLocks::numParams> automationNow {};
    int lastSequenceLength = 16;               // Message thread, see syncAutomationLength
    double currentSampleRate = 44100.0;

    // Sample handling. The message thread publishes the active kick's layers under
    // sampleLock; the audio thread copies them with a try-lock (never blocks).
    // retainedSamples keeps every sample alive so none is ever freed on the audio thread.
    juce::AudioFormatManager formatManager;
    juce::SpinLock sampleLock;
    std::shared_ptr<const KickSample> currentLayerA;
    std::shared_ptr<const KickSample> currentLayerB;
    std::shared_ptr<const KickSample> audioThreadLayerA;
    std::shared_ptr<const KickSample> audioThreadLayerB;
    std::vector<std::shared_ptr<const KickSample>> retainedSamples;

    // Kicks: one scratch kick per model, and the saved ones
    KickLibrary kickLibrary;
    KickSettings defaultKick;                         // Every value at its default
    std::array<KickSettings, kNumModels> scratchKicks;
    int activeKick = kScratchKick;
    bool sampleDraftOpen = false;
    int kickBeforeDraft = kScratchKick;               // To come back to when the draft is discarded
    int modelBeforeDraft = 0;
    void resetSampleDraft();
    int scratchModel = 0;                             // Model of the active scratch kick
    std::array<float, KickParams::numParams> lastCapturedValues {};
    std::array<std::atomic<float>*, KickParams::numParams> kickParams {};

    // Patterns
    PatternLibrary patternLibrary;
    PatternData scratchPattern;                       // The PATTERN key's, while another plays
    int activePattern = kScratchPattern;
    int queuedPattern = kNoPattern;
    std::atomic<int> patternRevision { 0 };
    int cleanRevision = 0;                            // Revision of the last load or save
    bool activePatternStartsModified = false;         // Loaded with pending edits
    std::atomic<bool> applyingPattern { false };      // Parameter changes made by a pattern load
    int housekeepingCountdown = 0;

    // Embedded samples for the 707 model (kick 1 and kick 2), loaded once at construction.
    std::shared_ptr<const KickSample> builtInSample707Kick1;
    std::shared_ptr<const KickSample> builtInSample707Kick2;
    std::shared_ptr<const KickSample> builtInSampleLinnDrum;   // LinnDrum model: single kick

    // What the audio thread needs for a note's source lock, resolved on the message thread:
    // the source kick's model, samples and settings.
    struct NoteSource
    {
        int model = -1;
        std::shared_ptr<const KickSample> layerA;
        std::shared_ptr<const KickSample> layerB;
        SoundValues values {};
        bool loopSync = false;
    };

    struct PublishedLocks
    {
        NoteLocks locks;
        std::array<NoteSource, NoteLocks::kNumNotes> sources;
    };

    std::shared_ptr<const PublishedLocks> makePublished (const NoteLocks& locks) const;
    bool resolveKick (int model, const juce::String& kickId, const KickSettings& live, NoteSource& source) const;

    // Kick changes: edited on the message thread, published resolved like the note locks
    struct PublishedKickLane
    {
        int count = 0;
        std::array<KickChange, Automation::kMaxSteps> changes;
        std::array<NoteSource, Automation::kMaxSteps> sources;   // model -1: the default kick
    };

    std::vector<KickChange> kickChanges;
    std::shared_ptr<const PublishedKickLane> publishedKickLane;
    std::shared_ptr<const PublishedKickLane> audioThreadKickLane;
    std::vector<std::shared_ptr<const PublishedKickLane>> retainedKickLanes;
    std::shared_ptr<const PublishedKickLane> makePublishedKickLane() const;
    static int findKickChange (const KickChange* changes, int count, double position, int loopSteps);   // Index, or -1
    void extendKickChanges (int oldSteps, int newSteps);

    // Note locks: edited on the message thread, published as immutable copies under
    // noteLockLock; the audio thread takes them with a try-lock. retainedNoteLocks keeps
    // every published copy alive until the audio thread has let go of it.
    NoteLocks noteLocks;
    NoteLocks stepLocks;
    juce::SpinLock noteLockLock;
    std::shared_ptr<const PublishedLocks> publishedNoteLocks;
    std::shared_ptr<const PublishedLocks> publishedStepLocks;
    std::shared_ptr<const PublishedLocks> audioThreadNoteLocks;
    std::shared_ptr<const PublishedLocks> audioThreadStepLocks;
    std::vector<std::shared_ptr<const PublishedLocks>> retainedNoteLocks;
    std::array<std::atomic<float>*, NoteLocks::numParams> soundParams {};
    SoundValues baseSoundValues {};
    std::atomic<int> lastPlayedNote { -1 };
    std::atomic<int> noteOnCount { 0 };
    std::atomic<float>* noteLocksParam = nullptr;

    std::atomic<float>* modelParam = nullptr;
    std::atomic<float>* bpmParam = nullptr;
    std::atomic<float>* keyTrackingParam = nullptr;
    std::atomic<float>* loopSyncParam = nullptr;

    // Master output volume, smoothed so turning the knob does not click
    std::atomic<float>* volumeParam = nullptr;
    std::atomic<float>* muteParam = nullptr;
    juce::SmoothedValue<float> volumeGain { 1.0f };
    float getVolumeGain() const;   // Linear gain of the volume parameter (0 at the bottom or muted)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FavKicksProcessor)
};
