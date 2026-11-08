#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// "Options" in the standalone title strip: a small burger icon and the word, no
// background; brighter under the mouse.
class OptionsButton : public juce::Button
{
public:
    OptionsButton();

    void paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown) override;
    int getIdealWidth() const;
};
