#include "PluginEditor.h"
#include "Dsp/MultiFilter.h"

#include <array>
#include <cmath>
#include <vector>

#include "Parameters.h"
#include "UI/Theme.h"

namespace
{
    // Fixed layout of the "Silver" panel (see the FavKicks design canvas, proposal A).
    constexpr int kWidth = 760;
    constexpr int kMargin = 24;
    constexpr int kHeaderHeight = 64;
    constexpr int kStripeHeight = 6;

    constexpr int kKeysY = 81;   // LED glow starts here, the LED itself at 84
    constexpr int kKeyWidth = 76;
    constexpr int kKeyGap = 10;
    constexpr int kKeyHeight = ModelKeyButton::kLedGlow + ModelKeyButton::kLedSize + ModelKeyButton::kLedGap + 44;

    constexpr int kKeysScrollBarHeight = 10;
    constexpr int kKeysScrollBarGap = 6;   // Between the keys and their scroll bar
    constexpr int kBpmDisplayWidth = 72;   // Fits "128.00"
    constexpr int kMaxUserKeyWidth = 160;

    constexpr int kWellY = 166;
    constexpr int kWellHeight = 40;

    // Knob groups: three rows of panels under the sample well
    constexpr int kGroupsY = 214;
    constexpr int kGroupRowHeight = 124;
    constexpr int kGroupRowGap = 8;
    constexpr int kGroupGap = 10;
    constexpr int kGroupPadding = 6;
    constexpr int kGroupTitleHeight = 24;
    constexpr int kKnobLabelHeight = 16;
    constexpr int kKnobTextBoxHeight = 18;
    constexpr int kKnobTextBoxWidth = 84;
    // Sequencer module: a dark band across the bottom, separate from the kick above
    constexpr int kSequencerY = 614;
    constexpr int kSeqRowY = kSequencerY + 12;          // Transport row
    constexpr int kSeqRowHeight = 36;
    constexpr int kSeqTitleWidth = 96;
    constexpr int kPatternKeysY = kSequencerY + 56;
    constexpr int kPatternKeyHeight = ModelKeyButton::kLedGlow + ModelKeyButton::kLedSize + ModelKeyButton::kLedGap + 26;
    constexpr int kPatternScrollBarGap = 3;
    constexpr int kPatternScrollBarHeight = 8;
    constexpr int kStepsY = kPatternKeysY + kPatternKeyHeight + kPatternScrollBarGap + kPatternScrollBarHeight + 8;
    constexpr int kStepRowHeight = 48;
    constexpr int kStepRowGap = 6;
    constexpr int kStepsPerRow = 16;
    constexpr int kStepGap = 4;
    constexpr int kStepGroupGap = 8;
    constexpr int kHeight = kStepsY + kStepRowHeight + 14;   // With one row of steps

    constexpr int kKeyTrackSlot = -1;   // Marks the KEY TRACK toggle inside a group

    const char* const kAudioFileExtensions = "wav;aif;aiff;flac;mp3;ogg;m4a";

    struct KnobInfo
    {
        const char* paramId;
        const char* title;
        bool fader = false;   // Vertical fader instead of a knob
    };

    // Knob order matters: the groups below refer to these indices.
    const KnobInfo kKnobInfos[] =
    {
        { ParamIds::tune,          "Tune" },       // 0  MACHINE
        { ParamIds::decay,         "Decay" },      // 1
        { ParamIds::click,         "Attack" },     // 2
        { ParamIds::tone,          "Tone" },       // 3
        { ParamIds::level,         "Level" },      // 4
        { ParamIds::drive,         "Drive" },      // 5  EXTRAS
        { ParamIds::compress,      "Compress" },   // 6
        { ParamIds::ampAttack,     "Attack",  true },     // 7  AMP ENVELOPE
        { ParamIds::ampDecay,      "Decay",   true },      // 8
        { ParamIds::ampSustain,    "Sustain", true },    // 9
        { ParamIds::ampRelease,    "Release", true },    // 10
        { ParamIds::filterType,    "Type" },       // 11 FILTER
        { ParamIds::filterFreq,    "Freq" },       // 12
        { ParamIds::filterReso,    "Reso" },       // 13
        { ParamIds::filterEnv,     "Env" },        // 14
        { ParamIds::filterAttack,  "Attack" },     // 15 FILTER ENVELOPE
        { ParamIds::filterDecay,   "Decay" },      // 16
        { ParamIds::filterSustain, "Sustain" },    // 17
        { ParamIds::filterRelease, "Release" },    // 18
        { ParamIds::loopLength,    "Loop" },       // 19 LOOP
        { ParamIds::loopRelease,   "Release", true }     // 20
    };

    constexpr int kAmpEnvelopeFirstKnob = 7;
    constexpr int kFilterFirstKnob = 11;
    constexpr int kFilterEnvelopeFirstKnob = 15;
    constexpr int kLoopKnob = 19;

    // Small drawing in a group's title bar
    enum class GroupPreview
    {
        none,
        envelope,         // ADSR shape
        envelopeScreen,   // ADSR shape on a screen filling the left half, faders on the right
        filterResponse    // Frequency response of the filter
    };

    struct KnobGroup
    {
        const char* title;
        int row;
        int numSlots;
        std::array<int, 7> slots;           // Knob indices or kKeyTrackSlot
        GroupPreview preview;
        int previewFirstKnob;               // First knob the preview reads
    };

    const KnobGroup kKnobGroups[] =
    {
        { "MACHINE",         0, 6, { 0, 1, 2, 3, 4, kKeyTrackSlot },  GroupPreview::none,           -1 },
        { "LOOP",            0, 2, { 19, 20 },                        GroupPreview::none,           -1 },
        { "EXTRAS",          1, 2, { 5, 6 },                          GroupPreview::none,           -1 },
        { "AMP ENVELOPE",    1, 4, { 7, 8, 9, 10 },                   GroupPreview::envelopeScreen, kAmpEnvelopeFirstKnob },
        { "FILTER",          2, 4, { 11, 12, 13, 14 },                GroupPreview::filterResponse, kFilterFirstKnob },
        { "FILTER ENVELOPE", 2, 4, { 15, 16, 17, 18 },                GroupPreview::envelope,       kFilterEnvelopeFirstKnob }
    };

    // Panel bounds of every group, computed from the layout above
    std::vector<juce::Rectangle<int>> computeGroupBounds()
    {
        std::vector<juce::Rectangle<int>> bounds;
        const int fullWidth = kWidth - 2 * kMargin;

        for (int row = 0; row < 3; ++row)
        {
            int numGroups = 0;
            int numSlots = 0;
            for (const auto& group : kKnobGroups)
                if (group.row == row)
                {
                    ++numGroups;
                    numSlots += group.numSlots;
                }

            // Width shared by slot count so knobs line up within a row
            const float slotWidth = static_cast<float> (fullWidth - kGroupGap * (numGroups - 1) - 2 * kGroupPadding * numGroups)
                                  / static_cast<float> (numSlots);
            float x = static_cast<float> (kMargin);
            const int y = kGroupsY + row * (kGroupRowHeight + kGroupRowGap);

            for (const auto& group : kKnobGroups)
            {
                if (group.row != row)
                    continue;

                const float width = slotWidth * static_cast<float> (group.numSlots) + 2.0f * kGroupPadding;
                bounds.emplace_back (juce::roundToInt (x), y, juce::roundToInt (width), kGroupRowHeight);
                x += width + static_cast<float> (kGroupGap);
            }
        }

        return bounds;
    }

    // Key colours in model order (808, 909, 606, LinnDrum, 707, Sample)
    const juce::Colour* const kKeyColours[] =
    {
        &Theme::keyRed, &Theme::keyOrange, &Theme::keyYellow, &Theme::keyCream, &Theme::keyRed, &Theme::keyOrange
    };

    // Saved kicks and patterns continue the pattern of the model keys.
    const juce::Colour* const kUserKeyColours[] = { &Theme::keyYellow, &Theme::keyCream, &Theme::keyRed, &Theme::keyOrange };

    constexpr int kPatternKeyWidth = 76;
    constexpr int kVisualizerWidth = 260;
    // Volume block in the header: knob, then the caption over the display and the M square
    constexpr int kVolumeKnobSize = 40;
    constexpr int kVolumeDisplayWidth = 58;   // Fits "-36.0 dB"
    constexpr int kVolumeDisplayHeight = 20;  // The M square is exactly this size
    constexpr int kVolumeDisplayY = 31;
    constexpr int kVolumeCaptionHeight = 13;

    // Held keys (K / L volume, up / down tempo): a fine step per key repeat, faster while held
    constexpr double kKeyRampStartMs = 400.0;   // Held this long: the step starts growing
    constexpr double kKeyRampEndMs = 1500.0;    // Held this long: the fast step is reached
    constexpr float kVolumeKeyStepDb = 0.1f;
    constexpr float kVolumeKeyFastStepDb = 1.0f;

    // Up / down arrows: LePlayer's pitch keys. One step is 0.05 % of the tempo; held, a step
    // every 100 ms for a second, then two steps every timer tick (30 Hz), about 3 % a second.
    constexpr double kTempoKeyStep = 0.0005;
    constexpr int kTempoKeyRepeatTicks = 3;
    constexpr int kTempoKeyFastAfterTicks = 30;
    constexpr int kTempoKeyFastSteps = 2;

    // Step for a key held for heldMs: the slow step at first, then growing smoothly to the fast step.
    float heldKeyStep (double heldMs, float slowStep, float fastStep)
    {
        const float ramp = static_cast<float> (juce::jlimit (0.0, 1.0, (heldMs - kKeyRampStartMs) / (kKeyRampEndMs - kKeyRampStartMs)));
        return slowStep + ramp * ramp * (fastStep - slowStep);
    }
    constexpr int kSeqDarkRule = 3;   // Red stripe on top of the sequencer module
}

