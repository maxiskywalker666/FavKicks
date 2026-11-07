#include "PluginEditor.h"

#include "Parameters.h"
#include "UI/Theme.h"

namespace
{
    // Fixed layout of the "Silver" panel (see the FavKicks design canvas, proposal A).
    constexpr int kWidth = 760;
    constexpr int kHeight = 500;
    constexpr int kMargin = 24;
    constexpr int kHeaderHeight = 64;
    constexpr int kStripeHeight = 6;

    constexpr int kKeysY = 81;   // LED glow starts here, the LED itself at 84
    constexpr int kKeyWidth = 76;
    constexpr int kKeyGap = 10;
    constexpr int kKeyHeight = ModelKeyButton::kLedGlow + ModelKeyButton::kLedSize + ModelKeyButton::kLedGap + 44;

    constexpr int kKeysScrollBarHeight = 7;
    constexpr int kBpmDisplayWidth = 76;   // Fits "128.00"
    constexpr int kMaxUserKeyWidth = 160;

    constexpr int kWellY = 156;
    constexpr int kWellHeight = 40;

    constexpr int kRow1Y = 204;
    constexpr int kRow2Y = 352;
    constexpr int kRowHeight = 132;
    constexpr int kRuleY = 344;
    constexpr int kSectionLabelWidth = 80;
    constexpr int kKnobSlotWidth = 104;
    constexpr int kKnobSlotGap = 6;
    constexpr int kKnobLabelHeight = 20;
    constexpr int kKnobTextBoxHeight = 20;

    const char* const kAudioFileExtensions = "wav;aif;aiff;flac;mp3;ogg;m4a";

    struct KnobInfo
    {
        const char* paramId;
        const char* title;
    };

    // First five: the controls found on the original machines. Last five: extras.
    const KnobInfo kKnobInfos[] =
    {
        { ParamIds::tune,        "Tune" },
        { ParamIds::decay,       "Decay" },
        { ParamIds::click,       "Attack" },
        { ParamIds::tone,        "Tone" },
        { ParamIds::level,       "Level" },
        { ParamIds::pitchAmount, "Pitch amt" },
        { ParamIds::pitchDecay,  "Pitch decay" },
        { ParamIds::drive,       "Drive" },
        { ParamIds::velocity,    "Velocity" },
        { ParamIds::compress,    "Compress" }
    };

    // Key colours in model order (808, 909, 606, CR-78, 707, Sample)
    const juce::Colour* const kKeyColours[] =
    {
        &Theme::keyRed, &Theme::keyOrange, &Theme::keyYellow, &Theme::keyCream, &Theme::keyRed, &Theme::keyOrange
    };
}

