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
    const bool secondary = secondaryLit && ! lit;
    const auto ledColour = lit ? Theme::ledOn : (secondary ? Theme::displayText : Theme::ledOff);

    if (showsLed && (lit || secondary))
    {
        g.setColour (ledColour.withAlpha (0.3f));
        g.fillEllipse (led.expanded (static_cast<float> (kLedGlow)));
    }
    if (showsLed)
    {
        g.setColour (ledColour);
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

    g.setFont (Theme::boldFont (textHeight));
    g.setColour (Theme::keyText.withMultipliedAlpha (alpha));
    g.drawText (getButtonText().toUpperCase(), key.reduced (modified ? 8.0f : 0.0f, 0.0f), juce::Justification::centred);

    // Modified: dark dot in the top right corner
    if (modified)
    {
        g.setColour (Theme::keyText.withMultipliedAlpha (alpha * 0.85f));
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ key.getRight() - 7.0f, key.getY() + 7.0f }));
    }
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

void ModelKeyButton::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (onDoubleClick != nullptr && ! e.mods.isPopupMenu())
        onDoubleClick();
}

void ModelKeyButton::setShowsLed (bool shouldShow)
{
    showsLed = shouldShow;
    repaint();
}

void ModelKeyButton::setSecondaryLit (bool isLit)
{
    if (secondaryLit == isLit)
        return;

    secondaryLit = isLit;
    repaint();
}

void ModelKeyButton::setModified (bool isModified)
{
    if (modified == isModified)
        return;

    modified = isModified;
    repaint();
}

void ModelKeyButton::setTextHeight (float newHeight)
{
    textHeight = newHeight;
    repaint();
}

int ModelKeyButton::getIdealWidth (int minimumWidth, int maximumWidth) const
{
    const auto textWidth = juce::TextLayout::getStringWidth (Theme::boldFont (textHeight), getButtonText().toUpperCase());
    return juce::jlimit (minimumWidth, maximumWidth, juce::roundToInt (textWidth) + 24 + 12);   // Room for the modified dot
}
