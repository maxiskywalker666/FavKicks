#include "DisplaySlider.h"

#include <cmath>

DisplaySlider::DisplaySlider (double stepSize, int pixels)
    : step (stepSize), pixelsPerStep (juce::jmax (1, pixels))
{
    setSliderStyle (juce::Slider::LinearBarVertical);
    setSliderSnapsToMousePosition (false);
}

void DisplaySlider::mouseDown (const juce::MouseEvent& e)
{
    // The base class starts the change gesture (and handles the text box).
    juce::Slider::mouseDown (e);

    anchorValue = getValue();
    anchorY = e.position.y;
    anchorShift = e.mods.isShiftDown();
}

void DisplaySlider::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEnabled())
        return;

    // Pressing or releasing Shift restarts from the current value, so nothing jumps.
    const bool shift = e.mods.isShiftDown();
    if (shift != anchorShift)
    {
        anchorValue = getValue();
        anchorY = e.position.y;
        anchorShift = shift;
    }

    const double pixels = static_cast<double> (anchorY - e.position.y);   // Up = more
    const int pixelsNeeded = pixelsPerStep * (shift ? kShiftSlowdown : 1);
    const double newValue = juce::jlimit (getMinimum(), getMaximum(), anchorValue + std::trunc (pixels / pixelsNeeded) * step);

    if (! juce::approximatelyEqual (newValue, getValue()))
        setValue (newValue, juce::sendNotificationSync);
}
