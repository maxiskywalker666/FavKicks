#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Tempo display edited by dragging up or down over the digits:
//  - over the integer part: whole BPM steps, the decimals stay as they are
//  - over the decimals: 0.01 BPM steps
// Holding Shift makes both slower. Double-click still edits the value as text.
class TempoSlider : public juce::Slider
{
public:
    TempoSlider();

    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;

    static constexpr int kPixelsPerBpm = 8;            // Integer part
    static constexpr int kFinePixelsPerBpm = 24;       // Integer part with Shift
    static constexpr int kPixelsPerHundredth = 1;      // Decimals
    static constexpr int kFinePixelsPerHundredth = 4;  // Decimals with Shift

private:
    bool isOverDecimals (float x);

    bool editingDecimals = false;
    bool anchorShift = false;
    double anchorValue = 0.0;   // Value when the drag (or the last Shift change) started
    float anchorY = 0.0f;
};
