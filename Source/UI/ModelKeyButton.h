#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

// Drum-machine style key with an LED above it. The LED lights when the toggle state is on.
class ModelKeyButton : public juce::Button
{
public:
    ModelKeyButton (const juce::String& name, juce::Colour keyColour);

    void paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;

    // Called on right-click (or ctrl-click) instead of a normal click, if set.
    std::function<void()> onPopupMenu;

    // Called on a double-click (after the click of its first press), if set.
    std::function<void()> onDoubleClick;

    // Keys without LED (the "+ save" key) keep the LED space empty to stay aligned.
    void setShowsLed (bool shouldShow);

    // Second LED state, in orange: the kick a pattern's recorded change plays now.
    void setSecondaryLit (bool isLit);

    // Unsaved changes: a small dot in the key's corner.
    void setModified (bool isModified);

    // Text size of the key (smaller for the pattern keys).
    void setTextHeight (float newHeight);

    // Width that fits the key's text (at least the standard key width).
    int getIdealWidth (int minimumWidth, int maximumWidth) const;

    static constexpr int kLedSize = 10;
    static constexpr int kLedGlow = 3;   // Halo around a lit LED, kept inside the button
    static constexpr int kLedGap = 6;

private:
    juce::Colour keyColour;
    bool showsLed = true;
    bool modified = false;
    bool secondaryLit = false;
    float textHeight = 19.0f;
};