FavKicksEditor::FavKicksEditor (FavKicksProcessor& p)
    : AudioProcessorEditor (&p), kickProcessor (p), arcVisualizer (p.getVisualizerFeed())
{
    addAndMakeVisible (arcVisualizer);

    auto& state = kickProcessor.getValueTreeState();

    setUpModelKeys();

    setUpVolume();

    addAndMakeVisible (keyTrackingButton);
    keyTrackingAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, ParamIds::keyTracking, keyTrackingButton);

    // KEY TRACK and P-LOCK both decide what the MIDI note does: turning one on turns the other off.
    const auto turnOff = [this] (const char* paramId)
    {
        if (auto* param = kickProcessor.getValueTreeState().getParameter (paramId))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (0.0f);
            param->endChangeGesture();
        }
    };
    keyTrackingButton.onClick = [this, turnOff]
    {
        if (keyTrackingButton.getToggleState())
            turnOff (ParamIds::noteLocks);
    };

    // P-LOCK sits in the sequencer: note locks belong to the pattern.
    noteLockButton.getProperties().set (kCompactButtonProperty, true);
    noteLockButton.setClickingTogglesState (true);
    noteLockButton.setTooltip ("P-Lock: each MIDI note plays its own variation. Play a note, then turn knobs to lock them for that note.");
    addAndMakeVisible (noteLockButton);
    noteLockAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, ParamIds::noteLocks, noteLockButton);
    noteLockButton.onClick = [this, turnOff]
    {
        if (noteLockButton.getToggleState())
            turnOff (ParamIds::keyTracking);
        lockKey = -1;   // Start on the base sound until a note is played
        updateNoteLockEditing();
        updateNoteLockButton();
    };
    updateNoteLockButton();

    lockNoteButton.getProperties().set (kCompactButtonProperty, true);
    lockNoteButton.setTooltip ("Note being edited - click for options");
    lockNoteButton.onClick = [this] { showLockNoteMenu(); };
    addChildComponent (lockNoteButton);

    hitButton.setColour (juce::TextButton::buttonColourId, Theme::accent);
    hitButton.setColour (juce::TextButton::textColourOffId, Theme::accentText);
    // Press plays a note, release ends it (the envelopes see the gate).
    hitButton.onStateChange = [this]
    {
        const bool down = hitButton.isDown();
        if (down && ! hitButtonHeld)
            kickProcessor.requestAuditionHit();
        else if (! down && hitButtonHeld)
            kickProcessor.requestAuditionRelease();
        hitButtonHeld = down;
    };
    addAndMakeVisible (hitButton);

    // Reset sits in the MACHINE title strip: compact, dark on the panel
    resetButton.getProperties().set (kCompactButtonProperty, true);
    resetButton.setTooltip ("Reset the kick's settings to the model's original sound");
    resetButton.onClick = [this] { resetToModelDefaults(); };
    addAndMakeVisible (resetButton);

    // Play / pause (Space or P) and CUE (C), like a CD player
    playButton.setTooltip ("Play / pause (Space or P)");
    playButton.onClick = [this] { togglePlayPause(); };
    addAndMakeVisible (playButton);

    cueButton.setTooltip ("Cue (C): back to the start of the sequence. Paused, it plays while held; press Play meanwhile to keep playing");
    cueButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    cueButton.setColour (juce::TextButton::textColourOffId, Theme::headerText);
    cueButton.onStateChange = [this]
    {
        const bool down = cueButton.isDown();
        if (down && ! cueButtonHeld)
            kickProcessor.cueDown();
        else if (! down && cueButtonHeld)
            kickProcessor.cueUp();
        cueButtonHeld = down;
        updatePlayButton();
    };
    addAndMakeVisible (cueButton);

    // Pitch bend: held to slow down or speed up the sequencer (arrow keys too)
    bendKeys.onBendChange = [this] (int direction)
    {
        bendButtonDirection = direction;
        setPitchBendFromControls();
    };
    addAndMakeVisible (bendKeys);
    bpmSlider.getProperties().set (kJoinedRightProperty, true);

    recordButton.setToggleState (kickProcessor.isRecordArmed(), juce::dontSendNotification);
    recordButton.onClick = [this] { kickProcessor.setRecordArmed (recordButton.getToggleState()); };
    recordButton.setTooltip ("Record: while the sequencer plays, moved knobs and chosen kicks are recorded into the pattern. Right-click to clear");
    recordButton.onPopupMenu = [this]
    {
        juce::PopupMenu menu;
        menu.addItem ("Clear all automation", [this]
        {
            kickProcessor.clearAllAutomation();
            refreshAutomationDisplay();
        });
        menu.addItem ("Clear kick changes", kickProcessor.hasKickChanges(), false, [this]
        {
            kickProcessor.clearKickChanges();
            refreshKeyStates();
        });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (recordButton));
    };
    addAndMakeVisible (recordButton);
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
    blendSlider.onValueChange = [this] { onBlendValueChanged(); };
    blendSlider.onDragStart = [this] { setControlTouched (blendSlider, true); };
    blendSlider.onDragEnd = [this] { setControlTouched (blendSlider, false); };
    blendSlider.addMouseListener (this, false);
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

    builtInInfoLabel.setFont (Theme::monoFont (14.0f));
    builtInInfoLabel.setColour (juce::Label::textColourId, Theme::wellText);
    builtInInfoLabel.setText ("Two original 707 kick samples - blend them:", juce::dontSendNotification);
    addChildComponent (builtInInfoLabel);

    clearSlotButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    clearSlotButton.setColour (juce::TextButton::textColourOffId, Theme::wellText);
    clearSlotButton.onClick = [this]
    {
        kickProcessor.clearKickLayer (0);
        updateWellForModel (getCurrentModel());
    };
    addChildComponent (clearSlotButton);

    sampleNameLabel.setFont (Theme::monoFont (14.0f));
    sampleNameLabel.setColour (juce::Label::textColourId, Theme::wellText);
    sampleNameLabel.setJustificationType (juce::Justification::centredLeft);
    addChildComponent (sampleNameLabel);

    // "+ Add": opens a new "Sample" tab, always at the right of the row
    addKickKey = std::make_unique<ModelKeyButton> ("+ Add", Theme::panel);
    addKickKey->setButtonText ("+ Add");
    addKickKey->setShowsLed (false);
    addKickKey->setTooltip ("New kick from your samples: opens a Sample tab, saved with a name from its right-click menu");
    addKickKey->onClick = [this]
    {
        kickProcessor.openSampleDraft();
        onKickChanged();
        keysViewport.setViewPosition (keysHolder.getWidth(), 0);   // Bring the new tab into view
    };
    addAndMakeVisible (*addKickKey);

    // Pattern row of the sequencer
    scratchPatternKey = std::make_unique<ModelKeyButton> ("Pattern", Theme::keyCream);
    scratchPatternKey->setButtonText ("Pattern");
    scratchPatternKey->setTextHeight (17.0f);
    scratchPatternKey->setTooltip ("Unsaved pattern. While playing, a pattern starts at the end of the loop (double-click: right away)");
    scratchPatternKey->onClick = [this]
    {
        kickProcessor.selectPattern (FavKicksProcessor::kScratchPattern);
        refreshPatternKeys();
    };
    scratchPatternKey->onPopupMenu = [this] { showPatternMenu (FavKicksProcessor::kScratchPattern); };
    scratchPatternKey->onDoubleClick = [this]
    {
        kickProcessor.selectPatternNow (FavKicksProcessor::kScratchPattern);
        refreshPatternKeys();
    };
    patternHolder.addAndMakeVisible (*scratchPatternKey);

    savePatternKey = std::make_unique<ModelKeyButton> ("+ Save", Theme::headerSubText);
    savePatternKey->setButtonText ("+ Save");
    savePatternKey->setShowsLed (false);
    savePatternKey->setTextHeight (17.0f);
    savePatternKey->setTooltip ("Save the pattern (steps, locks and automation) as a new pattern");
    savePatternKey->onClick = [this] { askNameAndSavePattern(); };
    patternHolder.addAndMakeVisible (*savePatternKey);

    patternViewport.setViewedComponent (&patternHolder, false);
    patternViewport.setScrollBarsShown (false, true);
    patternViewport.setScrollBarThickness (kPatternScrollBarHeight);
    addAndMakeVisible (patternViewport);
    rebuildPatternKeys();

    // Layer B of the SAMPLE tab and saved tabs
    loadLayerBButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    loadLayerBButton.setColour (juce::TextButton::textColourOffId, Theme::wellText);
    loadLayerBButton.onClick = [this] { openLayerChooser (1); };
    addChildComponent (loadLayerBButton);

    layerBNameLabel.setFont (Theme::monoFont (13.0f));
    layerBNameLabel.setColour (juce::Label::textColourId, Theme::wellText);
    addChildComponent (layerBNameLabel);

    rebuildKickKeys();

    for (size_t i = 0; i < knobs.size(); ++i)
        setUpKnob (knobs[i], kKnobInfos[i].paramId, kKnobInfos[i].title);

    // Some controls are vertical faders instead of knobs.
    for (size_t i = 0; i < knobs.size(); ++i)
        if (kKnobInfos[i].fader)
            knobs[i].slider.setSliderStyle (juce::Slider::LinearVertical);

    lastSeenNoteOnCount = kickProcessor.getNoteOnCount();

    loopSyncButton.getProperties().set (kCompactButtonProperty, true);
    loopSyncButton.setTooltip ("Sync the loop to the tempo");
    loopSyncButton.onClick = [this] { setLoopSync (! loopKnobSynced); };
    addAndMakeVisible (loopSyncButton);
    updateLoopMode();

    setUpSequencer();

    // Components above were created after the model keys: apply the well layout for the current model now.
    updateWellForModel (juce::roundToInt (state.getRawParameterValue (ParamIds::model)->load()));

    // Set last so every child (and each slider's text box) picks up the look and feel.
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel.get());
    setLookAndFeel (&lookAndFeel.get());

    timerCallback();
    startTimerHz (30);   // Fast enough for the sequencer playhead and the P-LOCK note

    setWantsKeyboardFocus (true);
    hitButton.setTooltip ("Hit (H)");
    shownStepRows = getStepRows();
    setSize (kWidth, kHeight + (shownStepRows - 1) * (kStepRowHeight + kStepRowGap));
}

void FavKicksEditor::updateNoteLockButton()
{
    const bool on = noteLockButton.getToggleState();
    noteLockButton.setColour (juce::TextButton::buttonColourId, on ? Theme::displayText : juce::Colours::transparentBlack);
    noteLockButton.setColour (juce::TextButton::buttonOnColourId, on ? Theme::displayText : juce::Colours::transparentBlack);
    noteLockButton.setColour (juce::TextButton::textColourOffId, on ? Theme::keyText : Theme::headerText);
    noteLockButton.setColour (juce::TextButton::textColourOnId, on ? Theme::keyText : Theme::headerText);
}

bool FavKicksEditor::keyPressed (const juce::KeyPress& key)
{
    // Escape: stop editing a note's or a step's locks
    if (key == juce::KeyPress::escapeKey && lockKey >= 0)
    {
        lockKey = -1;
        updateNoteLockEditing();
        return true;
    }

    // Letters are left alone while a text field is being typed in, and with Cmd/Ctrl/Alt.
    if (dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr)
        return false;
    if (key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown() || key.getModifiers().isAltDown())
        return false;

    const auto code = key.getKeyCode();
    const auto letter = juce::CharacterFunctions::toLowerCase (key.getTextCharacter() != 0 ? key.getTextCharacter()
                                                                                        : static_cast<juce::juce_wchar> (code));

    // Space or P: play / pause
    if (code == juce::KeyPress::spaceKey || letter == 'p')
    {
        togglePlayPause();
        return true;
    }

    // C: cue (held: preview from the cue point)
    if (letter == 'c')
    {
        if (! cueKeyHeld)
        {
            cueKeyHeld = true;
            kickProcessor.cueDown();
            updatePlayButton();
        }
        return true;
    }

    // Left / right arrows: pitch bend while held
    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
    {
        bendKeyDirection = code == juce::KeyPress::rightKey ? 1 : -1;
        setPitchBendFromControls();
        return true;
    }

    // M: mute / unmute
    if (letter == 'm')
    {
        toggleMute();
        return true;
    }

    // K / L: volume down / up, 0.1 dB a press, faster while held
    if (letter == 'k' || letter == 'l')
    {
        const int direction = letter == 'l' ? 1 : -1;
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (direction != volumeKeyDirection)
        {
            volumeKeyDirection = direction;
            volumeKeyDownSinceMs = now;
        }

        const float step = heldKeyStep (now - volumeKeyDownSinceMs, kVolumeKeyStepDb, kVolumeKeyFastStepDb);
        nudgeVolume (static_cast<float> (direction) * step);
        return true;
    }

    // Up / down arrows: the pitch, like a turntable fader. Up slows down, down speeds up.
    // The keyboard's own repeat is ignored: the timer repeats while held (updateTempoKeys).
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
    {
        const int direction = code == juce::KeyPress::upKey ? -1 : 1;
        if (direction != tempoKeyDirection)
        {
            tempoKeyDirection = direction;
            tempoKeyTicks = 0;
            tempoKeyHeldTicks = 0;
            stepTempo (direction);   // The first step lands immediately
        }
        return true;
    }

    // H: hit
    if (letter == 'h')
    {
        if (! hitKeyHeld)
        {
            hitKeyHeld = true;
            kickProcessor.requestAuditionHit();
        }
        return true;
    }

    return false;
}