FavKicksEditor::FavKicksEditor (FavKicksProcessor& p)
    : AudioProcessorEditor (&p), kickProcessor (p), arcVisualizer (p.getVisualizerFeed())
{
    addAndMakeVisible (arcVisualizer);

    auto& state = kickProcessor.getValueTreeState();

    setUpModelKeys();

    addAndMakeVisible (keyTrackingButton);
    keyTrackingAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, ParamIds::keyTracking, keyTrackingButton);

    hitButton.setColour (juce::TextButton::buttonColourId, Theme::accent);
    hitButton.setColour (juce::TextButton::textColourOffId, Theme::accentText);
    hitButton.onClick = [this] { kickProcessor.requestAuditionHit(); };
    addAndMakeVisible (hitButton);

    resetButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    resetButton.setColour (juce::TextButton::textColourOffId, Theme::headerText);
    resetButton.onClick = [this] { resetToModelDefaults(); };
    addAndMakeVisible (resetButton);

    playButton.setClickingTogglesState (true);
    playButton.setToggleState (kickProcessor.isPlayerRunning(), juce::dontSendNotification);
    playButton.onClick = [this]
    {
        kickProcessor.setPlayerRunning (playButton.getToggleState());
        updatePlayButton();
    };
    addAndMakeVisible (playButton);
    updatePlayButton();

    // Drag up/down or double-click to type the tempo.
    // Drag over the whole number or over the decimals (Shift: slower), double-click to type.
    bpmSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, kBpmDisplayWidth, 36);
    bpmSlider.setTooltip ("Tempo: drag over the whole number or the decimals (Shift: slower), double-click to type");
    addAndMakeVisible (bpmSlider);
    bpmAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, ParamIds::bpm, bpmSlider);

    // SYNC: lit while the tempo follows the host. Click to follow again, or to stop
    // following (the current host tempo is then kept as the manual tempo).
    bpmSyncButton.getProperties().set (kCompactButtonProperty, true);
    bpmSyncButton.setTooltip ("Follow the host tempo");
    bpmSyncButton.onClick = [this]
    {
        if (kickProcessor.isBpmFollowingHost())
        {
            if (auto* param = kickProcessor.getValueTreeState().getParameter (ParamIds::bpm))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (param->convertTo0to1 (kickProcessor.getHostBpm()));
                param->endChangeGesture();
            }
            kickProcessor.setBpmFollowsHost (false);
        }
        else
        {
            kickProcessor.setBpmFollowsHost (true);
        }
        updateTempoDisplay();
    };
    addChildComponent (bpmSyncButton);

    loadSampleButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    loadSampleButton.setColour (juce::TextButton::textColourOffId, Theme::wellText);
    loadSampleButton.onClick = [this]
    {
        if (getCurrentModel() == static_cast<int> (KickModelId::Sample))
            openLayerChooser (0);
        else
            openSampleChooser();
    };
    addChildComponent (loadSampleButton);

    blendSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    blendSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    addChildComponent (blendSlider);

    for (auto* label : { &blendLeftLabel, &blendRightLabel })
    {
        label->setFont (Theme::labelFont (16.0f));
        label->setColour (juce::Label::textColourId, Theme::wellText);
        addChildComponent (*label);
    }
    blendLeftLabel.setJustificationType (juce::Justification::centredRight);
    blendRightLabel.setJustificationType (juce::Justification::centredLeft);

    kick707InfoLabel.setFont (Theme::monoFont (14.0f));
    kick707InfoLabel.setColour (juce::Label::textColourId, Theme::wellText);
    kick707InfoLabel.setText ("Two original 707 kick samples - blend them:", juce::dontSendNotification);
    addChildComponent (kick707InfoLabel);

    clearSlotButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    clearSlotButton.setColour (juce::TextButton::textColourOffId, Theme::wellText);
    clearSlotButton.onClick = [this]
    {
        kickProcessor.clearModelSlot (getCurrentModel());
        updateWellForModel (getCurrentModel());
    };
    addChildComponent (clearSlotButton);

    sampleNameLabel.setFont (Theme::monoFont (14.0f));
    sampleNameLabel.setColour (juce::Label::textColourId, Theme::wellText);
    sampleNameLabel.setJustificationType (juce::Justification::centredLeft);
    addChildComponent (sampleNameLabel);

    // "+ save" key: saves the SAMPLE tab as a new tab
    saveTabKey = std::make_unique<ModelKeyButton> ("+ Save", Theme::panel);
    saveTabKey->setButtonText ("+ Save");
    saveTabKey->setShowsLed (false);
    saveTabKey->onClick = [this] { askNameAndSaveTab(); };
    keysHolder.addChildComponent (*saveTabKey);

    // Layer B of the SAMPLE tab and saved tabs
    loadLayerBButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    loadLayerBButton.setColour (juce::TextButton::textColourOffId, Theme::wellText);
    loadLayerBButton.onClick = [this] { openLayerChooser (1); };
    addChildComponent (loadLayerBButton);

    layerBNameLabel.setFont (Theme::monoFont (13.0f));
    layerBNameLabel.setColour (juce::Label::textColourId, Theme::wellText);
    addChildComponent (layerBNameLabel);

    rebuildUserTabKeys();

    for (size_t i = 0; i < knobs.size(); ++i)
        setUpKnob (knobs[i], kKnobInfos[i].paramId, kKnobInfos[i].title);

    // Components above were created after the model keys: apply the well layout for the current model now.
    updateWellForModel (juce::roundToInt (state.getRawParameterValue (ParamIds::model)->load()));

    // Set last so every child (and each slider's text box) picks up the look and feel.
    setLookAndFeel (&lookAndFeel);

    timerCallback();
    startTimerHz (4);

    setWantsKeyboardFocus (true);
    hitButton.setTooltip ("Hit (H)");
    setSize (kWidth, kHeight);
}

bool FavKicksEditor::keyPressed (const juce::KeyPress& key)
{
    const bool isH = juce::CharacterFunctions::toLowerCase (static_cast<juce::juce_wchar> (key.getKeyCode())) == 'h'
                  || juce::CharacterFunctions::toLowerCase (key.getTextCharacter()) == 'h';
    if (key.getModifiers().isAnyModifierKeyDown() || ! isH)
        return false;

    if (! hitKeyHeld)
    {
        hitKeyHeld = true;
        kickProcessor.requestAuditionHit();
    }
    return true;
}

