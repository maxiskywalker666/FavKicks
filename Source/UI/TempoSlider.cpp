#include "TempoSlider.h"

TempoSlider::TempoSlider()
{
    setSliderStyle (juce::Slider::LinearBarVertical);
    setSliderSnapsToMousePosition (false);
}

void TempoSlider::mouseDown (const juce::MouseEvent& e)
{
    // The base class starts the change gesture (and handles the text box).
    juce::Slider::mouseDown (e);
    dragValue = getValue();
    lastDragY = e.position.y;
}

void TempoSlider::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEnabled())
        return;

    // Incremental, so pressing or releasing Shift during a drag never makes the value jump.
    const double step = e.mods.isShiftDown() ? kFineBpmPerPixel : kBpmPerPixel;
    dragValue = juce::jlimit (getMinimum(), getMaximum(), dragValue + static_cast<double> (lastDragY - e.position.y) * step);
    lastDragY = e.position.y;

    setValue (dragValue, juce::sendNotificationSync);
}
