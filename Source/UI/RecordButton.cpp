#include "RecordButton.h"

#include "Theme.h"

RecordButton::RecordButton()
    : juce::Button ("Record")
{
    setClickingTogglesState (true);
    setTooltip ("Record automation: knobs you move while the sequencer plays are recorded over the loop (right-click to clear)");
}

void RecordButton::setBlinkOn (bool shouldBeOn)
{
    if (blinkOn != shouldBeOn)
    {
        blinkOn = shouldBeOn;
        repaint();
    }
}

void RecordButton::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
{
    const auto bounds = getLocalBounds().toFloat();
    const float diameter = juce::jmin (bounds.getWidth(), bounds.getHeight()) - 8.0f;
    const auto dot = juce::Rectangle<float> (diameter, diameter).withCentre (bounds.getCentre());
    const bool armed = getToggleState();
    const bool lit = armed && blinkOn;

    // Ring like the other header buttons
    g.setColour (Theme::headerText.withAlpha (isMouseOverButton ? 0.9f : 0.6f));
    g.drawEllipse (dot.expanded (3.0f), 1.5f);

    if (lit)
    {
        g.setColour (Theme::ledOn.withAlpha (0.35f));
        g.fillEllipse (dot.expanded (2.0f));
    }

    auto fill = lit ? Theme::ledOn : Theme::ledOn.darker (armed ? 0.6f : 1.2f);
    if (isButtonDown)
        fill = fill.darker (0.2f);
    g.setColour (fill);
    g.fillEllipse (dot.reduced (3.0f));
}

void RecordButton::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && onPopupMenu != nullptr)
    {
        onPopupMenu();
        return;
    }

    juce::Button::mouseDown (e);
}
