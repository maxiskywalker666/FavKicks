#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"
#include "UI/FavKicksLookAndFeel.h"
#include "UI/ModelKeyButton.h"
#include "UI/TempoSlider.h"
#include "UI/ArcVisualizer.h"

#include <array>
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
    void selectSampleModel();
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

    // Key row: model keys, saved tab keys and the "+ save" key, scrollable
    void rebuildUserTabKeys();
    void refreshKeyStates();
    void layoutKeys();
    void showTabMenu (int tabIndex);
    void askNameAndSaveTab();
    void askNameAndRenameTab (int tabIndex);
    void askAndDeleteTab (int tabIndex);
    bool isSampleTabActive (int tabIndex) const;

    FavKicksProcessor& kickProcessor;

    // Declared first so it outlives every component that uses it.
    FavKicksLookAndFeel lookAndFeel;

    std::array<std::unique_ptr<ModelKeyButton>, kNumModels> modelKeys;
    std::unique_ptr<juce::ParameterAttachment> modelAttachment;

    juce::ToggleButton keyTrackingButton { "Key track" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> keyTrackingAttachment;

    juce::TextButton hitButton { "Hit" };
    juce::TextButton resetButton { "Reset" };

    // Electric arc display in the header, between the subtitle and the tempo
    ArcVisualizer arcVisualizer;

    // Built-in 4/4 player
    juce::TextButton playButton { "Play" };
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

    // Saved tabs are keys right of SAMPLE (right-click: rename / delete), followed by a
    // "+ save" key while the SAMPLE tab holds a sample. All keys scroll horizontally.
    juce::Viewport keysViewport;
    juce::Component keysHolder;
    std::vector<std::unique_ptr<ModelKeyButton>> userTabKeys;
    juce::StringArray userTabNames;   // To detect renamed, added or removed tabs
    std::unique_ptr<ModelKeyButton> saveTabKey;
    std::unique_ptr<juce::AlertWindow> tabDialog;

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

    // LOOP: the loop knob shows Loop (ms) or Loop Division (synced), switched by loopSyncButton.
    juce::TextButton loopSyncButton { "Sync" };
    bool loopKnobSynced = false;
    void updateLoopMode();
    void setLoopSync (bool shouldSync);   // Converts the length so the loop does not jump
    juce::Rectangle<int> envelopeScreenBounds;   // AMP ENVELOPE screen, set in layoutKnobGroups

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FavKicksEditor)
};