bool FavKicksEditor::keyStateChanged (bool isKeyDown)
{
    if (! isKeyDown && hitKeyHeld && ! juce::KeyPress::isKeyCurrentlyDown ('h') && ! juce::KeyPress::isKeyCurrentlyDown ('H'))
        hitKeyHeld = false;

    return false;
}

void FavKicksEditor::parentHierarchyChanged()
{
    // Take keyboard focus when the window opens, so that "H" works right away.
    if (isShowing())
        grabKeyboardFocus();
}

FavKicksEditor::~FavKicksEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void FavKicksEditor::updateTempoDisplay()
{
    const float hostBpm = kickProcessor.getHostBpm();
    const bool hostHasTempo = hostBpm > 0.0f;
    const bool following = hostHasTempo && kickProcessor.isBpmFollowingHost();

    // The SYNC button only makes sense when the host provides a tempo.
    bpmSyncButton.setVisible (hostHasTempo);
    bpmSyncButton.setColour (juce::TextButton::buttonColourId, following ? Theme::displayText : juce::Colours::transparentBlack);
    bpmSyncButton.setColour (juce::TextButton::textColourOffId, following ? Theme::keyText : Theme::headerSubText);

    // While following, show the host tempo without writing it into the parameter
    // (a parameter change would count as a manual edit).
    if (following && std::abs (bpmSlider.getValue() - static_cast<double> (hostBpm)) > 0.01)
        bpmSlider.setValue (static_cast<double> (hostBpm), juce::dontSendNotification);
    else if (! following)
    {
        const double manual = static_cast<double> (kickProcessor.getValueTreeState().getRawParameterValue (ParamIds::bpm)->load());
        if (std::abs (bpmSlider.getValue() - manual) > 0.01 && ! bpmSlider.isMouseButtonDown())
            bpmSlider.setValue (manual, juce::dontSendNotification);
    }

    repaint (bpmSyncButton.getBounds().expanded (4));
}

void FavKicksEditor::updatePlayButton()
{
    const bool running = playButton.getToggleState();
    playButton.setButtonText (running ? "Stop" : "Play");
    playButton.setColour (juce::TextButton::buttonColourId, running ? Theme::keyYellow : juce::Colours::transparentBlack);
    playButton.setColour (juce::TextButton::buttonOnColourId, running ? Theme::keyYellow : juce::Colours::transparentBlack);
    playButton.setColour (juce::TextButton::textColourOffId, running ? Theme::keyText : Theme::headerText);
    playButton.setColour (juce::TextButton::textColourOnId, running ? Theme::keyText : Theme::headerText);
}

void FavKicksEditor::setUpModelKeys()
{
    auto* modelParam = kickProcessor.getValueTreeState().getParameter (ParamIds::model);
    jassert (modelParam != nullptr);

    for (int i = 0; i < kNumModels; ++i)
    {
        auto& key = modelKeys[static_cast<size_t> (i)];
        key = std::make_unique<ModelKeyButton> (getKickModelSpec (i).name, *kKeyColours[i]);
        key->setButtonText (getKickModelSpec (i).name);
        key->onClick = [this, i]
        {
            if (i == static_cast<int> (KickModelId::Sample))
            {
                // The SAMPLE key always opens the scratch tab, even from a saved tab.
                kickProcessor.selectSampleTab (SampleTabs::kScratch);
                showSelectedModel (getCurrentModel());
            }
            else if (modelAttachment != nullptr)
            {
                modelAttachment->setValueAsCompleteGesture (static_cast<float> (i));
            }
        };
        keysHolder.addAndMakeVisible (*key);
    }

    keysViewport.setViewedComponent (&keysHolder, false);
    keysViewport.setScrollBarsShown (false, true);
    keysViewport.setScrollBarThickness (kKeysScrollBarHeight);
    keysViewport.getHorizontalScrollBar().setColour (juce::ScrollBar::thumbColourId, Theme::section.withAlpha (0.6f));
    addAndMakeVisible (keysViewport);

    // Keeps the LEDs in sync with the parameter, including host automation.
    modelAttachment = std::make_unique<juce::ParameterAttachment> (*modelParam,
        [this] (float newValue) { showSelectedModel (juce::roundToInt (newValue)); });
    modelAttachment->sendInitialUpdate();
}

