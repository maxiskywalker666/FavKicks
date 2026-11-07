#include "ModelKeyButton.h"

#include "Theme.h"

ModelKeyButton::ModelKeyButton (const juce::String& name, juce::Colour colour)
    : juce::Button (name), keyColour (colour)
{
    setClickingTogglesState (false);
}

void ModelKeyButton::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
{
    auto bounds = getLocalBounds().toFloat();

    // LED
    // The LED sits kLedGlow below the top edge so its halo is not clipped.
    const auto ledArea = bounds.removeFromTop (static_cast<float> (kLedSize + kLedGlow)).withTrimmedTop (static_cast<float> (kLedGlow));
    const auto led = juce::Rectangle<float> (static_cast<float> (kLedSize), static_cast<float> (kLedSize))
                         .withCentre (ledArea.getCentre());
    const bool lit = getToggleState();

    if (! showsLed)
    {
        // No LED: nothing to draw above the key
    }
    else if (lit)
    {
        g.setColour (Theme::ledOn.withAlpha (0.3f));
        g.fillEllipse (led.expanded (static_cast<float> (kLedGlow)));
    }
    if (showsLed)
    {
        g.setColour (lit ? Theme::ledOn : Theme::ledOff);
        g.fillEllipse (led);
    }

    // Key
    bounds.removeFromTop (static_cast<float> (kLedGap));
    const auto key = bounds.reduced (0.5f);

    auto fill = keyColour;
    if (isButtonDown)
        fill = fill.darker (0.2f);
    else if (isMouseOverButton)
        fill = fill.brighter (0.08f);

    const float alpha = isEnabled() ? 1.0f : 0.4f;
    g.setColour (fill.withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (key, 4.0f);
    g.setColour (Theme::keyEdge.withMultipliedAlpha (alpha));
    g.drawRoundedRectangle (key, 4.0f, 1.0f);

    g.setFont (Theme::boldFont (19.0f));
    g.setColour (Theme::keyText.withMultipliedAlpha (alpha));
    g.drawText (getButtonText().toUpperCase(), key, juce::Justification::centred);
}

void ModelKeyButton::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && onPopupMenu != nullptr)
    {
        onPopupMenu();
        return;
    }

    juce::Button::mouseDown (e);
}

void ModelKeyButton::setShowsLed (bool shouldShow)
{
    showsLed = shouldShow;
    repaint();
}

int ModelKeyButton::getIdealWidth (int minimumWidth, int maximumWidth) const
{
    const auto textWidth = juce::TextLayout::getStringWidth (Theme::boldFont (19.0f), getButtonText().toUpperCase());
    return juce::jlimit (minimumWidth, maximumWidth, juce::roundToInt (textWidth) + 24);
}
