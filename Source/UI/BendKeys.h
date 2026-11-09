#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

// Pitch bend keys stuck to the right of the tempo display, as one block with it:
// "+" on top, "-" below. Held to bend; the key lights while its bend is on.
class BendKeys : public juce::Component,
                 public juce::SettableTooltipClient
{
public:
    BendKeys();

    // Placed this many pixels under the tempo display's right edge, which draws the shared line.
    static constexpr int kDisplayOverlap = 2;

    std::function<void (int direction)> onBendChange;   // +1, -1, or 0 when released

    // Lights the key of the bend in progress (from the mouse, the arrow keys or MIDI).
    void setLitDirection (int direction);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseEnter (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;

private:
    int directionAt (juce::Point<float> position) const;

    int pressedDirection = 0;
    int litDirection = 0;
    bool hovered = false;
};