void FavKicksEditor::showSelectedModel (int modelIndex)
{
    const bool scratchTab = kickProcessor.getActiveSampleTab() == SampleTabs::kScratch;
    for (int i = 0; i < kNumModels; ++i)
    {
        const bool lit = (i == modelIndex) && (i != static_cast<int> (KickModelId::Sample) || scratchTab);
        modelKeys[static_cast<size_t> (i)]->setToggleState (lit, juce::dontSendNotification);
    }

    refreshKeyStates();
    updateWellForModel (modelIndex);
}

int FavKicksEditor::getCurrentModel() const
{
    return juce::roundToInt (kickProcessor.getValueTreeState().getRawParameterValue (ParamIds::model)->load());
}

void FavKicksEditor::attachBlendSlider (const char* paramId)
{
    if (paramId == attachedBlendParam)
        return;

    blendAttachment.reset();
    attachedBlendParam = paramId;
    if (paramId == nullptr)
        return;

    auto& state = kickProcessor.getValueTreeState();
    blendAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, blendSlider);
    if (auto* param = state.getParameter (paramId))
        blendSlider.setDoubleClickReturnValue (true, static_cast<double> (param->convertFrom0to1 (param->getDefaultValue())));
}

void FavKicksEditor::updateWellForModel (int modelIndex)
{
    // The dark well shows what matters for the selected model.
    const bool isSample = (modelIndex == static_cast<int> (KickModelId::Sample));
    const bool is707 = (modelIndex == static_cast<int> (KickModelId::TR707));
    const bool hasSlot = FavKicksProcessor::modelHasSlot (modelIndex);
    const bool slotLoaded = hasSlot && kickProcessor.isModelSlotLoaded (modelIndex);
    const bool hasLayerA = isSample && kickProcessor.hasSampleLayer (0);
    const bool hasLayerB = isSample && kickProcessor.hasSampleLayer (1);
    const bool showBlend = is707 || slotLoaded || hasLayerB;

    loadErrorText.clear();
    loadSampleButton.setButtonText (isSample ? "Load A" : "Load kick");
    loadSampleButton.setVisible (isSample || hasSlot);
    sampleNameLabel.setVisible (isSample || hasSlot);
    sampleNameLabel.setFont (Theme::monoFont (isSample ? 13.0f : 14.0f));
    clearSlotButton.setVisible (slotLoaded);

    // Layer B becomes available once layer A is loaded
    loadLayerBButton.setVisible (hasLayerA);
    layerBNameLabel.setVisible (hasLayerA);

    kick707InfoLabel.setVisible (is707);
    blendSlider.setVisible (showBlend);
    blendLeftLabel.setVisible (showBlend);
    blendRightLabel.setVisible (showBlend);
    blendLeftLabel.setText (is707 ? "KICK 1" : (isSample ? "A" : "SYNTH"), juce::dontSendNotification);
    blendRightLabel.setText (is707 ? "KICK 2" : (isSample ? "B" : "SAMPLE"), juce::dontSendNotification);

    const char* blendParam = nullptr;
    if (is707)
        blendParam = ParamIds::kick707Mix;
    else if (isSample && hasLayerB)
        blendParam = ParamIds::sampleBlend;
    else if (slotLoaded)
        blendParam = ParamIds::blendParamForModel (modelIndex);
    attachBlendSlider (blendParam);

    layoutWell (modelIndex);
    refreshKeyStates();
    timerCallback();
}

