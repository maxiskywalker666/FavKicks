#include "StepButton.h"

#include "Theme.h"

namespace
{
    constexpr float kLedSize = 8.0f;
    constexpr float kLedGlow = 3.0f;
    constexpr float kLedGap = 5.0f;
}

bool StepButton::State::operator!= (const State& other) const
{
    return on != other.on || playing != other.playing || selected != other.selected
        || locked != other.locked || inPattern != other.inPattern;
}

StepButton::StepButton (int stepNumber, juce::Colour keyColour)
    : number (stepNumber), colour (keyColour)
{
    setTooltip ("Step " + juce::String (number) + ": click or drag to turn on, right-click to turn off, Shift+click to edit its locks");
}

void StepButton::setState (const State& newState)
{
    if (newState != state)
    {
        state = newState;
        repaint();
    }
}

void StepButton::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    const float alpha = state.inPattern ? 1.0f : 0.35f;

    // LED: lit when the step plays a kick
    const auto ledArea = bounds.removeFromTop (kLedSize + kLedGlow).withTrimmedTop (kLedGlow);
    const auto led = juce::Rectangle<float> (kLedSize, kLedSize).withCentre (ledArea.getCentre());
    if (state.on)
    {
        g.setColour (Theme::ledOn.withAlpha (0.3f * alpha));
        g.fillEllipse (led.expanded (kLedGlow));
    }
    g.setColour ((state.on ? Theme::ledOn : Theme::ledOff).withMultipliedAlpha (alpha));
    g.fillEllipse (led);

    // Key, brightened under the playhead
    bounds.removeFromTop (kLedGap);
    const auto key = bounds.reduced (0.5f);
    auto fill = colour;
    if (state.playing)
        fill = fill.brighter (0.45f);
    else if (hovered)
        fill = fill.brighter (0.08f);

    g.setColour (fill.withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (key, 3.0f);
    // Selected (being edited): a dark frame, readable on every key colour
    g.setColour ((state.selected ? Theme::knobCap : Theme::keyEdge).withMultipliedAlpha (alpha));
    g.drawRoundedRectangle (state.selected ? key.reduced (1.0f) : key, 3.0f, state.selected ? 3.0f : 1.0f);

    // Step number, and a mark when the step has locks
    g.setColour (Theme::keyText.withMultipliedAlpha (alpha * 0.8f));
    g.setFont (Theme::labelFont (13.0f));
    g.drawText (juce::String (number), key.withTrimmedBottom (4.0f), juce::Justification::centred);

    if (state.locked)
    {
        // Locks: a dark bar under the number (orange would vanish on orange keys)
        g.setColour (Theme::knobCap.withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (key.withTop (key.getBottom() - 7.0f).reduced (6.0f, 2.0f), 1.5f);
    }
}

void StepButton::mouseDown (const juce::MouseEvent& e)
{
    painting = false;
    if (e.mods.isShiftDown() || e.mods.isAltDown())
    {
        if (onSelect != nullptr)
            onSelect();
        return;
    }

    painting = true;
    if (onPaintStart != nullptr)
        onPaintStart (! e.mods.isPopupMenu());
}

void StepButton::mouseDrag (const juce::MouseEvent& e)
{
    if (painting && onPaintDrag != nullptr && getParentComponent() != nullptr)
        onPaintDrag (e.getEventRelativeTo (getParentComponent()).getPosition());
}

void StepButton::mouseEnter (const juce::MouseEvent&)
{
    hovered = true;
    repaint();
}

void StepButton::mouseExit (const juce::MouseEvent&)
{
    hovered = false;
    repaint();
}