bool FavKicksEditor::keyStateChanged (bool isKeyDown)
{
    if (! isKeyDown && hitKeyHeld && ! juce::KeyPress::isKeyCurrentlyDown ('h') && ! juce::KeyPress::isKeyCurrentlyDown ('H'))
    {
        hitKeyHeld = false;
        kickProcessor.requestAuditionRelease();
    }

    if (! isKeyDown && cueKeyHeld && ! juce::KeyPress::isKeyCurrentlyDown ('c') && ! juce::KeyPress::isKeyCurrentlyDown ('C'))
    {
        cueKeyHeld = false;
        kickProcessor.cueUp();
        updatePlayButton();
    }

    if (! isKeyDown && volumeKeyDirection != 0
        && ! juce::KeyPress::isKeyCurrentlyDown ('k') && ! juce::KeyPress::isKeyCurrentlyDown ('K')
        && ! juce::KeyPress::isKeyCurrentlyDown ('l') && ! juce::KeyPress::isKeyCurrentlyDown ('L'))
        volumeKeyDirection = 0;

    if (! isKeyDown && bendKeyDirection != 0)
    {
        const int held = juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::rightKey) ? 1
                       : juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::leftKey) ? -1 : 0;
        if (held != bendKeyDirection)
        {
            bendKeyDirection = held;
            setPitchBendFromControls();
        }
    }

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

    // Last FavKicks editor closing: give JUCE its own default look back.
    if (lookAndFeel.getReferenceCount() == 1 && &juce::LookAndFeel::getDefaultLookAndFeel() == &lookAndFeel.get())
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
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

void FavKicksEditor::togglePlayPause()
{
    // Play while CUE is held: playback carries on when CUE is released.
    if (kickProcessor.isCuePreviewing())
        kickProcessor.keepPlayingAfterCue();
    else
        kickProcessor.setPlayerRunning (! kickProcessor.isPlayerRunning());
    updatePlayButton();
}

void FavKicksEditor::setPitchBendFromControls()
{
    // The button wins over the arrow keys if both are used
    const int direction = bendButtonDirection != 0 ? bendButtonDirection : bendKeyDirection;
    if (direction != 0)
        kickProcessor.startPitchBend (direction);
    else
        kickProcessor.stopPitchBend();
}

void FavKicksEditor::updatePlayButton()
{
    const bool running = kickProcessor.isPlayerRunning();
    if (playButton.getToggleState() != running)
        playButton.setToggleState (running, juce::dontSendNotification);
    playButton.setButtonText (running ? "Pause" : "Play");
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
        key->setTooltip (isSampleKey (i) ? juce::String ("New kick from your samples, not saved yet - right-click to save it with a name")
                                         : "Starting point of the " + juce::String (getKickModelSpec (i).name) + " - right-click to save it as a kick");
        if (isSampleKey (i))
            key->setVisible (false);   // Shown while the draft is open
        key->onClick = [this, i]
        {
            // P-LOCK editing: the key becomes the selected note's source.
            if (knobsEditLocks)
            {
                kickProcessor.setNoteSource (lockKey, i, FavKicksProcessor::kScratchKick);
                updateNoteLockEditing();
                return;
            }

            // Recording while playing: the pattern records a kick change instead.
            if (kickProcessor.isRecordArmed() && kickProcessor.recordKickChange (i, FavKicksProcessor::kScratchKick))
            {
                refreshKeyStates();
                return;
            }

            kickProcessor.selectScratchKick (i);
            onKickChanged();
        };
        key->onPopupMenu = [this, i]
        {
            if (isSampleKey (i))
                showSampleDraftMenu();
            else
                showModelKeyMenu (i);
        };
        keysHolder.addChildComponent (*key);
        key->setVisible (! isSampleKey (i));
    }

    keysViewport.setViewedComponent (&keysHolder, false);
    keysViewport.setScrollBarsShown (false, true);
    keysViewport.setScrollBarThickness (kKeysScrollBarHeight);
    addAndMakeVisible (keysViewport);

    // Keeps the LEDs in sync with the parameter, including host automation.
    modelAttachment = std::make_unique<juce::ParameterAttachment> (*modelParam,
        [this] (float newValue) { showSelectedModel (juce::roundToInt (newValue)); });
    modelAttachment->sendInitialUpdate();
}

void FavKicksEditor::showSelectedModel (int)
{
    // Lights the key of the shown kick (the note's source while editing P-LOCKs).
    const int shownModel = getShownModel();
    const int shownKick = getShownKick();
    lastShownModel = shownModel;
    lastShownKick = shownKick;

    for (int i = 0; i < kNumModels; ++i)
        modelKeys[static_cast<size_t> (i)]->setToggleState (shownKick == FavKicksProcessor::kScratchKick && i == shownModel,
                                                           juce::dontSendNotification);

    refreshKeyStates();
    updateWellForModel (shownModel);
}

void FavKicksEditor::onKickChanged()
{
    // A kick brings its own loop mode and blends: re-attach what depends on them.
    updateLoopMode();
    showSelectedModel (getCurrentModel());
}

int FavKicksEditor::getShownModel() const
{
    if (knobsEditLocks)
    {
        const int model = kickProcessor.getNoteSourceModel (lockKey);
        if (model >= 0)
            return model;
    }
    return getCurrentModel();
}

int FavKicksEditor::getShownKick() const
{
    if (knobsEditLocks && kickProcessor.getNoteSourceModel (lockKey) >= 0)
        return kickProcessor.getNoteSourceKick (lockKey);
    return kickProcessor.getActiveKick();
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
    const juce::ScopedValueSetter<bool> attaching (attachingControl, true);
    blendAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, blendSlider);
    if (auto* param = state.getParameter (paramId))
        blendSlider.setDoubleClickReturnValue (true, static_cast<double> (param->convertFrom0to1 (param->getDefaultValue())));

    // P-LOCK editing: keep the range, take the value from the selected note's lock.
    if (knobsEditLocks)
    {
        blendAttachment.reset();
        blendSlider.setDoubleClickReturnValue (false, 0.0);
        refreshLockKnobs();
    }
}

void FavKicksEditor::onBlendValueChanged()
{
    const int param = attachedBlendParam != nullptr ? NoteLocks::findParam (attachedBlendParam) : -1;
    if (! knobsEditLocks || attachingControl || lockKey < 0 || param < 0)
        return;

    kickProcessor.setNoteLock (lockKey, param, static_cast<float> (blendSlider.getValue()));
    if (! static_cast<bool> (blendSlider.getProperties()[kLockedProperty]))
    {
        blendSlider.getProperties().set (kLockedProperty, true);
        blendSlider.repaint();
    }
    updateLockNoteButton();
}

void FavKicksEditor::updateWellForModel (int modelIndex)
{
    // The dark well shows what matters for the selected model.
    const bool isSample = (modelIndex == static_cast<int> (KickModelId::Sample));
    const bool is707 = (modelIndex == static_cast<int> (KickModelId::TR707));
    const bool isLinnDrum = (modelIndex == static_cast<int> (KickModelId::LinnDrum));
    const bool hasSlot = FavKicksProcessor::modelHasSlot (modelIndex);
    const int shownKick = getShownKick();
    const bool slotLoaded = hasSlot && kickProcessor.hasKickLayerOf (modelIndex, shownKick, 0);
    const bool hasLayerA = isSample && kickProcessor.hasKickLayerOf (modelIndex, shownKick, 0);
    const bool hasLayerB = isSample && kickProcessor.hasKickLayerOf (modelIndex, shownKick, 1);
    const bool canLoad = ! knobsEditLocks;   // Loading always goes to the base sound
    const bool showBlend = is707 || slotLoaded || hasLayerB;

    loadErrorText.clear();
    loadSampleButton.setButtonText (isSample ? "Load A" : "Load kick");
    loadSampleButton.setVisible (canLoad && (isSample || hasSlot));
    sampleNameLabel.setVisible (isSample || hasSlot);
    sampleNameLabel.setFont (Theme::monoFont (isSample ? 13.0f : 14.0f));
    clearSlotButton.setVisible (canLoad && slotLoaded);

    // Layer B becomes available once layer A is loaded
    loadLayerBButton.setVisible (canLoad && hasLayerA);
    layerBNameLabel.setVisible (hasLayerA);

    builtInInfoLabel.setText (is707 ? "Two original 707 kick samples - blend them:"
                                    : "Original LinnDrum kick sample.",
                              juce::dontSendNotification);
    builtInInfoLabel.setVisible (is707 || isLinnDrum);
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

    const int infoRight = blendSlider.isVisible() ? blendLeftLabel.getX() - 12 : kWidth - kMargin - 12;
    builtInInfoLabel.setBounds (kMargin + 12, wellInnerY, infoRight - (kMargin + 12), innerHeight);
}

void FavKicksEditor::rebuildKickKeys()
{
    kickKeys.clear();
    kickKeyNames.clear();

    for (int i = 0; i < kickProcessor.getNumSavedKicks(); ++i)
    {
        const auto name = kickProcessor.getSavedKickName (i);
        kickKeyNames.add (name);

        auto key = std::make_unique<ModelKeyButton> (name, *kUserKeyColours[static_cast<size_t> (i) % 4]);
        key->setButtonText (name);
        key->onClick = [this, i]
        {
            if (knobsEditLocks)
            {
                kickProcessor.setNoteSource (lockKey, -1, i);
                updateNoteLockEditing();
                return;
            }

            if (kickProcessor.isRecordArmed() && kickProcessor.recordKickChange (-1, i))
            {
                refreshKeyStates();
                return;
            }

            kickProcessor.selectSavedKick (i);
            onKickChanged();
        };
        key->onPopupMenu = [this, i] { showKickMenu (i); };
        keysHolder.addAndMakeVisible (*key);
        kickKeys.push_back (std::move (key));
    }

    refreshKeyStates();
}

void FavKicksEditor::refreshKeyStates()
{
    const int shownKick = getShownKick();

    // Orange LED: the kick a recorded kick change of the pattern plays now
    int changeModel = -1;
    int changeKick = FavKicksProcessor::kScratchKick;
    const bool changed = kickProcessor.getKickChangeNow (changeModel, changeKick);
    for (int i = 0; i < kNumModels; ++i)
        if (modelKeys[static_cast<size_t> (i)] != nullptr)
            modelKeys[static_cast<size_t> (i)]->setSecondaryLit (changed && changeKick == FavKicksProcessor::kScratchKick && changeModel == i);

    for (size_t i = 0; i < kickKeys.size(); ++i)
    {
        kickKeys[i]->setToggleState (static_cast<int> (i) == shownKick, juce::dontSendNotification);
        kickKeys[i]->setSecondaryLit (changed && changeKick == static_cast<int> (i));
        kickKeys[i]->setModified (kickProcessor.isSavedKickModified (static_cast<int> (i)));
    }

    // The Sample draft tab, while open
    if (auto& sampleKey = modelKeys[static_cast<size_t> (KickModelId::Sample)]; sampleKey != nullptr)
    {
        sampleKey->setVisible (kickProcessor.isSampleDraftOpen());
        sampleKey->setModified (kickProcessor.isSampleDraftModified());
    }

    if (addKickKey != nullptr)
        addKickKey->setEnabled (! knobsEditLocks);

    layoutKeys();
}

void FavKicksEditor::layoutKeys()
{
    // Model keys, then saved kicks, then the Sample draft; the holder scrolls inside the
    // viewport. "+ Add" sits outside it, at the right.
    int x = 0;
    for (int i = 0; i < kNumModels; ++i)
    {
        auto& key = modelKeys[static_cast<size_t> (i)];
        if (key == nullptr || isSampleKey (i))
            continue;
        key->setBounds (x, 0, kKeyWidth, kKeyHeight);
        x += kKeyWidth + kKeyGap;
    }

    for (auto& key : kickKeys)
    {
        const int width = key->getIdealWidth (kKeyWidth, kMaxUserKeyWidth);
        key->setBounds (x, 0, width, kKeyHeight);
        x += width + kKeyGap;
    }

    if (auto& sampleKey = modelKeys[static_cast<size_t> (KickModelId::Sample)]; sampleKey != nullptr && sampleKey->isVisible())
    {
        sampleKey->setBounds (x, 0, kKeyWidth, kKeyHeight);
        x += kKeyWidth + kKeyGap;
    }

    const int addX = kWidth - kMargin - kKeyWidth;
    if (addKickKey != nullptr)
        addKickKey->setBounds (addX, kKeysY, kKeyWidth, kKeyHeight);

    const int viewWidth = addX - kKeyGap - kMargin;
    keysViewport.setBounds (kMargin, kKeysY, viewWidth, kKeyHeight + kKeysScrollBarGap + kKeysScrollBarHeight);
    keysHolder.setSize (juce::jmax (x - kKeyGap, viewWidth), kKeyHeight);
}

