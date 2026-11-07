#include "TempoSlider.h"

#include <cmath>

TempoSlider::TempoSlider()
{
    setSliderStyle (juce::Slider::LinearBarVertical);
    setSliderSnapsToMousePosition (false);
}

bool TempoSlider::isOverDecimals (float x)
{
    // Find where the decimal point is drawn: the value text is centred in the
    // slider's text box, using that label's font.
    juce::Font font (juce::FontOptions (14.0f));
    for (auto* child : getChildren())
        if (auto* label = dynamic_cast<juce::Label*> (child))
            font = label->getFont();

    const auto text = getTextFromValue (getValue());
    const auto integerPart = text.upToFirstOccurrenceOf (".", true, false);   // Includes the point
    const float textWidth = juce::TextLayout::getStringWidth (font, text);
    const float textStart = (static_cast<float> (getWidth()) - textWidth) * 0.5f;
    const float pointEnd = textStart + juce::TextLayout::getStringWidth (font, integerPart);

    return x >= pointEnd;
}

void TempoSlider::mouseDown (const juce::MouseEvent& e)
{
    // The base class starts the change gesture (and handles the text box).
    juce::Slider::mouseDown (e);

    editingDecimals = isOverDecimals (e.position.x);
    anchorValue = getValue();
    anchorY = e.position.y;
    anchorShift = e.mods.isShiftDown();
}

void TempoSlider::mouseDrag (const juce::MouseEvent& e)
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

    const double pixels = static_cast<double> (anchorY - e.position.y);   // Up = faster
    double newValue = anchorValue;

    if (editingDecimals)
    {
        const int pixelsPerStep = shift ? kFinePixelsPerHundredth : kPixelsPerHundredth;
        newValue += std::trunc (pixels / pixelsPerStep) * 0.01;
    }
    else
    {
        const int pixelsPerStep = shift ? kFinePixelsPerBpm : kPixelsPerBpm;
        newValue += std::trunc (pixels / pixelsPerStep);   // Whole BPM: decimals unchanged
    }

    newValue = std::round (juce::jlimit (getMinimum(), getMaximum(), newValue) * 100.0) / 100.0;
    if (! juce::approximatelyEqual (newValue, getValue()))
        setValue (newValue, juce::sendNotificationSync);
}
