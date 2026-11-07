#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Tempo display that changes slowly when dragged: 0.05 BPM per pixel, or 0.01 BPM
// per pixel while Shift is held. Dragging up raises the tempo. Double-click still
// edits the value as text.
class TempoSlider : public juce::Slider
{
public:
    TempoSlider();

    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;

    static constexpr double kBpmPerPixel = 0.05;
    static constexpr double kFineBpmPerPixel = 0.01;

private:
    double dragValue = 0.0;   // Unrounded value accumulated during a drag
    float lastDragY = 0.0f;
};