void FavKicksEditor::showModelKeyMenu (int model)
{
    juce::PopupMenu menu;
    menu.addSectionHeader (getKickModelSpec (model).name);

    // Both act on the model key's kick: open it first.
    const auto openIt = [this, model]
    {
        if (kickProcessor.getActiveKick() != FavKicksProcessor::kScratchKick || getCurrentModel() != model)
        {
            kickProcessor.selectScratchKick (model);
            onKickChanged();
        }
    };

    menu.addItem ("Save as new kick...", ! knobsEditLocks, false, [this, openIt]
    {
        openIt();
        askNameAndSaveKick();
    });
    menu.addItem ("Reset to the original sound", ! knobsEditLocks, false, [this, openIt]
    {
        openIt();
        resetToModelDefaults();
    });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (modelKeys[static_cast<size_t> (model)].get()));
}

bool FavKicksEditor::isSampleKey (int model) const
{
    return model == static_cast<int> (KickModelId::Sample);
}

void FavKicksEditor::showSampleDraftMenu()
{
    const auto sampleModel = static_cast<int> (KickModelId::Sample);
    const auto openIt = [this, sampleModel]
    {
        if (kickProcessor.getActiveKick() != FavKicksProcessor::kScratchKick || getCurrentModel() != sampleModel)
        {
            kickProcessor.selectScratchKick (sampleModel);
            onKickChanged();
        }
    };

    juce::PopupMenu menu;
    menu.addSectionHeader ("Sample (not saved)");
    menu.addItem ("Save...", ! knobsEditLocks, false, [this, openIt]
    {
        openIt();
        askNameAndSaveKick();
    });
    menu.addItem ("Reset to the original sound", ! knobsEditLocks, false, [this, openIt]
    {
        openIt();
        resetToModelDefaults();
    });
    menu.addSeparator();
    menu.addItem ("Discard", ! knobsEditLocks, false, [this]
    {
        kickProcessor.closeSampleDraft();
        onKickChanged();
    });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (modelKeys[static_cast<size_t> (sampleModel)].get()));
}

void FavKicksEditor::showKickMenu (int kickIndex)
{
    const bool modified = kickProcessor.isSavedKickModified (kickIndex);
    const bool canEdit = ! knobsEditLocks;

    // Save, save as and revert act on the playing kick: open this one first.
    const auto openIt = [this, kickIndex]
    {
        if (kickProcessor.getActiveKick() != kickIndex)
        {
            kickProcessor.selectSavedKick (kickIndex);
            onKickChanged();
        }
    };

    juce::PopupMenu menu;
    menu.addSectionHeader (kickProcessor.getSavedKickName (kickIndex));
    menu.addItem ("Save", canEdit && modified, false, [this, openIt]
    {
        openIt();
        if (! kickProcessor.saveActiveKick())
            loadErrorText = "Could not save the kick";
        onKickChanged();
    });
    menu.addItem ("Save as new kick...", canEdit, false, [this, openIt]
    {
        openIt();
        askNameAndSaveKick();
    });
    menu.addItem ("Revert to saved", canEdit && modified, false, [this, openIt]
    {
        openIt();
        kickProcessor.revertActiveKick();
        onKickChanged();
    });

    menu.addSeparator();
    menu.addItem ("Rename...", [this, kickIndex]
    {
        askForName ("Rename kick", {}, kickProcessor.getSavedKickName (kickIndex), "Rename", [this, kickIndex] (const juce::String& name)
        {
            kickProcessor.renameSavedKick (kickIndex, name);
            rebuildKickKeys();
        });
    });
    menu.addItem ("Delete...", [this, kickIndex]
    {
        askToConfirm ("Delete kick", "Delete \"" + kickProcessor.getSavedKickName (kickIndex) + "\" and its samples? This cannot be undone.",
                      "Delete", [this, kickIndex]
        {
            kickProcessor.deleteSavedKick (kickIndex);
            rebuildKickKeys();
            onKickChanged();
        });
    });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (kickKeys[static_cast<size_t> (kickIndex)].get()));
}

void FavKicksEditor::askNameAndSaveKick()
{
    const int active = kickProcessor.getActiveKick();
    const auto modelName = isSampleKey (getCurrentModel()) ? juce::String ("Sample") : juce::String (getKickModelSpec (getCurrentModel()).name);
    const auto defaultName = active >= 0 ? kickProcessor.getSavedKickName (active) + " 2"
                                         : modelName + " " + juce::String (kickProcessor.getNumSavedKicks() + 1);

    askForName ("Save kick", "Name of the new kick: its model, samples and settings. It is kept in every FavKicks until you delete it.",
                defaultName, "Save", [this] (const juce::String& name)
    {
        if (kickProcessor.saveKickAs (name) >= 0)
        {
            rebuildKickKeys();
            onKickChanged();
            keysViewport.setViewPosition (keysHolder.getWidth(), 0);   // Bring the new key into view
        }
        else
        {
            loadErrorText = "Could not save the kick";
            timerCallback();
        }
    });
}

void FavKicksEditor::askForName (const juce::String& title, const juce::String& message, const juce::String& defaultName,
                                 const juce::String& buttonText, std::function<void (const juce::String&)> onName)
{
    nameDialog = std::make_unique<juce::AlertWindow> (title, message, juce::MessageBoxIconType::NoIcon, this);
    nameDialog->addTextEditor ("name", defaultName, "Name");
    nameDialog->addButton (buttonText, 1, juce::KeyPress (juce::KeyPress::returnKey));
    nameDialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    lookAndFeel->styleDialog (*nameDialog, buttonText);

    nameDialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, onName] (int result)
    {
        const auto name = nameDialog != nullptr ? nameDialog->getTextEditorContents ("name").trim() : juce::String();
        nameDialog.reset();

        if (result == 1 && name.isNotEmpty() && onName != nullptr)
            onName (name);
    }), false);
}

void FavKicksEditor::askToConfirm (const juce::String& title, const juce::String& message, const juce::String& buttonText,
                                   std::function<void()> onConfirm)
{
    nameDialog = std::make_unique<juce::AlertWindow> (title, message, juce::MessageBoxIconType::NoIcon, this);
    nameDialog->addButton (buttonText, 1, juce::KeyPress (juce::KeyPress::returnKey));
    nameDialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    lookAndFeel->styleDialog (*nameDialog, buttonText);

    nameDialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, onConfirm] (int result)
    {
        nameDialog.reset();
        if (result == 1 && onConfirm != nullptr)
            onConfirm();
    }), false);
}

ModelKeyButton* FavKicksEditor::getPatternKey (int patternIndex) const
{
    if (patternIndex == FavKicksProcessor::kScratchPattern)
        return scratchPatternKey.get();
    return (patternIndex >= 0 && patternIndex < static_cast<int> (patternKeys.size())) ? patternKeys[static_cast<size_t> (patternIndex)].get() : nullptr;
}

void FavKicksEditor::rebuildPatternKeys()
{
    patternKeys.clear();
    patternKeyNames.clear();

    for (int i = 0; i < kickProcessor.getNumSavedPatterns(); ++i)
    {
        const auto name = kickProcessor.getSavedPatternName (i);
        patternKeyNames.add (name);

        auto key = std::make_unique<ModelKeyButton> (name, *kUserKeyColours[static_cast<size_t> (i + 1) % 4]);
        key->setButtonText (name);
        key->setTextHeight (17.0f);
        key->onClick = [this, i]
        {
            kickProcessor.selectPattern (i);
            refreshPatternKeys();
        };
        key->onPopupMenu = [this, i] { showPatternMenu (i); };
        key->onDoubleClick = [this, i]
        {
            kickProcessor.selectPatternNow (i);   // Double-click: right away, without waiting for the loop end
            refreshPatternKeys();
        };
        patternHolder.addAndMakeVisible (*key);
        patternKeys.push_back (std::move (key));
    }

    refreshPatternKeys();
}

void FavKicksEditor::refreshPatternKeys()
{
    // The playing pattern is lit; one waiting for the loop end blinks.
    const int active = kickProcessor.getActivePattern();
    const int queued = kickProcessor.getQueuedPattern();
    const bool blinkOn = (juce::Time::getMillisecondCounter() / 200) % 2 == 0;

    for (int i = FavKicksProcessor::kScratchPattern; i < static_cast<int> (patternKeys.size()); ++i)
    {
        if (auto* key = getPatternKey (i))
        {
            key->setToggleState (i == active || (i == queued && blinkOn), juce::dontSendNotification);
            key->setModified (kickProcessor.isPatternModified (i));
        }
    }

    layoutPatternKeys();
}

void FavKicksEditor::layoutPatternKeys()
{
    int x = 0;
    const auto place = [&x] (ModelKeyButton& key, int width)
    {
        key.setBounds (x, 0, width, kPatternKeyHeight);
        x += width + kKeyGap;
    };

    if (scratchPatternKey != nullptr)
        place (*scratchPatternKey, scratchPatternKey->getIdealWidth (kPatternKeyWidth, kMaxUserKeyWidth));
    for (auto& key : patternKeys)
        place (*key, key->getIdealWidth (kPatternKeyWidth, kMaxUserKeyWidth));
    if (savePatternKey != nullptr)
        place (*savePatternKey, kPatternKeyWidth);

    const int viewWidth = kWidth - 2 * kMargin;
    patternViewport.setBounds (kMargin, kPatternKeysY, viewWidth, kPatternKeyHeight + kPatternScrollBarGap + kPatternScrollBarHeight);
    patternHolder.setSize (juce::jmax (x - kKeyGap, viewWidth), kPatternKeyHeight);
}

void FavKicksEditor::showPatternMenu (int patternIndex)
{
    const bool isScratch = patternIndex == FavKicksProcessor::kScratchPattern;
    const bool isActive = kickProcessor.getActivePattern() == patternIndex;
    const bool modified = kickProcessor.isPatternModified (patternIndex);

    juce::PopupMenu menu;
    menu.addSectionHeader (isScratch ? juce::String ("PATTERN") : kickProcessor.getSavedPatternName (patternIndex));

    // Saving and reverting act on the playing pattern.
    menu.addItem ("Save", ! isScratch && isActive && modified, false, [this]
    {
        kickProcessor.saveActivePattern();
        refreshPatternKeys();
    });
    menu.addItem ("Save as new pattern...", isActive, false, [this] { askNameAndSavePattern(); });
    menu.addItem ("Revert to saved", ! isScratch && isActive && modified, false, [this]
    {
        kickProcessor.revertActivePattern();
        refreshPatternKeys();
        refreshSteps();
    });

    if (! isScratch)
    {
        menu.addSeparator();
        menu.addItem ("Rename...", [this, patternIndex]
        {
            askForName ("Rename pattern", {}, kickProcessor.getSavedPatternName (patternIndex), "Rename", [this, patternIndex] (const juce::String& name)
            {
                kickProcessor.renameSavedPattern (patternIndex, name);
                rebuildPatternKeys();
            });
        });
        menu.addItem ("Delete...", [this, patternIndex]
        {
            askToConfirm ("Delete pattern", "Delete \"" + kickProcessor.getSavedPatternName (patternIndex) + "\"? This cannot be undone.",
                          "Delete", [this, patternIndex]
            {
                kickProcessor.deleteSavedPattern (patternIndex);
                rebuildPatternKeys();
            });
        });
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (getPatternKey (patternIndex)));
}

void FavKicksEditor::askNameAndSavePattern()
{
    const int active = kickProcessor.getActivePattern();
    const auto defaultName = active >= 0 ? kickProcessor.getSavedPatternName (active) + " 2"
                                         : "Pattern " + juce::String (kickProcessor.getNumSavedPatterns() + 1);

    askForName ("Save pattern", "Name of the new pattern: steps, length, shuffle, locks and automation. It is kept in every FavKicks until you delete it.",
                defaultName, "Save", [this] (const juce::String& name)
    {
        if (kickProcessor.savePatternAs (name) >= 0)
        {
            rebuildPatternKeys();
            patternViewport.setViewPosition (patternHolder.getWidth(), 0);
        }
    });
}

