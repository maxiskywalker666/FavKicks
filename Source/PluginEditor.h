#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"
#include "UI/FavKicksLookAndFeel.h"
#include "UI/ModelKeyButton.h"
#include "UI/TempoSlider.h"
#include "UI/ArcVisualizer.h"
#include "UI/StepButton.h"
#include "UI/RecordButton.h"
#include "UI/DisplaySlider.h"
#include "UI/BendKeys.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

class FavKicksEditor : public juce::AudioProcessorEditor,
                      public juce::FileDragAndDropTarget,
                      private juce::Timer
{
public:
    explicit FavKicksEditor (FavKicksProcessor& processor);
    ~FavKicksEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    // "H" plays a hit, like the HIT button (ignores key repeat while held).
    bool keyPressed (const juce::KeyPress& key) override;
    bool keyStateChanged (bool isKeyDown) override;
    void parentHierarchyChanged() override;

    // P-LOCK editing: double-click or right-click a locked knob to clear its lock.
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;

    // Drag and drop of an audio file loads it into the Sample model.
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    static constexpr int kNumKnobs = 21;
    static constexpr int kNumModels = 6;

    void setUpKnob (Knob& knob, const char* paramId, const juce::String& title);
    void setUpModelKeys();
    void showSelectedModel (int modelIndex);
    void resetToModelDefaults();
    void openSampleChooser();
    void timerCallback() override;
    void updatePlayButton();
    void updateTempoDisplay();

    // Knob groups (MACHINE, EXTRAS, AMP ENVELOPE, FILTER, FILTER ENVELOPE)
    void drawGroupPanels (juce::Graphics& g);
    void drawEnvelopePreview (juce::Graphics& g, juce::Rectangle<float> area, int firstKnob) const;
    void drawEnvelopeScreen (juce::Graphics& g, juce::Rectangle<float> area, int firstKnob) const;
    juce::Path createEnvelopePath (juce::Rectangle<float> area, int firstKnob) const;
    void drawFilterPreview (juce::Graphics& g, juce::Rectangle<float> area, int firstKnob) const;
    void layoutKnobGroups();
    void updateWellForModel (int modelIndex);
    void layoutWell (int modelIndex);
    void attachBlendSlider (const char* paramId);
    int getCurrentModel() const;
    void loadFileForCurrentModel (const juce::File& file);
    void loadSampleLayerFromFile (int layer, const juce::File& file);
    void openLayerChooser (int layer);

    // Kick row: model keys, saved kick keys and the "+ save" key, scrollable
    void rebuildKickKeys();
    void refreshKeyStates();
    void layoutKeys();
    void showModelKeyMenu (int model);
    void showKickMenu (int kickIndex);
    void showSampleDraftMenu();
    bool isSampleKey (int model) const;   // The SAMPLE model key is the "Sample" draft tab
    void askNameAndSaveKick();
    void onKickChanged();   // Another kick plays: keys, well and knobs follow

    // Pattern row of the sequencer: PATTERN, saved patterns and "+ save", scrollable
    void rebuildPatternKeys();
    void refreshPatternKeys();
    void layoutPatternKeys();
    void showPatternMenu (int patternIndex);
    void askNameAndSavePattern();

    // Name dialog shared by kicks and patterns; onName runs with the trimmed name.
    void askForName (const juce::String& title, const juce::String& message, const juce::String& defaultName,
                     const juce::String& buttonText, std::function<void (const juce::String&)> onName);
    void askToConfirm (const juce::String& title, const juce::String& message, const juce::String& buttonText,
                       std::function<void()> onConfirm);

    FavKicksProcessor& kickProcessor;

    // Declared first so it outlives every component that uses it.
    // Shared by every FavKicks editor, and made JUCE's default look while one is open,
    // so menus, sub-menus, dialogs and tooltips created anywhere get the FavKicks look.
    juce::SharedResourcePointer<FavKicksLookAndFeel> lookAndFeel;

    std::array<std::unique_ptr<ModelKeyButton>, kNumModels> modelKeys;
    std::unique_ptr<juce::ParameterAttachment> modelAttachment;

    juce::ToggleButton keyTrackingButton { "Key track" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> keyTrackingAttachment;

    // P-LOCK: with the mode on, the last played note is selected and the knobs edit its
    // locks (detached from the parameters). lockKey = -1 edits the base sound.
    juce::TextButton noteLockButton { "P-Lock" };   // In the sequencer: locks belong to the pattern
    void updateNoteLockButton();
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> noteLockAttachment;
    juce::TextButton lockNoteButton;   // Selected note in the MACHINE title; click for the menu
    int lockKey = -1;   // MIDI note, or FavKicksProcessor::kStepKeyBase + step
    int lastSeenNoteOnCount = 0;
    bool knobsEditLocks = false;
    void updateNoteLockEditing();
    void refreshLockKnobs();
    void updateLockNoteButton();
    void showLockNoteMenu();
    int findKnob (const juce::Component* component) const;   // -1 if not a knob slider
    int lockParamForKnob (int knobIndex) const;               // NoteLocks param, or -1
    const char* paramIdForKnob (int knobIndex) const;
    void attachKnob (int knobIndex);
    void onKnobValueChanged (int knobIndex);
    void onBlendValueChanged();
    void clearLockParam (int param);
    int lockParamForComponent (const juce::Component* component) const;   // Knob or blend fader, -1 otherwise

    // Model and kick shown by the keys and the well: the selected note's source lock
    // while editing P-LOCKs, otherwise the playing kick.
    int getShownModel() const;
    int getShownKick() const;   // Saved index, or FavKicksProcessor::kScratchKick
    bool attachingControl = false;   // Attachments set values: those are not P-LOCK edits
    int lastShownModel = -2;
    int lastShownKick = -2;

    juce::TextButton hitButton { "Hit" };
    juce::TextButton resetButton { "Reset" };

    // Electric arc display in the header, between the subtitle and the tempo
    ArcVisualizer arcVisualizer;

    // Master volume in the header, between the subtitle and the visualizer: analog knob,
    // value display (double-click to type a value) and the M square. Keys: M mute, K / L down / up.
    juce::Slider volumeSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volumeAttachment;
    juce::Label volumeDisplay;
    juce::TextButton muteButton { "M" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAttachment;
    juce::Rectangle<int> volumeCaptionBounds;   // "VOLUME", painted above the display
    void setUpVolume();
    void updateVolumeDisplay();
    void nudgeVolume (float deltaDb);
    void toggleMute();
    int volumeKeyDirection = 0;          // K / L held: -1 or +1, 0 when released
    double volumeKeyDownSinceMs = 0.0;   // Start of the hold, for the speed-up

    // Up / down arrows change the tempo like LePlayer's pitch keys (up slower, down faster)
    void nudgeTempo (float deltaBpm);
    void stepTempo (int steps);          // Steps of 0.05 % of the tempo
    void updateTempoKeys();              // Timer: repeats while an arrow is held, faster after a second
    int tempoKeyDirection = 0;           // -1 = up arrow (slower), +1 = down arrow (faster), 0 when released
    int tempoKeyTicks = 0;               // Timer ticks since the last step
    int tempoKeyHeldTicks = 0;           // Timer ticks since the arrow went down

    // Step sequencer transport
    juce::TextButton playButton { "Play" };
    juce::TextButton cueButton { "Cue" };
    BendKeys bendKeys;   // Pitch bend, stuck to the right of the tempo display
    bool cueButtonHeld = false;
    bool cueKeyHeld = false;
    int bendButtonDirection = 0;
    int bendKeyDirection = 0;
    void togglePlayPause();
    void setPitchBendFromControls();
    RecordButton recordButton;   // Arms automation recording
    TempoSlider bpmSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> bpmAttachment;
    juce::TextButton bpmSyncButton { "Sync" };   // Lit while the tempo follows the host

    // Blend fader in the well: kick 1 / kick 2 on the 707, synth / sample on the synth
    // models once their slot holds a sample. Re-attached to the right parameter per model.
    juce::Slider blendSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> blendAttachment;
    juce::Label blendLeftLabel;
    juce::Label blendRightLabel;
    juce::Label builtInInfoLabel;

    // Saved kicks are keys right of the model keys (right-click: save, revert, rename,
    // delete), then the "Sample" draft tab while open. They scroll horizontally; "+ Add"
    // stays at the right.
    juce::Viewport keysViewport;
    juce::Component keysHolder;
    std::vector<std::unique_ptr<ModelKeyButton>> kickKeys;
    juce::StringArray kickKeyNames;   // To detect renamed, added or removed kicks
    std::unique_ptr<ModelKeyButton> addKickKey;   // "+ Add", pinned right of the scrolling keys
    std::unique_ptr<juce::AlertWindow> nameDialog;

    juce::Viewport patternViewport;
    juce::Component patternHolder;
    std::unique_ptr<ModelKeyButton> scratchPatternKey;
    std::vector<std::unique_ptr<ModelKeyButton>> patternKeys;
    juce::StringArray patternKeyNames;
    std::unique_ptr<ModelKeyButton> savePatternKey;
    ModelKeyButton* getPatternKey (int patternIndex) const;

    juce::TextButton loadLayerBButton { "Load B" };
    juce::Label layerBNameLabel;

    juce::TextButton loadSampleButton { "Load sample" };
    juce::TextButton clearSlotButton { "Clear" };
    juce::Label sampleNameLabel;
    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::String loadErrorText;   // Shown in place of the file name after a failed load
    const char* attachedBlendParam = nullptr;
    bool fileDragHover = false;
    bool hitKeyHeld = false;
    bool hitButtonHeld = false;

    std::array<Knob, kNumKnobs> knobs;

    // Step sequencer row at the bottom: steps count, shuffle and 16 step keys.
    std::array<std::unique_ptr<StepButton>, 64> stepButtons;
    int shownStepRows = 1;        // One row of 16 keys per started group of 16 steps
    int getStepRows() const;
    void refreshAutomationDisplay();
    void setControlTouched (const juce::Component& control, bool isTouched);
    DisplaySlider seqLengthSlider { 1.0, 8 };      // One step per 8 pixels
    DisplaySlider seqShuffleSlider { 0.01, 3 };    // 1% per 3 pixels
    juce::Label seqLengthLabel;
    juce::Label seqShuffleLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> seqLengthAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> seqShuffleAttachment;
    void setUpSequencer();
    void layoutSequencer();
    void refreshSteps();
    void selectStep (int step);   // Edits the step's locks; again to go back to the base sound
    void paintStepAt (juce::Point<int> editorPosition);   // Drag over the steps: turns them on or off
    bool stepPaintValue = true;

    // LOOP: the loop knob shows Loop (ms) or Loop Division (synced), switched by loopSyncButton.
    juce::TextButton loopSyncButton { "Sync" };
    bool loopKnobSynced = false;
    void updateLoopMode();
    void setLoopSync (bool shouldSync);   // Converts the length so the loop does not jump
    juce::Rectangle<int> envelopeScreenBounds;   // AMP ENVELOPE screen, set in layoutKnobGroups

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FavKicksEditor)
};