void FavKicksEditor::layoutWell (int modelIndex)
{
    const bool isSample = (modelIndex == static_cast<int> (KickModelId::Sample));
    const int wellInnerY = kWellY + 6;
    const int innerHeight = kWellHeight - 12;
    const int wellRight = kWidth - kMargin - 12;

    // Blend fader, right aligned: [left label] [fader] [right label]
    const int faderLabelWidth = isSample ? 20 : 60;
    const int faderWidth = 150;
    const int faderGap = 10;
    blendRightLabel.setBounds (wellRight - faderLabelWidth, wellInnerY, faderLabelWidth, innerHeight);
    blendSlider.setBounds (blendRightLabel.getX() - faderGap - faderWidth, kWellY + 4, faderWidth, kWellHeight - 8);
    blendLeftLabel.setBounds (blendSlider.getX() - faderGap - faderLabelWidth, wellInnerY, faderLabelWidth, innerHeight);

    const int leftEnd = blendSlider.isVisible() ? blendLeftLabel.getX() - 12 : wellRight;
    loadSampleButton.setBounds (kMargin + 8, wellInnerY, isSample ? 76 : 110, innerHeight);
    const int nameX = loadSampleButton.getRight() + 10;

    if (isSample)
    {
        // [LOAD A] [name A] [LOAD B] [name B]
        const int half = (leftEnd - (kMargin + 8)) / 2;
        const int bX = kMargin + 8 + half;
        sampleNameLabel.setBounds (nameX, wellInnerY, bX - 8 - nameX, innerHeight);
        loadLayerBButton.setBounds (bX, wellInnerY, 76, innerHeight);
        layerBNameLabel.setBounds (loadLayerBButton.getRight() + 10, wellInnerY,
                                   leftEnd - (loadLayerBButton.getRight() + 10), innerHeight);
    }
    else
    {
        // [LOAD KICK] [name] [CLEAR]
        const int clearWidth = clearSlotButton.isVisible() ? 64 : 0;
        if (clearSlotButton.isVisible())
            clearSlotButton.setBounds (leftEnd - clearWidth, wellInnerY, clearWidth, innerHeight);

        sampleNameLabel.setBounds (nameX, wellInnerY, leftEnd - (clearWidth > 0 ? clearWidth + 8 : 0) - nameX, innerHeight);
    }

    kick707InfoLabel.setBounds (kMargin + 12, wellInnerY, blendLeftLabel.getX() - 12 - (kMargin + 12), innerHeight);
}

bool FavKicksEditor::isSampleTabActive (int tabIndex) const
{
    return getCurrentModel() == static_cast<int> (KickModelId::Sample)
        && kickProcessor.getActiveSampleTab() == tabIndex;
}

void FavKicksEditor::rebuildUserTabKeys()
{
    // Colours continue the pattern of the model keys.
    const juce::Colour* const palette[] = { &Theme::keyYellow, &Theme::keyCream, &Theme::keyRed, &Theme::keyOrange };

    userTabKeys.clear();
    userTabNames.clear();

    for (int i = 0; i < kickProcessor.getNumSavedTabs(); ++i)
    {
        const auto name = kickProcessor.getSavedTabName (i);
        userTabNames.add (name);

        auto key = std::make_unique<ModelKeyButton> (name, *palette[static_cast<size_t> (i) % 4]);
        key->setButtonText (name);
        key->onClick = [this, i]
        {
            kickProcessor.selectSampleTab (i);
            showSelectedModel (getCurrentModel());
        };
        key->onPopupMenu = [this, i] { showTabMenu (i); };
        keysHolder.addAndMakeVisible (*key);
        userTabKeys.push_back (std::move (key));
    }

    refreshKeyStates();
}

void FavKicksEditor::refreshKeyStates()
{
    for (size_t i = 0; i < userTabKeys.size(); ++i)
        userTabKeys[i]->setToggleState (isSampleTabActive (static_cast<int> (i)), juce::dontSendNotification);

    if (saveTabKey != nullptr)
        saveTabKey->setVisible (isSampleTabActive (SampleTabs::kScratch) && kickProcessor.hasSampleLayer (0));

    layoutKeys();
}

void FavKicksEditor::layoutKeys()
{
    // Model keys, then saved tabs, then "+ save"; the holder scrolls inside the viewport.
    int x = 0;
    for (auto& key : modelKeys)
    {
        if (key == nullptr)
            continue;
        key->setBounds (x, 0, kKeyWidth, kKeyHeight);
        x += kKeyWidth + kKeyGap;
    }

    for (auto& key : userTabKeys)
    {
        const int width = key->getIdealWidth (kKeyWidth, kMaxUserKeyWidth);
        key->setBounds (x, 0, width, kKeyHeight);
        x += width + kKeyGap;
    }

    if (saveTabKey != nullptr && saveTabKey->isVisible())
    {
        saveTabKey->setBounds (x, 0, kKeyWidth, kKeyHeight);
        x += kKeyWidth + kKeyGap;
    }

    const int viewWidth = kWidth - 2 * kMargin;
    keysViewport.setBounds (kMargin, kKeysY, viewWidth, kKeyHeight + kKeysScrollBarHeight);
    keysHolder.setSize (juce::jmax (x - kKeyGap, viewWidth), kKeyHeight);
}

void FavKicksEditor::showTabMenu (int tabIndex)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&lookAndFeel);
    menu.addSectionHeader (kickProcessor.getSavedTabName (tabIndex));
    menu.addItem ("Rename...", [this, tabIndex] { askNameAndRenameTab (tabIndex); });
    menu.addItem ("Delete tab...", [this, tabIndex] { askAndDeleteTab (tabIndex); });

    auto* key = userTabKeys[static_cast<size_t> (tabIndex)].get();
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (key));
}