void FavKicksEditor::setUpKnob (Knob& knob, const char* paramId, const juce::String& title)
{
    knob.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, kKnobTextBoxWidth, kKnobTextBoxHeight);
    addAndMakeVisible (knob.slider);

    knob.label.setText (title.toUpperCase(), juce::dontSendNotification);
    knob.label.setFont (Theme::labelFont (15.0f));
    knob.label.setJustificationType (juce::Justification::centred);
    knob.label.setColour (juce::Label::textColourId, Theme::label);
    addAndMakeVisible (knob.label);

    auto& state = kickProcessor.getValueTreeState();
    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, knob.slider);

    // Double-click returns the knob to the model's original value.
    if (auto* param = state.getParameter (paramId))
        knob.slider.setDoubleClickReturnValue (true, static_cast<double> (param->convertFrom0to1 (param->getDefaultValue())));

    // Envelope previews in the group titles follow their knobs.
    const int knobIndex = static_cast<int> (&knob - knobs.data());
    knob.slider.onValueChange = [this, knobIndex] { onKnobValueChanged (knobIndex); };
    knob.slider.onDragStart = [this, &knob] { setControlTouched (knob.slider, true); };
    knob.slider.onDragEnd = [this, &knob] { setControlTouched (knob.slider, false); };
    knob.slider.addMouseListener (this, false);
}

void FavKicksEditor::resetToModelDefaults()
{
    // Every setting is relative to the model, so the defaults give its original sound.
    // The model and the samples stay.
    auto& state = kickProcessor.getValueTreeState();

    for (int i = 0; i < KickParams::numParams; ++i)
    {
        if (auto* param = state.getParameter (KickParams::getParamId (i)))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->getDefaultValue());
            param->endChangeGesture();
        }
    }
    updateLoopMode();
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

    // Synth models: the file is layered with the synthesis.
    if (FavKicksProcessor::modelHasSlot (model))
    {
        if (! kickProcessor.loadKickLayer (0, file))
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

    // Sample model: fill layer A first, then layer B.
    if (model == static_cast<int> (KickModelId::Sample))
    {
        loadSampleLayerFromFile (kickProcessor.hasKickLayer (0) ? 1 : 0, file);
        return;
    }

    // 707 and LinnDrum: a new Sample tab, with the file as its layer A.
    kickProcessor.openSampleDraft();
    onKickChanged();
    loadSampleLayerFromFile (0, file);
}

void FavKicksEditor::loadSampleLayerFromFile (int layer, const juce::File& file)
{
    if (! kickProcessor.loadKickLayer (layer, file))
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

void FavKicksEditor::timerCallback()
{
    updateTempoDisplay();
    updatePlayButton();
    updateVolumeDisplay();   // Follows the host's automation of volume and mute
    updateTempoKeys();

    // Bend keys light up while the bend is on
    const double bend = kickProcessor.getCurrentPitchBend();
    bendKeys.setLitDirection (bend > 1.0e-4 ? 1 : (bend < -1.0e-4 ? -1 : 0));

    // P-LOCK: the last played note becomes the note being edited.
    const int noteOnCount = kickProcessor.getNoteOnCount();
    if (noteOnCount != lastSeenNoteOnCount)
    {
        lastSeenNoteOnCount = noteOnCount;
        if (kickProcessor.isNoteLockModeOn())
            lockKey = kickProcessor.getLastPlayedNote();
    }
    if (knobs[static_cast<size_t> (kLoopKnob)].attachment != nullptr || knobsEditLocks)
        updateNoteLockEditing();
    refreshSteps();

    // More than 16 steps: one more row of keys per group of 16, and a taller window
    kickProcessor.syncAutomationLength();
    if (getStepRows() != shownStepRows)
    {
        shownStepRows = getStepRows();
        setSize (kWidth, kHeight + (shownStepRows - 1) * (kStepRowHeight + kStepRowGap));
        repaint();
    }

    // Record: blinks while armed; knobs show their automation
    recordButton.setBlinkOn ((juce::Time::getMillisecondCounter() / 400) % 2 == 0);
    refreshAutomationDisplay();

    // Loop sync changed by the host or a preset (the knobs exist once their attachments do)
    if ((knobs[static_cast<size_t> (kLoopKnob)].attachment != nullptr || knobsEditLocks)
        && (kickProcessor.getValueTreeState().getRawParameterValue (ParamIds::loopSync)->load() > 0.5f) != loopKnobSynced)
        updateLoopMode();

    // Keeps file names in sync, including when a session restores samples.
    const int model = getShownModel();
    juce::String text;
    juce::String textB;

    const int shownKick = getShownKick();
    if (FavKicksProcessor::modelHasSlot (model))
    {
        const auto name = kickProcessor.getKickLayerNameOf (model, shownKick, 0);
        text = name.isEmpty() ? juce::String ("drop a kick here to layer it") : name;
    }
    else
    {
        const auto nameA = kickProcessor.getKickLayerNameOf (model, shownKick, 0);
        const auto nameB = kickProcessor.getKickLayerNameOf (model, shownKick, 1);
        text = nameA.isEmpty() ? juce::String ("drop an audio file here") : nameA;
        textB = nameB.isEmpty() ? juce::String ("optional") : nameB;
    }

    if (loadErrorText.isNotEmpty())
        text = loadErrorText;

    if (sampleNameLabel.getText() != text)
        sampleNameLabel.setText (text, juce::dontSendNotification);
    if (layerBNameLabel.getText() != textB)
        layerBNameLabel.setText (textB, juce::dontSendNotification);

    // Another action may have added, renamed or removed kicks or patterns.
    juce::StringArray names;
    for (int i = 0; i < kickProcessor.getNumSavedKicks(); ++i)
        names.add (kickProcessor.getSavedKickName (i));
    if (names != kickKeyNames)
        rebuildKickKeys();
    else
        refreshKeyStates();   // Modified dots

    juce::StringArray patternNames;
    for (int i = 0; i < kickProcessor.getNumSavedPatterns(); ++i)
        patternNames.add (kickProcessor.getSavedPatternName (i));
    if (patternNames != patternKeyNames)
        rebuildPatternKeys();
    else
        refreshPatternKeys();

    // The kick or the pattern changed from elsewhere (a session load, the host)
    if (getShownKick() != lastShownKick)
        onKickChanged();
    if (noteLockButton.getToggleState() != static_cast<bool> (noteLockButton.getProperties()["shownOn"]))
    {
        noteLockButton.getProperties().set ("shownOn", noteLockButton.getToggleState());
        updateNoteLockButton();
    }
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

    // Volume block: caption, and the dark display behind the value (slightly recessed)
    g.setColour (Theme::headerSubText);
    g.setFont (Theme::labelFont (12.0f));
    g.drawText ("VOLUME", volumeCaptionBounds, juce::Justification::centred);

    const auto volumeDisplayArea = volumeDisplay.getBounds().toFloat();
    g.setColour (Theme::display);
    g.fillRoundedRectangle (volumeDisplayArea, 4.0f);   // Same corners as the M square
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawLine (volumeDisplayArea.getX() + 3.0f, volumeDisplayArea.getY() + 0.5f,
                volumeDisplayArea.getRight() - 3.0f, volumeDisplayArea.getY() + 0.5f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.1f));
    g.drawLine (volumeDisplayArea.getX() + 3.0f, volumeDisplayArea.getBottom() + 0.5f,
                volumeDisplayArea.getRight() - 3.0f, volumeDisplayArea.getBottom() + 0.5f, 1.0f);

    // Red stripe
    g.setColour (Theme::accent);
    g.fillRect (0, kHeaderHeight, kWidth, kStripeHeight);

    // KICK module: sample well and knob groups on the silver panel
    g.setColour (Theme::well);
    g.fillRoundedRectangle (juce::Rectangle<int> (kMargin, kWellY, kWidth - 2 * kMargin, kWellHeight).toFloat(), 4.0f);

    drawGroupPanels (g);

    // SEQUENCER module: its own dark band across the bottom, a separate engine
    g.setColour (Theme::header);
    g.fillRect (0, kSequencerY, kWidth, getHeight() - kSequencerY);
    g.setColour (Theme::accent);
    g.fillRect (0, kSequencerY, kWidth, kSeqDarkRule);

    g.setColour (Theme::headerText);
    g.setFont (Theme::boldFont (22.0f));
    g.drawText ("SEQUENCER", kMargin, kSeqRowY, kSeqTitleWidth, kSeqRowHeight, juce::Justification::centredLeft);

    // Caption for the tempo display
    g.setColour (Theme::headerSubText);
    g.setFont (Theme::labelFont (14.0f));
    if (! bpmSyncButton.isVisible())
        g.drawText ("BPM", bpmSlider.getX() - 40, bpmSlider.getY(), 34, bpmSlider.getHeight(), juce::Justification::centredRight);

    // Highlight the whole window while an audio file is dragged over it.
    if (fileDragHover)
    {
        g.setColour (Theme::accent);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f, 3.0f);
    }
}

void FavKicksEditor::resized()
{
    // Header: the name, the visualizer, and a small HIT
    hitButton.setBounds (kWidth - kMargin - 44, 14, 44, 36);

    const int titleWidth = juce::roundToInt (juce::TextLayout::getStringWidth (Theme::boldFont (34.0f), "FAVKICKS"));
    const int subtitleWidth = juce::roundToInt (juce::TextLayout::getStringWidth (Theme::labelFont (16.0f), "RHYTHM KICK GENERATOR"));
    // Volume block after the subtitle: knob, then "VOLUME" over the display and the M square
    const int subtitleRight = kMargin + titleWidth + 14 + subtitleWidth;
    volumeSlider.setBounds (subtitleRight + 18, (kHeaderHeight - kVolumeKnobSize) / 2, kVolumeKnobSize, kVolumeKnobSize);
    const int volumeColumnX = volumeSlider.getRight() + 6;
    volumeCaptionBounds = { volumeColumnX, kVolumeDisplayY - kVolumeCaptionHeight - 3, kVolumeDisplayWidth, kVolumeCaptionHeight };
    volumeDisplay.setBounds (volumeColumnX, kVolumeDisplayY, kVolumeDisplayWidth, kVolumeDisplayHeight);
    muteButton.setBounds (volumeDisplay.getRight() + 4, kVolumeDisplayY, kVolumeDisplayHeight, kVolumeDisplayHeight);

    // Visualizer: a fixed width against HIT, after the volume block
    const int visualizerLeftLimit = muteButton.getRight() + 16;
    const int visualizerWidth = juce::jmin (kVisualizerWidth, hitButton.getX() - 18 - visualizerLeftLimit);
    arcVisualizer.setBounds (hitButton.getX() - 18 - visualizerWidth, 14, juce::jmax (40, visualizerWidth), 36);

    // Kick row (scrollable), well and knobs; then the sequencer module
    layoutKeys();
    layoutWell (getShownModel());
    layoutKnobGroups();
    layoutSequencer();
}

void FavKicksEditor::setUpVolume()
{
    auto& state = kickProcessor.getValueTreeState();

    // Knob: analog style drawn by the look and feel, double-click back to 0 dB
    volumeSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    volumeSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    volumeSlider.getProperties().set (kHeaderKnobProperty, true);
    volumeSlider.onValueChange = [this] { updateVolumeDisplay(); };
    addAndMakeVisible (volumeSlider);
    volumeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, ParamIds::volume, volumeSlider);
    if (auto* param = state.getParameter (ParamIds::volume))
        volumeSlider.setDoubleClickReturnValue (true, static_cast<double> (param->convertFrom0to1 (param->getDefaultValue())));

    // Value display: double-click to type a value ("-6", "-6 dB", "-inf")
    volumeDisplay.setFont (Theme::monoFont (13.0f));
    volumeDisplay.setJustificationType (juce::Justification::centred);
    volumeDisplay.setBorderSize ({});
    volumeDisplay.setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    volumeDisplay.setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    volumeDisplay.setColour (juce::Label::textWhenEditingColourId, Theme::displayText);
    volumeDisplay.setColour (juce::Label::backgroundWhenEditingColourId, Theme::display);
    volumeDisplay.setColour (juce::Label::outlineWhenEditingColourId, juce::Colours::transparentBlack);
    volumeDisplay.setEditable (false, true, false);
    volumeDisplay.onTextChange = [this]
    {
        if (auto* param = kickProcessor.getValueTreeState().getParameter (ParamIds::volume))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->getValueForText (volumeDisplay.getText()));
            param->endChangeGesture();
        }
        updateVolumeDisplay();
    };
    addAndMakeVisible (volumeDisplay);

    // M square: outlined when off, filled red when muted
    muteButton.setClickingTogglesState (true);
    muteButton.getProperties().set (kCompactButtonProperty, true);
    muteButton.getProperties().set (kButtonFontHeightProperty, 13.0);
    muteButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    muteButton.setColour (juce::TextButton::buttonOnColourId, Theme::accent);
    muteButton.setTooltip ("Mute (M)");
    muteButton.onClick = [this] { updateVolumeDisplay(); };
    addAndMakeVisible (muteButton);
    muteAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, ParamIds::mute, muteButton);

    updateVolumeDisplay();
}

