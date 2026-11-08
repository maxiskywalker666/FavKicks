#include "OptionsButton.h"

#include "../UI/Theme.h"

namespace
{
    constexpr float kFontSize = 16.0f;
}

OptionsButton::OptionsButton()
    : juce::Button ("Options")
{
    setTriggeredOnMouseDown (true);
    setWantsKeyboardFocus (false);
}

int OptionsButton::getIdealWidth() const
{
    return juce::roundToInt (juce::TextLayout::getStringWidth (Theme::labelFont (kFontSize), "OPTIONS")) + 2;
}

void OptionsButton::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto colour = isButtonDown ? Theme::headerText.darker (0.2f)
                      : isMouseOverButton ? Theme::headerText
                                          : Theme::headerSubText;
    g.setColour (colour);
    g.setFont (Theme::labelFont (kFontSize));
    g.drawText ("OPTIONS", bounds, juce::Justification::centredLeft, false);
}
