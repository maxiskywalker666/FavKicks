#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Set this component property to true on a filled TextButton to keep the regular font size.
inline constexpr const char* kCompactButtonProperty = "favkicksCompact";

// Set on a TextButton to draw its label at this font height (e.g. the small M square).
inline constexpr const char* kButtonFontHeightProperty = "favkicksButtonFontHeight";

// Set to true on a stepped rotary slider: radial marks at each step replace the scale dots.
inline constexpr const char* kStepMarksProperty = "favkicksStepMarks";

// Set to true on a display whose right side continues into another control (square corners).
inline constexpr const char* kJoinedRightProperty = "favkicksJoinedRight";

// Set to true on a knob or fader whose value is locked for the selected note (P-LOCK).
inline constexpr const char* kLockedProperty = "favkicksLocked";

// Automation: true when the control has recorded automation, and the automated value
// under the playhead as a proportion of the range (-1 when none).
inline constexpr const char* kAutomatedProperty = "favkicksAutomated";
inline constexpr const char* kAutoValueProperty = "favkicksAutoValue";

// Set to true on the header volume knob: small machined knob with a knurled skirt, drawn on the dark header.
inline constexpr const char* kHeaderKnobProperty = "favkicksHeaderKnob";

// Draws knobs, buttons and toggles in the vintage "Silver" style.
class FavKicksLookAndFeel : public juce::LookAndFeel_V4
{
public:
    FavKicksLookAndFeel();

    // Scroll bars: a slim groove with a rounded thumb
    void drawScrollbar (juce::Graphics& g, juce::ScrollBar& scrollbar, int x, int y, int width, int height,
                        bool isScrollbarVertical, int thumbStartPosition, int thumbSize,
                        bool isMouseOver, bool isMouseDown) override;

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider& slider) override;

    juce::Label* createSliderTextBox (juce::Slider& slider) override;

    // LinearBarVertical sliders are drawn as a small LED-style display (the BPM field),
    // LinearHorizontal sliders as a mixer-style fader.
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle style, juce::Slider& slider) override;

    void drawHeaderKnob (juce::Graphics& g, juce::Rectangle<float> bounds, float sliderPos,
                         float rotaryStartAngle, float rotaryEndAngle, juce::Slider& slider);
    void drawFader (juce::Graphics& g, juce::Rectangle<float> bounds, float sliderPos, juce::Slider& slider);
    void drawVerticalFader (juce::Graphics& g, juce::Rectangle<float> bounds, float sliderPos, juce::Slider& slider);

    // Text buttons: a transparent buttonColourId draws an outlined button,
    // any other colour draws a filled one.
    void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& backgroundColour,
                               bool isMouseOverButton, bool isButtonDown) override;
    void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                         bool isMouseOverButton, bool isButtonDown) override;

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                           bool isMouseOverButton, bool isButtonDown) override;

    juce::Font getComboBoxFont (juce::ComboBox& box) override;

    // Context menus: dark panel like the header, red highlight
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override;
    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area,
                            bool isSeparator, bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                            const juce::String& text, const juce::String& shortcutKeyText,
                            const juce::Drawable* icon, const juce::Colour* textColour) override;
    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area,
                                     const juce::String& sectionName) override;

    // Dialogs: dark panel with the red stripe, condensed title
    void drawAlertBox (juce::Graphics& g, juce::AlertWindow& alert,
                       const juce::Rectangle<int>& textArea, juce::TextLayout& textLayout) override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;
    int getAlertWindowButtonHeight() override;

    // Styles a dialog created by the editor: its text field, and its buttons
    // (the one named primaryButtonText filled red, the others outlined).
    void styleDialog (juce::AlertWindow& alert, const juce::String& primaryButtonText);
};