void FavKicksEditor::updateVolumeDisplay()
{
    const bool muted = muteButton.getToggleState();

    // Colours only repaint when they actually change, so this is cheap from the timer.
    muteButton.setColour (juce::TextButton::textColourOffId, muted ? Theme::accentText : Theme::headerSubText);
    volumeDisplay.setColour (juce::Label::textColourId, muted ? Theme::ledOn : Theme::displayText);

    if (volumeDisplay.isBeingEdited())
        return;

    juce::String text ("MUTE");
    if (! muted)
        if (auto* param = kickProcessor.getValueTreeState().getParameter (ParamIds::volume))
            text = param->getCurrentValueAsText();

    if (volumeDisplay.getText() != text)
        volumeDisplay.setText (text, juce::dontSendNotification);
}

void FavKicksEditor::nudgeVolume (float deltaDb)
{
    auto* param = dynamic_cast<juce::RangedAudioParameter*> (kickProcessor.getValueTreeState().getParameter (ParamIds::volume));
    if (param == nullptr)
        return;

    const auto& range = param->getNormalisableRange();
    const float current = param->convertFrom0to1 (param->getValue());
    const float target = range.snapToLegalValue (juce::jlimit (range.start, range.end,
                                                               std::round ((current + deltaDb) * 10.0f) / 10.0f));

    param->beginChangeGesture();
    param->setValueNotifyingHost (param->convertTo0to1 (target));
    param->endChangeGesture();
}

void FavKicksEditor::stepTempo (int steps)
{
    // 0.05 % of the tempo per step, on the display's 0.01 BPM grid (at least one hundredth)
    const double current = bpmSlider.getValue();
    const double step = juce::jmax (0.01, std::round (current * kTempoKeyStep * 100.0) / 100.0);
    nudgeTempo (static_cast<float> (steps * step));
}

void FavKicksEditor::updateTempoKeys()
{
    if (tempoKeyDirection == 0)
        return;

    // JUCE gives no key-up event: the arrow is polled
    const bool stillDown = juce::KeyPress::isKeyCurrentlyDown (tempoKeyDirection < 0 ? juce::KeyPress::upKey
                                                                                      : juce::KeyPress::downKey);
    if (! stillDown)
    {
        tempoKeyDirection = 0;
        return;
    }

    // Slow phase: one step every kTempoKeyRepeatTicks ticks, so the value can be walked step by step
    if (tempoKeyHeldTicks < kTempoKeyFastAfterTicks)
    {
        ++tempoKeyHeldTicks;
        if (++tempoKeyTicks >= kTempoKeyRepeatTicks)
        {
            tempoKeyTicks = 0;
            stepTempo (tempoKeyDirection);
        }
        return;
    }

    // Fast phase: several steps on every tick
    stepTempo (tempoKeyDirection * kTempoKeyFastSteps);
}

void FavKicksEditor::nudgeTempo (float deltaBpm)
{
    auto* param = dynamic_cast<juce::RangedAudioParameter*> (kickProcessor.getValueTreeState().getParameter (ParamIds::bpm));
    if (param == nullptr)
        return;

    // From the tempo on display: the host's while following it. Like a drag on the display,
    // the edit stops following the host.
    const auto& range = param->getNormalisableRange();
    const float current = static_cast<float> (bpmSlider.getValue());
    const float target = range.snapToLegalValue (juce::jlimit (range.start, range.end,
                                                               std::round ((current + deltaBpm) * 100.0f) / 100.0f));

    param->beginChangeGesture();
    param->setValueNotifyingHost (param->convertTo0to1 (target));
    param->endChangeGesture();
    updateTempoDisplay();
}

void FavKicksEditor::toggleMute()
{
    if (auto* param = kickProcessor.getValueTreeState().getParameter (ParamIds::mute))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->getValue() >= 0.5f ? 0.0f : 1.0f);
        param->endChangeGesture();
    }
}

const char* FavKicksEditor::paramIdForKnob (int knobIndex) const
{
    if (knobIndex == kLoopKnob)
        return loopKnobSynced ? ParamIds::loopDivision : ParamIds::loopLength;
    return kKnobInfos[knobIndex].paramId;
}

int FavKicksEditor::lockParamForKnob (int knobIndex) const
{
    return NoteLocks::findParam (paramIdForKnob (knobIndex));
}

int FavKicksEditor::findKnob (const juce::Component* component) const
{
    for (size_t i = 0; i < knobs.size(); ++i)
        if (component == &knobs[i].slider || (component != nullptr && knobs[i].slider.isParentOf (component)))
            return static_cast<int> (i);
    return -1;
}

void FavKicksEditor::attachKnob (int knobIndex)
{
    auto& state = kickProcessor.getValueTreeState();
    auto& knob = knobs[static_cast<size_t> (knobIndex)];
    const char* paramId = paramIdForKnob (knobIndex);
    const juce::ScopedValueSetter<bool> attaching (attachingControl, true);
    knob.attachment.reset();

    // Give the slider the new range and value first: otherwise the old value, clamped
    // to the new range, would be written to the parameter when the attachment connects.
    if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (state.getParameter (paramId)))
    {
        const auto& range = param->getNormalisableRange();
        knob.slider.setNormalisableRange ({ static_cast<double> (range.start), static_cast<double> (range.end),
                                            static_cast<double> (range.interval), static_cast<double> (range.skew) });
        knob.slider.setValue (static_cast<double> (param->convertFrom0to1 (param->getValue())), juce::dontSendNotification);
    }

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, knob.slider);
    if (auto* param = state.getParameter (paramId))
        knob.slider.setDoubleClickReturnValue (true, static_cast<double> (param->convertFrom0to1 (param->getDefaultValue())));
}

void FavKicksEditor::onKnobValueChanged (int knobIndex)
{
    // Envelope previews in the group titles follow their knobs.
    repaint (0, kGroupsY, kWidth, getHeight() - kGroupsY);

    // P-LOCK editing: a knob move locks that value for the selected note.
    const int param = lockParamForKnob (knobIndex);
    if (! knobsEditLocks || attachingControl || lockKey < 0 || param < 0)
        return;

    auto& slider = knobs[static_cast<size_t> (knobIndex)].slider;
    kickProcessor.setNoteLock (lockKey, param, static_cast<float> (slider.getValue()));
    if (! static_cast<bool> (slider.getProperties()[kLockedProperty]))
    {
        slider.getProperties().set (kLockedProperty, true);
        slider.repaint();
    }
    updateLockNoteButton();
}

void FavKicksEditor::updateNoteLockEditing()
{
    const bool lockMode = kickProcessor.isNoteLockModeOn();
    const bool editingStep = lockKey >= FavKicksProcessor::kStepKeyBase;
    if (! lockMode && ! editingStep)
        lockKey = -1;   // Note locks only exist with P-LOCK on; step locks always do

    const bool shouldEdit = editingStep || (lockMode && lockKey >= 0);
    if (shouldEdit != knobsEditLocks)
    {
        knobsEditLocks = shouldEdit;
        for (int i = 0; i < kNumKnobs; ++i)
        {
            if (lockParamForKnob (i) < 0)
                continue;

            auto& knob = knobs[static_cast<size_t> (i)];
            if (shouldEdit)
            {
                // Detached: the slider keeps the parameter's range and texts, its value is the lock's.
                knob.attachment.reset();
                knob.slider.setDoubleClickReturnValue (false, 0.0);
            }
            else
            {
                attachKnob (i);
                knob.slider.getProperties().set (kLockedProperty, false);
                knob.slider.repaint();
            }
        }

        // The well's crossfade fader works the same way.
        if (shouldEdit)
        {
            blendAttachment.reset();
            blendSlider.setDoubleClickReturnValue (false, 0.0);
        }
        else
        {
            const char* blendParam = attachedBlendParam;
            attachedBlendParam = nullptr;
            attachBlendSlider (blendParam);
            blendSlider.getProperties().set (kLockedProperty, false);
            blendSlider.repaint();
        }
    }

    // The keys and the well follow the note's source lock.
    if (getShownModel() != lastShownModel || getShownKick() != lastShownKick)
        showSelectedModel (getShownModel());

    refreshLockKnobs();
    updateLockNoteButton();
}

void FavKicksEditor::refreshLockKnobs()
{
    if (! knobsEditLocks)
        return;

    // Each knob shows the selected note's lock, or the base value when not locked.
    auto& state = kickProcessor.getValueTreeState();
    bool changed = false;
    for (int i = 0; i < kNumKnobs; ++i)
    {
        const int param = lockParamForKnob (i);
        if (param < 0)
            continue;

        auto& slider = knobs[static_cast<size_t> (i)].slider;
        const bool locked = kickProcessor.hasNoteLock (lockKey, param);
        const double value = locked ? static_cast<double> (kickProcessor.getNoteLock (lockKey, param))
                                    : static_cast<double> (state.getRawParameterValue (paramIdForKnob (i))->load());

        if (std::abs (slider.getValue() - value) > 1.0e-6 && slider.getThumbBeingDragged() < 0 && ! slider.isMouseButtonDown())
        {
            slider.setValue (value, juce::dontSendNotification);
            changed = true;
        }

        if (static_cast<bool> (slider.getProperties()[kLockedProperty]) != locked)
        {
            slider.getProperties().set (kLockedProperty, locked);
            slider.repaint();
        }
    }

    if (changed)
        repaint (0, kGroupsY, kWidth, getHeight() - kGroupsY);

    // Crossfade fader of the well
    const int blendParam = attachedBlendParam != nullptr ? NoteLocks::findParam (attachedBlendParam) : -1;
    if (blendParam >= 0 && blendAttachment == nullptr)
    {
        const bool locked = kickProcessor.hasNoteLock (lockKey, blendParam);
        const double value = locked ? static_cast<double> (kickProcessor.getNoteLock (lockKey, blendParam))
                                    : static_cast<double> (state.getRawParameterValue (attachedBlendParam)->load());
        if (std::abs (blendSlider.getValue() - value) > 1.0e-6 && ! blendSlider.isMouseButtonDown())
            blendSlider.setValue (value, juce::dontSendNotification);
        if (static_cast<bool> (blendSlider.getProperties()[kLockedProperty]) != locked)
        {
            blendSlider.getProperties().set (kLockedProperty, locked);
            blendSlider.repaint();
        }
    }
}

void FavKicksEditor::updateLockNoteButton()
{
    const bool editingStep = lockKey >= FavKicksProcessor::kStepKeyBase;
    const bool visible = kickProcessor.isNoteLockModeOn() || editingStep;
    lockNoteButton.setVisible (visible);
    if (! visible)
        return;

    juce::String text = "Base sound";
    if (lockKey >= 0)
    {
        const int count = kickProcessor.countNoteLocks (lockKey);
        text = (editingStep ? "Step " + juce::String (lockKey - FavKicksProcessor::kStepKeyBase + 1)
                            : "Note " + juce::MidiMessage::getMidiNoteName (lockKey, true, true, 3))
             + (count > 0 ? " - " + juce::String (count) + (count == 1 ? " lock" : " locks") : juce::String());
    }

    if (lockNoteButton.getButtonText() != text)
        lockNoteButton.setButtonText (text);

    lockNoteButton.setColour (juce::TextButton::buttonColourId, lockKey >= 0 ? Theme::displayText : juce::Colours::transparentBlack);
    lockNoteButton.setColour (juce::TextButton::textColourOffId, lockKey >= 0 ? Theme::keyText : Theme::section);
}

