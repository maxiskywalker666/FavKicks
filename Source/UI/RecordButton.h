#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

// Round red record button. Armed (toggle on), it lights up and blinks.
class RecordButton : public juce::Button
{
public:
    RecordButton();

    void paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown) override;
    void mouseDown (const juce::MouseEvent& e) override;

    // Called on right-click instead of a normal click, if set.
    std::function<void()> onPopupMenu;

    // Blink phase, driven by the editor's timer.
    void setBlinkOn (bool shouldBeOn);

private:
    bool blinkOn = true;
};