void FavKicksEditor::askNameAndSaveTab()
{
    tabDialog = std::make_unique<juce::AlertWindow> ("Save as tab",
                                                     "Name of the new tab. It is kept in every FavKicks until you delete it.",
                                                     juce::MessageBoxIconType::NoIcon, this);
    tabDialog->addTextEditor ("name", "Kick " + juce::String (kickProcessor.getNumSavedTabs() + 1), "Name");
    tabDialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    tabDialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    lookAndFeel.styleDialog (*tabDialog, "Save");

    tabDialog->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int result)
    {
        const auto name = tabDialog != nullptr ? tabDialog->getTextEditorContents ("name") : juce::String();
        tabDialog.reset();

        if (result != 1)
            return;

        if (kickProcessor.saveSampleTabAs (name) >= 0)
        {
            rebuildUserTabKeys();
            showSelectedModel (getCurrentModel());

            // Bring the new key into view.
            keysViewport.setViewPosition (keysHolder.getWidth(), 0);
        }
        else
        {
            loadErrorText = "Could not save the tab";
            timerCallback();
        }
    }), false);
}

void FavKicksEditor::askNameAndRenameTab (int tabIndex)
{
    tabDialog = std::make_unique<juce::AlertWindow> ("Rename tab", juce::String(), juce::MessageBoxIconType::NoIcon, this);
    tabDialog->addTextEditor ("name", kickProcessor.getSavedTabName (tabIndex), "Name");
    tabDialog->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    tabDialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    lookAndFeel.styleDialog (*tabDialog, "Rename");

    tabDialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, tabIndex] (int result)
    {
        const auto name = tabDialog != nullptr ? tabDialog->getTextEditorContents ("name") : juce::String();
        tabDialog.reset();

        if (result == 1)
        {
            kickProcessor.renameSavedTab (tabIndex, name);
            rebuildUserTabKeys();
        }
    }), false);
}

void FavKicksEditor::askAndDeleteTab (int tabIndex)
{
    tabDialog = std::make_unique<juce::AlertWindow> ("Delete tab",
        "Delete \"" + kickProcessor.getSavedTabName (tabIndex) + "\" and its samples? This cannot be undone.",
        juce::MessageBoxIconType::NoIcon, this);
    tabDialog->addButton ("Delete", 1, juce::KeyPress (juce::KeyPress::returnKey));
    tabDialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    lookAndFeel.styleDialog (*tabDialog, "Delete");

    tabDialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, tabIndex] (int result)
    {
        tabDialog.reset();
        if (result != 1)
            return;

        kickProcessor.deleteSavedTab (tabIndex);
        rebuildUserTabKeys();
        showSelectedModel (getCurrentModel());
    }), false);
}

void FavKicksEditor::setUpKnob (Knob& knob, const char* paramId, const juce::String& title)
{
    knob.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, kKnobSlotWidth, kKnobTextBoxHeight);
    addAndMakeVisible (knob.slider);

    knob.label.setText (title.toUpperCase(), juce::dontSendNotification);
    knob.label.setFont (Theme::labelFont (16.0f));
    knob.label.setJustificationType (juce::Justification::centred);
    knob.label.setColour (juce::Label::textColourId, Theme::label);
    addAndMakeVisible (knob.label);

    auto& state = kickProcessor.getValueTreeState();
    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, knob.slider);

    // Double-click returns the knob to the model's original value.
    if (auto* param = state.getParameter (paramId))
        knob.slider.setDoubleClickReturnValue (true, static_cast<double> (param->convertFrom0to1 (param->getDefaultValue())));
}

void FavKicksEditor::resetToModelDefaults()
{
    // All knobs are relative to the model, so their defaults give the original sound.
    auto& state = kickProcessor.getValueTreeState();

    for (const auto& info : kKnobInfos)
    {
        if (auto* param = state.getParameter (info.paramId))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->getDefaultValue());
            param->endChangeGesture();
        }
    }
}

void FavKicksEditor::openSampleChooser()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Load a kick sample", juce::File(),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a");

    const auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync (chooserFlags, [this] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (file.existsAsFile())
            loadFileForCurrentModel (file);
    });
}