void FavKicksEditor::showLockNoteMenu()
{
    const bool editingStep = lockKey >= FavKicksProcessor::kStepKeyBase;
    const auto keyName = lockKey < 0 ? juce::String()
                       : editingStep ? "step " + juce::String (lockKey - FavKicksProcessor::kStepKeyBase + 1)
                                     : juce::MidiMessage::getMidiNoteName (lockKey, true, true, 3);

    juce::PopupMenu menu;
    menu.addItem ("Edit the base sound", lockKey >= 0, false, [this]
    {
        lockKey = -1;
        updateNoteLockEditing();
    });
    menu.addItem ("Clear the locks of " + (keyName.isEmpty() ? juce::String ("this note") : keyName),
                  lockKey >= 0 && kickProcessor.countNoteLocks (lockKey) > 0, false, [this]
    {
        kickProcessor.clearNoteLocks (lockKey);
        updateNoteLockEditing();
    });
    menu.addItem ("Play the base sound's model / tab", lockKey >= 0 && kickProcessor.getNoteSourceModel (lockKey) >= 0, false, [this]
    {
        kickProcessor.clearNoteSource (lockKey);
        updateNoteLockEditing();
    });
    menu.addSeparator();
    menu.addItem (editingStep ? "Clear the locks of every step" : "Clear the locks of every note", true, false, [this, editingStep]
    {
        kickProcessor.clearAllNoteLocks (editingStep ? FavKicksProcessor::kStepKeyBase : 0);
        updateNoteLockEditing();
    });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (lockNoteButton));
}

int FavKicksEditor::lockParamForComponent (const juce::Component* component) const
{
    if (component == &blendSlider || (component != nullptr && blendSlider.isParentOf (component)))
        return attachedBlendParam != nullptr ? NoteLocks::findParam (attachedBlendParam) : -1;

    const int knobIndex = findKnob (component);
    return knobIndex >= 0 ? lockParamForKnob (knobIndex) : -1;
}

void FavKicksEditor::clearLockParam (int param)
{
    if (! knobsEditLocks || lockKey < 0 || param < 0)
        return;

    kickProcessor.clearNoteLock (lockKey, param);
    refreshLockKnobs();
    updateLockNoteButton();
}

void FavKicksEditor::mouseDown (const juce::MouseEvent& e)
{
    const int param = lockParamForComponent (e.eventComponent);
    if (param < 0 || ! e.mods.isPopupMenu())
        return;

    juce::PopupMenu menu;
    if (knobsEditLocks && kickProcessor.hasNoteLock (lockKey, param))
        menu.addItem ("Clear lock", [this, param] { clearLockParam (param); });
    if (kickProcessor.hasAutomation (param))
        menu.addItem ("Clear automation", [this, param]
        {
            kickProcessor.clearAutomation (param);
            refreshAutomationDisplay();
        });

    if (menu.getNumItems() > 0)
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (e.eventComponent));
}

void FavKicksEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    clearLockParam (lockParamForComponent (e.eventComponent));
}

void FavKicksEditor::setControlTouched (const juce::Component& control, bool isTouched)
{
    // Only base-sound edits are recorded (not lock edits).
    const int param = lockParamForComponent (&control);
    if (param >= 0)
        kickProcessor.setParamTouched (param, isTouched && ! knobsEditLocks);
}

void FavKicksEditor::refreshAutomationDisplay()
{
    const auto update = [this] (juce::Slider& slider, int param)
    {
        const bool automated = param >= 0 && kickProcessor.hasAutomation (param);
        float value = 0.0f;
        const double autoValue = (automated && kickProcessor.getAutomatedValueNow (param, value))
                               ? slider.valueToProportionOfLength (juce::jlimit (slider.getMinimum(), slider.getMaximum(), static_cast<double> (value)))
                               : -1.0;

        auto& properties = slider.getProperties();
        const double previousValue = properties.getWithDefault (kAutoValueProperty, -1.0);
        if (static_cast<bool> (properties[kAutomatedProperty]) != automated || std::abs (previousValue - autoValue) > 1.0e-4)
        {
            properties.set (kAutomatedProperty, automated);
            properties.set (kAutoValueProperty, autoValue);
            slider.repaint();
        }
    };

    for (int i = 0; i < kNumKnobs; ++i)
        if (knobs[static_cast<size_t> (i)].attachment != nullptr || knobsEditLocks)   // Range set up
            update (knobs[static_cast<size_t> (i)].slider, lockParamForKnob (i));

    if (blendSlider.isVisible() && attachedBlendParam != nullptr)
        update (blendSlider, attachedBlendParam != nullptr ? NoteLocks::findParam (attachedBlendParam) : -1);
}

int FavKicksEditor::getStepRows() const
{
    return juce::jlimit (1, 4, (kickProcessor.getSequenceLength() + kStepsPerRow - 1) / kStepsPerRow);
}

void FavKicksEditor::setUpSequencer()
{
    auto& state = kickProcessor.getValueTreeState();

    // Key colours in groups of four, like the TR-808
    const juce::Colour* const groupColours[] = { &Theme::keyRed, &Theme::keyOrange, &Theme::keyYellow, &Theme::keyCream };
    for (int i = 0; i < static_cast<int> (stepButtons.size()); ++i)
    {
        auto button = std::make_unique<StepButton> (i + 1, *groupColours[(i % kStepsPerRow) / 4]);
        // Click or drag: steps on; right-click or right-drag: steps off; Shift+click: edit the step's locks
        button->onPaintStart = [this, i] (bool turnOn)
        {
            stepPaintValue = turnOn;
            kickProcessor.setStepOn (i, turnOn);
            refreshSteps();
        };
        button->onPaintDrag = [this] (juce::Point<int> editorPosition) { paintStepAt (editorPosition); };
        button->onSelect = [this, i] { selectStep (i); };
        addAndMakeVisible (*button);
        stepButtons[static_cast<size_t> (i)] = std::move (button);
    }

    // Steps and shuffle: dark displays, drag up or down to change
    const auto setUpDisplay = [this, &state] (juce::Slider& slider, juce::Label& label, const char* paramId, const juce::String& title,
                                             std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& attachment)
    {
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 0, 0);
        addAndMakeVisible (slider);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
        if (auto* param = state.getParameter (paramId))
            slider.setDoubleClickReturnValue (true, static_cast<double> (param->convertFrom0to1 (param->getDefaultValue())));

        label.setText (title, juce::dontSendNotification);
        label.setFont (Theme::labelFont (15.0f));
        label.setJustificationType (juce::Justification::centredRight);
        label.setColour (juce::Label::textColourId, Theme::headerSubText);   // On the dark sequencer module
        addAndMakeVisible (label);
    };
    setUpDisplay (seqLengthSlider, seqLengthLabel, ParamIds::seqLength, "STEPS", seqLengthAttachment);
    setUpDisplay (seqShuffleSlider, seqShuffleLabel, ParamIds::seqShuffle, "SHUFFLE", seqShuffleAttachment);
    seqLengthSlider.setTooltip ("Number of steps (drag up or down)");
    seqShuffleSlider.setTooltip ("Shuffle: delays every second sixteenth (drag up or down)");

    layoutSequencer();
    refreshSteps();
}

void FavKicksEditor::layoutSequencer()
{
    // Transport row: title, record, cue, play, tempo with its bend keys ... P-LOCK, steps, shuffle
    const int y = kSeqRowY;
    const int h = kSeqRowHeight;
    int x = kMargin + kSeqTitleWidth;

    recordButton.setBounds (x, y + 1, 34, 34);
    x += 34 + 8;
    cueButton.setBounds (x, y, 50, h);
    x += 50 + 6;
    playButton.setBounds (x, y, 62, h);
    x += 62 + 12;

    // "BPM" caption, or SYNC when the host gives a tempo, then the display and its bend keys
    bpmSyncButton.setBounds (x, y + 6, 44, 24);
    x += 44 + 6;
    bpmSlider.setBounds (x, y, kBpmDisplayWidth, h);
    // The bend keys slide 2 px under the display, so their frame continues the display's
    // (the display draws its frame 1 px inside its bounds, see BendKeys::paint).
    bendKeys.setBounds (bpmSlider.getRight() - BendKeys::kDisplayOverlap, y, 20 + BendKeys::kDisplayOverlap, h);

    int right = kWidth - kMargin;
    const auto placeDisplay = [&right, y, h] (juce::Slider& slider, juce::Label& label, int displayWidth, int labelWidth)
    {
        slider.setBounds (right - displayWidth, y + 4, displayWidth, h - 8);
        label.setBounds (slider.getX() - 4 - labelWidth, y, labelWidth, h);
        right = label.getX() - 10;
    };
    placeDisplay (seqShuffleSlider, seqShuffleLabel, 52, 50);
    placeDisplay (seqLengthSlider, seqLengthLabel, 44, 38);
    noteLockButton.setBounds (right - 60, y + 6, 60, 24);

    // Pattern row
    layoutPatternKeys();

    // Rows of 16 keys in groups of four, across the module
    const int rows = shownStepRows;
    const int keysX = kMargin;
    const int keysWidth = kWidth - 2 * kMargin;
    const int gaps = (kStepsPerRow - 1) * kStepGap + 3 * (kStepGroupGap - kStepGap);
    const float width = static_cast<float> (keysWidth - gaps) / static_cast<float> (kStepsPerRow);
    for (int i = 0; i < static_cast<int> (stepButtons.size()); ++i)
    {
        if (stepButtons[static_cast<size_t> (i)] == nullptr)
            return;

        auto& button = *stepButtons[static_cast<size_t> (i)];
        const int row = i / kStepsPerRow;
        const int column = i % kStepsPerRow;
        button.setVisible (row < rows);

        const float stepX = static_cast<float> (keysX) + static_cast<float> (column) * (width + static_cast<float> (kStepGap))
                          + static_cast<float> (column / 4) * static_cast<float> (kStepGroupGap - kStepGap);
        button.setBounds (juce::roundToInt (stepX), kStepsY + row * (kStepRowHeight + kStepRowGap), juce::roundToInt (width), kStepRowHeight);
    }
}

void FavKicksEditor::refreshSteps()
{
    const int playing = kickProcessor.getCurrentStep();
    const int length = juce::roundToInt (kickProcessor.getValueTreeState().getRawParameterValue (ParamIds::seqLength)->load());

    for (int i = 0; i < static_cast<int> (stepButtons.size()); ++i)
    {
        if (stepButtons[static_cast<size_t> (i)] == nullptr)
            continue;

        StepButton::State state;
        state.on = kickProcessor.isStepOn (i);
        state.playing = (i == playing);
        state.selected = (lockKey == FavKicksProcessor::kStepKeyBase + i);
        state.locked = kickProcessor.countNoteLocks (FavKicksProcessor::kStepKeyBase + i) > 0;
        state.inPattern = i < length;
        stepButtons[static_cast<size_t> (i)]->setState (state);
    }
}

void FavKicksEditor::paintStepAt (juce::Point<int> editorPosition)
{
    for (int i = 0; i < static_cast<int> (stepButtons.size()); ++i)
    {
        const auto& button = stepButtons[static_cast<size_t> (i)];
        if (button != nullptr && button->isVisible() && button->getBounds().contains (editorPosition))
        {
            if (kickProcessor.isStepOn (i) != stepPaintValue)
            {
                kickProcessor.setStepOn (i, stepPaintValue);
                refreshSteps();
            }
            return;
        }
    }
}

void FavKicksEditor::selectStep (int step)
{
    const int key = FavKicksProcessor::kStepKeyBase + step;
    lockKey = (lockKey == key) ? -1 : key;
    updateNoteLockEditing();
    refreshSteps();
}

