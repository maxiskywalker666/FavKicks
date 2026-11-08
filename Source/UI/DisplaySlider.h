#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Small dark value display edited by dragging up or down: one step of the given
// size per pixelsPerStep pixels, slower with Shift. Double-click resets as usual.
class DisplaySlider : public juce::Slider
{
public:
    DisplaySlider (double stepSize, int pixelsPerStep);

    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;

    static constexpr int kShiftSlowdown = 4;

private:
    double step;
    int pixelsPerStep;
    bool anchorShift = false;
    double anchorValue = 0.0;   // Value when the drag (or the last Shift change) started
    float anchorY = 0.0f;
};