void FavKicksEditor::loadFileForCurrentModel (const juce::File& file)
{
    const int model = getCurrentModel();

    // Synth models: the file goes into the model's own slot.
    if (FavKicksProcessor::modelHasSlot (model))
    {
        if (! kickProcessor.loadModelSlot (model, file))
        {
            loadErrorText = "Could not read " + file.getFileName();
            timerCallback();
            return;
        }

        updateWellForModel (model);

        // Make the new sample audible right away if the fader was on the synth side.
        if (auto* param = kickProcessor.getValueTreeState().getParameter (ParamIds::blendParamForModel (model)))
        {
            if (param->getValue() <= 0.0f)
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (param->convertTo0to1 (0.5f));
                param->endChangeGesture();
            }
        }
        return;
    }

    // SAMPLE and saved tabs: fill layer A first, then layer B.
    if (model == static_cast<int> (KickModelId::Sample))
    {
        loadSampleLayerFromFile (kickProcessor.hasSampleLayer (0) ? 1 : 0, file);
        return;
    }

    // 707: switch to the SAMPLE tab and load the file as its layer A.
    kickProcessor.selectSampleTab (SampleTabs::kScratch);
    loadSampleLayerFromFile (0, file);
}

void FavKicksEditor::loadSampleLayerFromFile (int layer, const juce::File& file)
{
    if (! kickProcessor.loadSampleLayer (layer, file))
    {
        loadErrorText = "Could not read " + file.getFileName();
        timerCallback();
        return;
    }

    // Make a newly added layer B audible right away.
    if (layer == 1)
    {
        if (auto* param = kickProcessor.getValueTreeState().getParameter (ParamIds::sampleBlend))
        {
            if (param->getValue() <= 0.0f)
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (param->convertTo0to1 (0.5f));
                param->endChangeGesture();
            }
        }
    }

    showSelectedModel (getCurrentModel());
}

void FavKicksEditor::openLayerChooser (int layer)
{
    fileChooser = std::make_unique<juce::FileChooser> (layer == 0 ? "Load layer A" : "Load layer B", juce::File(),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a");

    const auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync (chooserFlags, [this, layer] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (file.existsAsFile())
            loadSampleLayerFromFile (layer, file);
    });
}

void FavKicksEditor::selectSampleModel()
{
    if (modelAttachment != nullptr)
        modelAttachment->setValueAsCompleteGesture (static_cast<float> (KickModelId::Sample));
}

void FavKicksEditor::timerCallback()
{
    updateTempoDisplay();

    // Keeps file names in sync, including when a session restores samples.
    const int model = getCurrentModel();
    juce::String text;
    juce::String textB;

    if (FavKicksProcessor::modelHasSlot (model))
    {
        const auto name = kickProcessor.getModelSlotName (model);
        text = name.isEmpty() ? juce::String ("drop a kick here to layer it") : name;
    }
    else
    {
        const auto nameA = kickProcessor.getSampleLayerName (0);
        const auto nameB = kickProcessor.getSampleLayerName (1);
        text = nameA.isEmpty() ? juce::String ("drop an audio file here") : nameA;
        textB = nameB.isEmpty() ? juce::String ("optional") : nameB;
    }

    if (loadErrorText.isNotEmpty())
        text = loadErrorText;

    if (sampleNameLabel.getText() != text)
        sampleNameLabel.setText (text, juce::dontSendNotification);
    if (layerBNameLabel.getText() != textB)
        layerBNameLabel.setText (textB, juce::dontSendNotification);

    // Another action may have added, renamed or removed tabs.
    juce::StringArray names;
    for (int i = 0; i < kickProcessor.getNumSavedTabs(); ++i)
        names.add (kickProcessor.getSavedTabName (i));
    if (names != userTabNames)
        rebuildUserTabKeys();
}

bool FavKicksEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& path : files)
        if (juce::File (path).hasFileExtension (kAudioFileExtensions))
            return true;

    return false;
}

void FavKicksEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    fileDragHover = true;
    repaint();
}

void FavKicksEditor::fileDragExit (const juce::StringArray&)
{
    fileDragHover = false;
    repaint();
}

void FavKicksEditor::filesDropped (const juce::StringArray& files, int, int)
{
    fileDragHover = false;
    repaint();

    for (const auto& path : files)
    {
        const juce::File file (path);
        if (file.hasFileExtension (kAudioFileExtensions))
        {
            loadFileForCurrentModel (file);
            return;
        }
    }
}