void FavKicksEditor::updateLoopMode()
{
    auto& state = kickProcessor.getValueTreeState();
    loopKnobSynced = state.getRawParameterValue (ParamIds::loopSync)->load() > 0.5f;

    // Re-attach the loop knob to the parameter of the current mode.
    auto& knob = knobs[static_cast<size_t> (kLoopKnob)];
    attachKnob (kLoopKnob);
    if (knobsEditLocks)
    {
        knob.attachment.reset();   // P-LOCK editing: range and texts stay, the value comes from the lock
        knob.slider.setDoubleClickReturnValue (false, 0.0);
        refreshLockKnobs();
    }
    knob.slider.getProperties().set (kStepMarksProperty, loopKnobSynced);
    knob.slider.repaint();

    loopSyncButton.setColour (juce::TextButton::buttonColourId, loopKnobSynced ? Theme::displayText : juce::Colours::transparentBlack);
    loopSyncButton.setColour (juce::TextButton::textColourOffId, loopKnobSynced ? Theme::keyText : Theme::section);
}

void FavKicksEditor::setLoopSync (bool shouldSync)
{
    auto& state = kickProcessor.getValueTreeState();
    const double bpm = juce::jlimit (20.0, 400.0, static_cast<double> (kickProcessor.getCurrentTempo()));

    const auto setParam = [&state] (const char* id, float value)
    {
        if (auto* param = state.getParameter (id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (value));
            param->endChangeGesture();
        }
    };

    if (shouldSync)
    {
        // Free length -> nearest division (off stays off)
        const float lengthMs = state.getRawParameterValue (ParamIds::loopLength)->load();
        const bool isOff = lengthMs >= ParamIds::loopLengthOffMs - 0.05f;
        const int division = isOff ? LoopDivisions::getOffIndex() : LoopDivisions::findNearest (lengthMs, bpm);
        setParam (ParamIds::loopDivision, static_cast<float> (division));
    }
    else
    {
        // Division -> the same length in ms (off stays off)
        const int division = juce::roundToInt (state.getRawParameterValue (ParamIds::loopDivision)->load());
        const bool isOff = division >= LoopDivisions::getOffIndex();
        const float lengthMs = isOff ? ParamIds::loopLengthOffMs
                                     : juce::jlimit (5.0f, ParamIds::loopLengthOffMs - 1.0f,
                                                     static_cast<float> (LoopDivisions::getBeats (division) * 60000.0 / bpm));
        setParam (ParamIds::loopLength, lengthMs);
    }

    setParam (ParamIds::loopSync, shouldSync ? 1.0f : 0.0f);
    updateLoopMode();
}

void FavKicksEditor::layoutKnobGroups()
{
    const auto groupBounds = computeGroupBounds();

    for (size_t g = 0; g < groupBounds.size(); ++g)
    {
        const auto& group = kKnobGroups[g];
        auto area = groupBounds[g].reduced (kGroupPadding, 0);

        // MACHINE: selected P-LOCK note at the right of the title strip
        if (group.numSlots > 0 && group.slots[0] == 0)
        {
            resetButton.setBounds (groupBounds[g].getRight() - 10 - 52, groupBounds[g].getY() + 4, 52, kGroupTitleHeight - 4);
            lockNoteButton.setBounds (resetButton.getX() - 8 - 150, groupBounds[g].getY() + 4, 150, kGroupTitleHeight - 4);
        }

        // LOOP: sync button at the right of the title strip
        if (group.previewFirstKnob < 0 && group.numSlots > 0 && group.slots[0] == kLoopKnob)
            loopSyncButton.setBounds (groupBounds[g].getRight() - 10 - 46, groupBounds[g].getY() + 4, 46, kGroupTitleHeight - 4);

        area.removeFromTop (kGroupTitleHeight);
        area.removeFromBottom (4);

        if (group.preview == GroupPreview::envelopeScreen)
        {
            // Screen on the left half, the slots (faders) share the right half.
            envelopeScreenBounds = area.removeFromLeft (area.getWidth() / 2).reduced (4, 2);
            area.removeFromLeft (6);
        }

        const float slotWidth = static_cast<float> (area.getWidth()) / static_cast<float> (group.numSlots);
        for (int index = 0; index < group.numSlots; ++index)
        {
            const int slot = group.slots[static_cast<size_t> (index)];
            const auto slotArea = juce::Rectangle<int> (area.getX() + juce::roundToInt (slotWidth * static_cast<float> (index)), area.getY(),
                                                        juce::roundToInt (slotWidth), area.getHeight());

            if (slot == kKeyTrackSlot)
            {
                keyTrackingButton.setBounds (slotArea);
                continue;
            }

            auto knobArea = slotArea;
            auto& knob = knobs[static_cast<size_t> (slot)];
            knob.label.setBounds (knobArea.removeFromTop (kKnobLabelHeight));
            knob.slider.setBounds (knobArea);
        }
    }
}

void FavKicksEditor::drawGroupPanels (juce::Graphics& g)
{
    const auto groupBounds = computeGroupBounds();

    for (size_t i = 0; i < groupBounds.size(); ++i)
    {
        const auto& group = kKnobGroups[i];
        const auto panel = groupBounds[i].toFloat();

        // Recessed panel with a title strip, like the sections of a hardware front panel
        g.setColour (Theme::panel.darker (0.05f));
        g.fillRoundedRectangle (panel, 6.0f);
        g.setColour (Theme::rule);
        g.drawRoundedRectangle (panel.reduced (0.5f), 6.0f, 1.0f);

        auto title = panel.withHeight (static_cast<float> (kGroupTitleHeight)).reduced (10.0f, 0.0f).translated (0.0f, 2.0f);
        g.setColour (Theme::section);
        g.setFont (Theme::boldFont (14.0f));
        g.drawText (group.title, title, juce::Justification::centredLeft);

        if (group.preview == GroupPreview::envelope)
            drawEnvelopePreview (g, title.removeFromRight (58.0f).reduced (2.0f, 4.0f).translated (0.0f, 1.0f), group.previewFirstKnob);
        else if (group.preview == GroupPreview::envelopeScreen)
            drawEnvelopeScreen (g, envelopeScreenBounds.toFloat(), group.previewFirstKnob);
        else if (group.preview == GroupPreview::filterResponse)
            drawFilterPreview (g, title.removeFromRight (96.0f).reduced (2.0f, 2.0f).translated (0.0f, 1.0f), group.previewFirstKnob);
    }
}

void FavKicksEditor::drawFilterPreview (juce::Graphics& g, juce::Rectangle<float> area, int firstKnob) const
{
    // Frequency response on a log axis from 20 Hz to 20 kHz. The cutoff is the knob
    // position (filter envelope not included), so the drawing stays still while playing.
    const auto value = [this, firstKnob] (int offset)
    {
        return static_cast<float> (knobs[static_cast<size_t> (firstKnob + offset)].slider.getValue());
    };

    const int type = juce::roundToInt (value (0));
    const float cutoff = value (1);
    const float resonance = value (2);

    constexpr float minHz = 20.0f;
    constexpr float maxHz = 20000.0f;
    constexpr float topDb = 18.0f;
    constexpr float bottomDb = -30.0f;

    const auto dbToY = [&area] (float db)
    {
        const float clamped = juce::jlimit (bottomDb, topDb, db);
        return juce::jmap (clamped, bottomDb, topDb, area.getBottom(), area.getY());
    };

    juce::Path curve;
    const int numPoints = juce::jmax (2, juce::roundToInt (area.getWidth()));
    for (int i = 0; i < numPoints; ++i)
    {
        const float proportion = static_cast<float> (i) / static_cast<float> (numPoints - 1);
        const float freq = minHz * std::pow (maxHz / minHz, proportion);
        const float magnitude = MultiFilter::getMagnitude (type, cutoff, resonance, freq);
        const float db = 20.0f * std::log10 (std::max (magnitude, 1.0e-5f));
        const juce::Point<float> point (area.getX() + proportion * area.getWidth(), dbToY (db));

        if (i == 0)
            curve.startNewSubPath (point);
        else
            curve.lineTo (point);
    }

    g.setColour (Theme::section);
    g.strokePath (curve, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void FavKicksEditor::drawEnvelopePreview (juce::Graphics& g, juce::Rectangle<float> area, int firstKnob) const
{
    g.setColour (Theme::section);
    g.strokePath (createEnvelopePath (area, firstKnob),
                  juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void FavKicksEditor::drawEnvelopeScreen (juce::Graphics& g, juce::Rectangle<float> area, int firstKnob) const
{
    // Dark screen framed like the tempo display
    g.setColour (Theme::display);
    g.fillRoundedRectangle (area, 4.0f);
    g.setColour (Theme::headerSubText.withAlpha (0.5f));
    g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.0f);

    // Faint grid
    const auto inner = area.reduced (10.0f, 10.0f);
    g.setColour (Theme::displayText.withAlpha (0.08f));
    for (int i = 1; i < 4; ++i)
        g.fillRect (juce::Rectangle<float> (inner.getX(), inner.getY() + inner.getHeight() * static_cast<float> (i) / 4.0f, inner.getWidth(), 1.0f));
    for (int i = 1; i < 8; ++i)
        g.fillRect (juce::Rectangle<float> (inner.getX() + inner.getWidth() * static_cast<float> (i) / 8.0f, inner.getY(), 1.0f, inner.getHeight()));

    // Curve with a soft glow, in the display colour
    const auto path = createEnvelopePath (inner, firstKnob);
    g.setColour (Theme::displayText.withAlpha (0.2f));
    g.strokePath (path, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (Theme::displayText);
    g.strokePath (path, juce::PathStrokeType (1.75f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Path FavKicksEditor::createEnvelopePath (juce::Rectangle<float> area, int firstKnob) const
{
    // ADSR shape from the four controls on a fixed scale: each segment owns a share of
    // the width and fills it as its time goes up to the control's maximum, so changing
    // one time never rescales the others. The square root keeps short times readable.
    const auto value = [this, firstKnob] (int offset)
    {
        return static_cast<float> (knobs[static_cast<size_t> (firstKnob + offset)].slider.getValue());
    };
    const auto segmentShare = [this, firstKnob] (int offset)
    {
        const auto& slider = knobs[static_cast<size_t> (firstKnob + offset)].slider;
        const double proportion = (slider.getValue() - slider.getMinimum()) / std::max (slider.getMaximum() - slider.getMinimum(), 1.0e-6);
        return static_cast<float> (std::sqrt (juce::jlimit (0.0, 1.0, proportion)));
    };

    constexpr float attackShare = 0.2f;
    constexpr float decayShare = 0.3f;
    constexpr float holdShare = 0.15f;
    constexpr float releaseShare = 0.35f;

    const float scale = area.getWidth();
    const float attack = attackShare * segmentShare (0);
    const float decay = decayShare * segmentShare (1);
    const float sustain = juce::jlimit (0.0f, 1.0f, value (2));
    const float hold = holdShare;
    const float release = releaseShare * segmentShare (3);

    const float bottom = area.getBottom();
    const float top = area.getY();
    const float sustainY = bottom - sustain * area.getHeight();

    juce::Path shape;
    float x = area.getX();
    shape.startNewSubPath (x, bottom);
    x += attack * scale;   shape.lineTo (x, top);

    // Decay and release are exponential in the engine (-60 dB over the set time).
    constexpr int numCurvePoints = 24;
    const auto addExponential = [&] (float startX, float width, float fromLevel, float toLevel)
    {
        for (int i = 1; i <= numCurvePoints; ++i)
        {
            const float t = static_cast<float> (i) / static_cast<float> (numCurvePoints);
            const float level = toLevel + (fromLevel - toLevel) * (std::exp (-6.9078f * t) - 0.001f) / 0.999f;
            shape.lineTo (startX + t * width, bottom - level * area.getHeight());
        }
    };

    addExponential (x, decay * scale, 1.0f, sustain);
    x += decay * scale;
    x += hold * scale;     shape.lineTo (x, sustainY);
    addExponential (x, release * scale, sustain, 0.0f);

    return shape;
}
