#include "OptionsButton.h"

#include "../UI/Theme.h"

namespace
{
    constexpr float kIconWidth = 12.0f;
    constexpr float kIconGap = 6.0f;
    constexpr float kFontSize = 13.0f;
}

OptionsButton::OptionsButton()
    : juce::Button ("Options")
{
    setTriggeredOnMouseDown (true);
    setWantsKeyboardFocus (false);
}

int OptionsButton::getIdealWidth() const
{
    return juce::roundToInt (kIconWidth + kIconGap + juce::TextLayout::getStringWidth (Theme::labelFont (kFontSize), "OPTIONS")) + 2;
}

void OptionsButton::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto colour = isButtonDown ? Theme::headerText.darker (0.2f)
                      : isMouseOverButton ? Theme::headerText
                                          : Theme::headerSubText;
    g.setColour (colour);

    // Burger: three short lines on the left of the word
    const float centreY = bounds.getCentreY();
    for (int i = -1; i <= 1; ++i)
        g.fillRoundedRectangle (juce::Rectangle<float> (bounds.getX(), centreY + static_cast<float> (i) * 4.0f - 0.75f, kIconWidth, 1.5f), 0.75f);

    g.setFont (Theme::labelFont (kFontSize));
    g.drawText ("OPTIONS", bounds.withTrimmedLeft (kIconWidth + kIconGap), juce::Justification::centredLeft, false);
}