void FavKicksEditor::paint (juce::Graphics& g)
{
    g.fillAll (Theme::panel);

    // Header band with the name
    g.setColour (Theme::header);
    g.fillRect (0, 0, kWidth, kHeaderHeight);

    g.setColour (Theme::headerText);
    g.setFont (Theme::boldFont (34.0f));
    const auto titleText = juce::String ("FAVKICKS");
    g.drawText (titleText, kMargin, 0, 160, kHeaderHeight, juce::Justification::centredLeft);

    const int titleWidth = juce::roundToInt (juce::TextLayout::getStringWidth (Theme::boldFont (34.0f), titleText));
    g.setColour (Theme::headerSubText);
    g.setFont (Theme::labelFont (16.0f));
    g.drawText ("RHYTHM KICK GENERATOR", kMargin + titleWidth + 14, 4, 220, kHeaderHeight, juce::Justification::centredLeft);

    // Caption for the tempo display
    g.setColour (Theme::headerSubText);
    g.setFont (Theme::labelFont (14.0f));
    if (! bpmSyncButton.isVisible())
        g.drawText ("BPM", bpmSlider.getX() - 40, 14, 34, 36, juce::Justification::centredRight);

    // Red stripe
    g.setColour (Theme::accent);
    g.fillRect (0, kHeaderHeight, kWidth, kStripeHeight);

    // Sample well
    g.setColour (Theme::well);
    g.fillRoundedRectangle (juce::Rectangle<int> (kMargin, kWellY, kWidth - 2 * kMargin, kWellHeight).toFloat(), 4.0f);

    // Section labels and separator
    g.setColour (Theme::section);
    g.setFont (Theme::boldFont (16.0f));
    g.drawText ("MACHINE", kMargin, kRow1Y, kSectionLabelWidth, kRowHeight, juce::Justification::centredLeft);
    g.drawText ("EXTRAS", kMargin, kRow2Y, kSectionLabelWidth, kRowHeight, juce::Justification::centredLeft);

    g.setColour (Theme::rule);
    g.fillRect (kMargin, kRuleY, kWidth - 2 * kMargin, 1);

    // Highlight the whole window while an audio file is dragged over it.
    if (fileDragHover)
    {
        g.setColour (Theme::accent);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f, 3.0f);
    }
}

void FavKicksEditor::resized()
{
    // Header buttons, right aligned
    hitButton.setBounds (kWidth - kMargin - 72, 10, 72, 44);
    resetButton.setBounds (hitButton.getX() - 12 - 76, 14, 76, 36);
    playButton.setBounds (resetButton.getX() - 12 - 72, 14, 72, 36);
    bpmSlider.setBounds (playButton.getX() - 8 - kBpmDisplayWidth, 14, kBpmDisplayWidth, 36);
    bpmSyncButton.setBounds (bpmSlider.getX() - 8 - 46, 20, 46, 24);

    // Visualizer fills the space between the subtitle and the "BPM" caption
    const int titleWidth = juce::roundToInt (juce::TextLayout::getStringWidth (Theme::boldFont (34.0f), "FAVKICKS"));
    const int subtitleWidth = juce::roundToInt (juce::TextLayout::getStringWidth (Theme::labelFont (16.0f), "RHYTHM KICK GENERATOR"));
    const int visualizerX = kMargin + titleWidth + 14 + subtitleWidth + 14;
    const int visualizerRight = bpmSlider.getX() - 54 - 10;   // Room for the "BPM" caption or the SYNC button
    arcVisualizer.setBounds (visualizerX, 14, juce::jmax (40, visualizerRight - visualizerX), 36);

    // Key row (scrollable) and key tracking, which sits at the end of the MACHINE row
    layoutKeys();
    keyTrackingButton.setBounds (kMargin + kSectionLabelWidth + 5 * (kKnobSlotWidth + kKnobSlotGap), kRow1Y,
                                 kWidth - kMargin - (kMargin + kSectionLabelWidth + 5 * (kKnobSlotWidth + kKnobSlotGap)),
                                 kRowHeight);

    layoutWell (getCurrentModel());

    // Knob rows
    auto layoutRow = [this] (int rowY, size_t first, size_t count)
    {
        int x = kMargin + kSectionLabelWidth;
        for (size_t i = first; i < first + count; ++i)
        {
            auto slot = juce::Rectangle<int> (x, rowY, kKnobSlotWidth, kRowHeight);
            knobs[i].label.setBounds (slot.removeFromTop (kKnobLabelHeight));
            knobs[i].slider.setBounds (slot);
            x += kKnobSlotWidth + kKnobSlotGap;
        }
    };

    layoutRow (kRow1Y, 0, 5);
    layoutRow (kRow2Y, 5, 5);
}
