#include "FavKicksLookAndFeel.h"

#include "Theme.h"

namespace
{
    constexpr int kNumTicks = 11;
}

FavKicksLookAndFeel::FavKicksLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, Theme::value);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, Theme::accent.withAlpha (0.4f));
    setColour (juce::Label::textColourId, Theme::label);
    setColour (juce::TextEditor::textColourId, Theme::value);
    setColour (juce::TextEditor::highlightColourId, Theme::accent.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId, Theme::accent);
    setColour (juce::PopupMenu::backgroundColourId, Theme::header);
    setColour (juce::PopupMenu::textColourId, Theme::headerText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Theme::accent);
    setColour (juce::PopupMenu::highlightedTextColourId, Theme::accentText);
    setColour (juce::PopupMenu::headerTextColourId, Theme::headerSubText);

    setColour (juce::AlertWindow::backgroundColourId, Theme::header);
    setColour (juce::AlertWindow::textColourId, Theme::headerText);
    setColour (juce::AlertWindow::outlineColourId, Theme::headerSubText);
}

void FavKicksLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height,
                                         bool isScrollbarVertical, int thumbStartPosition, int thumbSize,
                                         bool isMouseOver, bool isMouseDown)
{
    const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
    const float thickness = (isScrollbarVertical ? area.getWidth() : area.getHeight());

    // Groove: a thin recessed line, like the panel rules
    const auto groove = isScrollbarVertical ? area.withSizeKeepingCentre (4.0f, area.getHeight())
                                            : area.withSizeKeepingCentre (area.getWidth(), 4.0f);
    g.setColour (Theme::rule);
    g.fillRoundedRectangle (groove, 2.0f);

    if (thumbSize <= 0)
        return;

    // Thumb: a rounded pill, darker while hovered or dragged
    const float barThickness = juce::jmin (thickness, isMouseOver || isMouseDown ? 8.0f : 6.0f);
    const auto thumb = isScrollbarVertical
        ? juce::Rectangle<float> (area.getCentreX() - barThickness * 0.5f, static_cast<float> (thumbStartPosition), barThickness, static_cast<float> (thumbSize))
        : juce::Rectangle<float> (static_cast<float> (thumbStartPosition), area.getCentreY() - barThickness * 0.5f, static_cast<float> (thumbSize), barThickness);

    g.setColour (isMouseDown ? Theme::knobCap : (isMouseOver ? Theme::section : Theme::section.withAlpha (0.7f)));
    g.fillRoundedRectangle (thumb.reduced (1.0f, 0.0f), barThickness * 0.5f);
}

void FavKicksLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                                           juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    if (static_cast<bool> (slider.getProperties()[kHeaderKnobProperty]))
    {
        drawHeaderKnob (g, bounds, sliderPos, rotaryStartAngle, rotaryEndAngle, slider);
        return;
    }

    const float diameter = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();

    // Scale printed on the panel: dots, or a radial mark per step on stepped knobs
    const float tickRadius = diameter * 0.5f - 2.0f;
    const double interval = slider.getInterval();
    const int numSteps = interval > 0.0 ? juce::roundToInt ((slider.getMaximum() - slider.getMinimum()) / interval) + 1 : 0;
    const bool stepMarks = static_cast<bool> (slider.getProperties()[kStepMarksProperty]) && numSteps >= 2 && numSteps <= 32;

    if (stepMarks)
    {
        g.setColour (Theme::label);
        for (int i = 0; i < numSteps; ++i)
        {
            const float t = static_cast<float> (i) / static_cast<float> (numSteps - 1);
            const float angle = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
            const auto inner = centre.getPointOnCircumference (tickRadius - 4.0f, angle);
            const auto outer = centre.getPointOnCircumference (tickRadius + 1.5f, angle);
            g.drawLine ({ inner, outer }, 2.0f);
        }
    }
    else
    {
        g.setColour (Theme::knobTick);
        for (int i = 0; i < kNumTicks; ++i)
        {
            const float t = static_cast<float> (i) / static_cast<float> (kNumTicks - 1);
            const float angle = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
            const auto tick = centre.getPointOnCircumference (tickRadius, angle);
            g.fillEllipse (tick.x - 1.5f, tick.y - 1.5f, 3.0f, 3.0f);
        }
    }

    // Skirt and cap
    const float skirtDiameter = diameter - 12.0f;
    const float capDiameter = skirtDiameter - 14.0f;

    g.setColour (Theme::knobSkirt);
    g.fillEllipse (juce::Rectangle<float> (skirtDiameter, skirtDiameter).withCentre (centre));

    // P-LOCK: ring around the skirt when the value is locked for the selected note.
    // Automation: a thin red ring, and a red dot on the scale at the automated value.
    if (static_cast<bool> (slider.getProperties()[kLockedProperty]))
    {
        g.setColour (Theme::displayText);
        g.drawEllipse (juce::Rectangle<float> (skirtDiameter, skirtDiameter).withCentre (centre).reduced (1.0f), 2.5f);
    }
    else if (static_cast<bool> (slider.getProperties()[kAutomatedProperty]))
    {
        g.setColour (Theme::ledOn);
        g.drawEllipse (juce::Rectangle<float> (skirtDiameter, skirtDiameter).withCentre (centre).reduced (1.0f), 1.5f);
    }

    const double autoValue = slider.getProperties().getWithDefault (kAutoValueProperty, -1.0);
    if (autoValue >= 0.0)
    {
        const float angle = rotaryStartAngle + static_cast<float> (autoValue) * (rotaryEndAngle - rotaryStartAngle);
        const auto mark = centre.getPointOnCircumference (diameter * 0.5f - 2.0f, angle);
        g.setColour (Theme::ledOn);
        g.fillEllipse (mark.x - 3.0f, mark.y - 3.0f, 6.0f, 6.0f);
    }

    g.setColour (Theme::knobCap);
    g.fillEllipse (juce::Rectangle<float> (capDiameter, capDiameter).withCentre (centre));

    // Pointer
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    const float pointerLength = capDiameter * 0.5f - 5.0f;
    juce::Path pointer;
    pointer.addRoundedRectangle (-2.0f, -capDiameter * 0.5f + 4.0f, 4.0f, pointerLength - 4.0f, 2.0f);

    g.setColour (Theme::knobPointer);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre));
}

void FavKicksLookAndFeel::drawHeaderKnob (juce::Graphics& g, juce::Rectangle<float> bounds, float sliderPos,
                                         float rotaryStartAngle, float rotaryEndAngle, juce::Slider& slider)
{
    const float diameter = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const auto angleAt = [rotaryStartAngle, rotaryEndAngle] (float proportion)
    {
        return rotaryStartAngle + proportion * (rotaryEndAngle - rotaryStartAngle);
    };

    // Printed scale: fine ticks, longer every quarter and at both ends
    const float scaleRadius = diameter * 0.5f - 0.5f;
    constexpr int numTicks = 21;
    for (int i = 0; i < numTicks; ++i)
    {
        const float angle = angleAt (static_cast<float> (i) / static_cast<float> (numTicks - 1));
        const bool major = i % 5 == 0;
        const float length = major ? 4.0f : 2.5f;
        g.setColour (Theme::headerSubText.withAlpha (major ? 0.9f : 0.45f));
        g.drawLine ({ centre.getPointOnCircumference (scaleRadius - length, angle),
                      centre.getPointOnCircumference (scaleRadius, angle) }, major ? 1.2f : 0.8f);
    }

    // Unity mark (0 dB) in red, when the range has one
    if (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0)
    {
        const float angle = angleAt (static_cast<float> (slider.valueToProportionOfLength (0.0)));
        g.setColour (Theme::accent);
        g.drawLine ({ centre.getPointOnCircumference (scaleRadius - 5.0f, angle),
                      centre.getPointOnCircumference (scaleRadius + 0.5f, angle) }, 1.8f);
    }

    const float angle = angleAt (sliderPos);
    const float skirtDiameter = diameter - 14.0f;
    const float capDiameter = skirtDiameter - 9.0f;
    const auto skirt = juce::Rectangle<float> (skirtDiameter, skirtDiameter).withCentre (centre);
    const auto cap = juce::Rectangle<float> (capDiameter, capDiameter).withCentre (centre);

    // Soft drop shadow under the knob
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (skirt.translated (0.0f, 1.5f).expanded (1.0f));

    // Knurled skirt: dark body with fine ridges that turn with the knob
    g.setColour (juce::Colour (0xff383734));
    g.fillEllipse (skirt);
    constexpr int numRidges = 40;
    g.setColour (juce::Colour (0xff5c5a54));
    for (int i = 0; i < numRidges; ++i)
    {
        const float ridgeAngle = angle + static_cast<float> (i) * juce::MathConstants<float>::twoPi / static_cast<float> (numRidges);
        g.drawLine ({ centre.getPointOnCircumference (capDiameter * 0.5f + 0.5f, ridgeAngle),
                      centre.getPointOnCircumference (skirtDiameter * 0.5f - 0.5f, ridgeAngle) }, 0.8f);
    }

    // Light from above on the skirt's rim
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.25f), centre.x, skirt.getY(),
                                             juce::Colours::white.withAlpha (0.0f), centre.x, skirt.getBottom(), false));
    g.drawEllipse (skirt.reduced (0.5f), 1.0f);

    // Machined aluminium cap, lit from the top left, with faint turning rings
    juce::ColourGradient metal (juce::Colour (0xfff3f0e8), cap.getX(), cap.getY(),
                                juce::Colour (0xff8a867d), cap.getRight(), cap.getBottom(), false);
    metal.addColour (0.55, juce::Colour (0xffc4c0b6));
    g.setGradientFill (metal);
    g.fillEllipse (cap);

    g.setColour (juce::Colours::white.withAlpha (0.12f));
    for (float ring = capDiameter - 4.0f; ring > 4.0f; ring -= 3.0f)
        g.drawEllipse (juce::Rectangle<float> (ring, ring).withCentre (centre), 0.5f);

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.drawEllipse (cap, 0.8f);

    // Indicator: engraved dark line on the cap, continued as a light line across the skirt
    g.setColour (Theme::knobCap);
    g.drawLine ({ centre.getPointOnCircumference (capDiameter * 0.15f, angle),
                  centre.getPointOnCircumference (capDiameter * 0.5f - 1.0f, angle) }, 1.8f);
    g.setColour (Theme::knobPointer);
    g.drawLine ({ centre.getPointOnCircumference (capDiameter * 0.5f + 0.5f, angle),
                  centre.getPointOnCircumference (skirtDiameter * 0.5f + 1.5f, angle) }, 1.8f);
}

juce::Label* FavKicksLookAndFeel::createSliderTextBox (juce::Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox (slider);
    const bool isDisplay = slider.getSliderStyle() == juce::Slider::LinearBarVertical;
    label->setFont (Theme::monoFont (isDisplay ? 18.0f : 14.0f));
    label->setColour (juce::Label::textColourId, isDisplay ? Theme::displayText : Theme::value);
    label->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    label->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    return label;
}

void FavKicksLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float minSliderPos, float maxSliderPos,
                                           juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style == juce::Slider::LinearHorizontal)
    {
        drawFader (g, juce::Rectangle<int> (x, y, width, height).toFloat(), sliderPos, slider);
        return;
    }

    if (style == juce::Slider::LinearVertical)
    {
        drawVerticalFader (g, juce::Rectangle<int> (x, y, width, height).toFloat(), sliderPos, slider);
        return;
    }

    if (style != juce::Slider::LinearBarVertical)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
        return;
    }

    // Display only: the value text is drawn by the slider's text box on top.
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (0.5f);
    const bool joinedRight = static_cast<bool> (slider.getProperties()[kJoinedRightProperty]);
    juce::Path body;
    body.addRoundedRectangle (bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(), 4.0f, 4.0f,
                              true, ! joinedRight, true, ! joinedRight);
    g.setColour (Theme::display);
    g.fillPath (body);
    g.setColour (Theme::headerSubText.withAlpha (slider.isMouseOverOrDragging() ? 0.9f : 0.5f));
    g.strokePath (body, juce::PathStrokeType (1.0f));
}

void FavKicksLookAndFeel::drawFader (juce::Graphics& g, juce::Rectangle<float> bounds, float sliderPos, juce::Slider& slider)
{
    // Groove with a centre mark
    const float centreY = bounds.getCentreY();
    const auto groove = juce::Rectangle<float> (bounds.getX(), centreY - 2.0f, bounds.getWidth(), 4.0f);
    g.setColour (static_cast<bool> (slider.getProperties()[kAutomatedProperty]) ? Theme::ledOn.darker (0.3f) : Theme::display);
    g.fillRoundedRectangle (groove, 2.0f);

    g.setColour (Theme::headerSubText.withAlpha (0.6f));
    g.fillRect (juce::Rectangle<float> (1.0f, 10.0f).withCentre ({ bounds.getCentreX(), centreY }));

    // Automated value under the playhead
    const double autoValue = slider.getProperties().getWithDefault (kAutoValueProperty, -1.0);
    if (autoValue >= 0.0)
    {
        const float x = bounds.getX() + static_cast<float> (autoValue) * bounds.getWidth();
        g.setColour (Theme::ledOn);
        g.fillRect (juce::Rectangle<float> (3.0f, 14.0f).withCentre ({ x, centreY }));
    }

    // Cap: cream block with a dark index line
    const float capWidth = 14.0f;
    const float capHeight = juce::jmin (bounds.getHeight(), 24.0f);
    const auto cap = juce::Rectangle<float> (capWidth, capHeight).withCentre ({ sliderPos, centreY });

    // P-LOCK: an orange cap when the value is locked for the selected note
    const auto capColour = static_cast<bool> (slider.getProperties()[kLockedProperty]) ? Theme::displayText : Theme::keyCream;
    g.setColour (slider.isMouseButtonDown() ? capColour.darker (0.15f) : capColour);
    g.fillRoundedRectangle (cap, 2.0f);
    g.setColour (Theme::knobCap);
    g.fillRect (juce::Rectangle<float> (2.0f, capHeight - 6.0f).withCentre (cap.getCentre()));
}

void FavKicksLookAndFeel::drawVerticalFader (juce::Graphics& g, juce::Rectangle<float> bounds, float sliderPos, juce::Slider& slider)
{
    // Scale ticks on both sides of the groove, like a mixer channel
    const float centreX = bounds.getCentreX();
    g.setColour (Theme::knobTick);
    constexpr int numTicks = 11;
    for (int i = 0; i < numTicks; ++i)
    {
        const float y = juce::jmap (static_cast<float> (i), 0.0f, static_cast<float> (numTicks - 1), bounds.getY(), bounds.getBottom());
        const float tickWidth = (i % 5 == 0) ? 7.0f : 4.0f;
        g.fillRect (juce::Rectangle<float> (centreX - 6.0f - tickWidth, y - 0.5f, tickWidth, 1.0f));
        g.fillRect (juce::Rectangle<float> (centreX + 6.0f, y - 0.5f, tickWidth, 1.0f));
    }

    // Groove (red when automated)
    const auto groove = juce::Rectangle<float> (centreX - 2.0f, bounds.getY() - 4.0f, 4.0f, bounds.getHeight() + 8.0f);
    g.setColour (static_cast<bool> (slider.getProperties()[kAutomatedProperty]) ? Theme::ledOn.darker (0.3f) : Theme::display);
    g.fillRoundedRectangle (groove, 2.0f);

    // Automated value under the playhead: red marks on both sides
    const double autoValue = slider.getProperties().getWithDefault (kAutoValueProperty, -1.0);
    if (autoValue >= 0.0)
    {
        const float y = bounds.getBottom() - static_cast<float> (autoValue) * bounds.getHeight();
        g.setColour (Theme::ledOn);
        g.fillRect (juce::Rectangle<float> (centreX - 14.0f, y - 1.5f, 6.0f, 3.0f));
        g.fillRect (juce::Rectangle<float> (centreX + 8.0f, y - 1.5f, 6.0f, 3.0f));
    }

    // Cap: cream block with a dark index line, centred on the value
    const float capWidth = juce::jmin (bounds.getWidth(), 26.0f);
    const float capHeight = 12.0f;
    const auto cap = juce::Rectangle<float> (capWidth, capHeight).withCentre ({ centreX, sliderPos });

    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillRoundedRectangle (cap.translated (0.0f, 1.5f), 2.0f);
    // P-LOCK: an orange cap when the value is locked for the selected note
    const bool locked = static_cast<bool> (slider.getProperties()[kLockedProperty]);
    const auto capColour = locked ? Theme::displayText : Theme::keyCream;
    g.setColour (slider.isMouseButtonDown() ? capColour.darker (0.15f) : capColour);
    g.fillRoundedRectangle (cap, 2.0f);
    g.setColour (Theme::knobCap);
    g.fillRect (juce::Rectangle<float> (capWidth - 6.0f, 2.0f).withCentre (cap.getCentre()));
}

void FavKicksLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                               const juce::Colour& backgroundColour,
                                               bool isMouseOverButton, bool isButtonDown)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const float cornerSize = 4.0f;

    if (backgroundColour.isTransparent())
    {
        // Outlined button
        const auto outline = button.findColour (juce::TextButton::textColourOffId);
        if (isButtonDown || isMouseOverButton)
        {
            g.setColour (outline.withAlpha (isButtonDown ? 0.25f : 0.12f));
            g.fillRoundedRectangle (bounds, cornerSize);
        }
        g.setColour (outline.withAlpha (0.8f));
        g.drawRoundedRectangle (bounds, cornerSize, 1.0f);
        return;
    }

    auto fill = backgroundColour;
    if (isButtonDown)
        fill = fill.darker (0.25f);
    else if (isMouseOverButton)
        fill = fill.brighter (0.1f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, cornerSize);
}

void FavKicksLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    // Filled buttons (HIT) use a larger bold font, except compact ones such as tab chips.
    const bool filled = ! button.findColour (juce::TextButton::buttonColourId).isTransparent();
    const bool compact = button.getProperties()[kCompactButtonProperty];
    const bool large = filled && ! compact;

    const float fontHeight = static_cast<float> (button.getProperties().getWithDefault (kButtonFontHeightProperty, 0.0));
    if (fontHeight > 0.0f)
        g.setFont (Theme::labelFont (fontHeight));
    else
        g.setFont (large ? Theme::boldFont (20.0f) : Theme::labelFont (16.0f));
    g.setColour (button.findColour (juce::TextButton::textColourOffId));
    g.drawText (button.getButtonText().toUpperCase(), button.getLocalBounds(), juce::Justification::centred);
}

void FavKicksLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool isMouseOverButton, bool)
{
    const auto bounds = button.getLocalBounds().toFloat();

    if (bounds.getHeight() >= 48.0f)
    {
        // Tall toggle (in a knob row): title on top like the knob labels, larger box below.
        // Same layout as a knob slot: label strip, control, value strip at the bottom.
        const auto titleArea = bounds.withHeight (16.0f);
        const auto valueArea = bounds.withTop (bounds.getBottom() - 18.0f);
        g.setFont (Theme::labelFont (15.0f));
        g.setColour (Theme::label);
        g.drawText (button.getButtonText().toUpperCase(), titleArea, juce::Justification::centred);

        const float bigBox = 28.0f;
        const auto box = juce::Rectangle<float> (bigBox, bigBox).withCentre ({ bounds.getCentreX(), (titleArea.getBottom() + valueArea.getY()) * 0.5f });
        g.setColour (Theme::knobCap);
        g.drawRoundedRectangle (box, 4.0f, isMouseOverButton ? 2.5f : 2.0f);
        if (button.getToggleState())
        {
            g.setColour (Theme::accent);
            g.fillRoundedRectangle (box.reduced (6.0f), 2.0f);
        }

        g.setFont (Theme::monoFont (14.0f));
        g.setColour (Theme::value);
        g.drawText (button.getToggleState() ? "on" : "off", valueArea,
                    juce::Justification::centred);
        return;
    }

    const float boxSize = 18.0f;
    const auto box = juce::Rectangle<float> (boxSize, boxSize).withCentre ({ bounds.getX() + boxSize * 0.5f + 1.0f,
                                                                             bounds.getCentreY() });

    g.setColour (Theme::knobCap);
    g.drawRoundedRectangle (box, 3.0f, isMouseOverButton ? 2.0f : 1.5f);

    if (button.getToggleState())
    {
        g.setColour (Theme::accent);
        g.fillRoundedRectangle (box.reduced (4.0f), 2.0f);
    }

    g.setFont (Theme::labelFont (16.0f));
    g.setColour (Theme::label);
    g.drawText (button.getButtonText().toUpperCase(),
                bounds.withTrimmedLeft (boxSize + 8.0f), juce::Justification::centredLeft);
}

juce::Font FavKicksLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return Theme::labelFont (16.0f);
}

juce::Font FavKicksLookAndFeel::getPopupMenuFont()
{
    return Theme::labelFont (17.0f);
}

void FavKicksLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    const auto bounds = juce::Rectangle<int> (width, height).toFloat();
    g.fillAll (Theme::header);
    g.setColour (Theme::accent);
    g.fillRect (bounds.withHeight (3.0f));
    g.setColour (Theme::headerSubText.withAlpha (0.5f));
    g.drawRect (bounds, 1.0f);
}

void FavKicksLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area,
                                            bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
                                            bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText,
                                            const juce::Drawable* icon, const juce::Colour* textColour)
{
    juce::ignoreUnused (hasSubMenu, icon);

    if (isSeparator)
    {
        g.setColour (Theme::headerSubText.withAlpha (0.3f));
        g.fillRect (area.reduced (10, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }

    auto r = area.reduced (4, 1);
    if (isHighlighted && isActive)
    {
        g.setColour (Theme::accent);
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
    }

    auto colour = textColour != nullptr ? *textColour : Theme::headerText;
    if (isHighlighted && isActive)
        colour = Theme::accentText;
    if (! isActive)
        colour = colour.withAlpha (0.4f);

    g.setColour (colour);
    g.setFont (getPopupMenuFont());

    r.removeFromLeft (10);
    if (isTicked)
        g.drawText (juce::String::fromUTF8 ("\xe2\x80\xa2"), r.removeFromLeft (14), juce::Justification::centredLeft);

    g.drawText (text.toUpperCase(), r, juce::Justification::centredLeft);

    if (shortcutKeyText.isNotEmpty())
    {
        g.setFont (Theme::monoFont (13.0f));
        g.drawText (shortcutKeyText, r.reduced (8, 0), juce::Justification::centredRight);
    }
}

void FavKicksLookAndFeel::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area,
                                                     const juce::String& sectionName)
{
    g.setColour (Theme::headerSubText);
    g.setFont (Theme::monoFont (13.0f));
    g.drawText (sectionName, area.reduced (14, 0).withTrimmedTop (4), juce::Justification::centredLeft);
}

void FavKicksLookAndFeel::drawAlertBox (juce::Graphics& g, juce::AlertWindow& alert,
                                       const juce::Rectangle<int>& textArea, juce::TextLayout& textLayout)
{
    const auto bounds = alert.getLocalBounds().toFloat();
    g.fillAll (Theme::header);

    // Same red stripe as under the plugin header
    g.setColour (Theme::accent);
    g.fillRect (bounds.withHeight (6.0f));

    g.setColour (Theme::headerSubText.withAlpha (0.5f));
    g.drawRect (bounds, 1.0f);

    textLayout.draw (g, textArea.toFloat().translated (0.0f, 6.0f));
}

juce::Font FavKicksLookAndFeel::getAlertWindowTitleFont()
{
    return Theme::boldFont (26.0f);
}

juce::Font FavKicksLookAndFeel::getAlertWindowMessageFont()
{
    return Theme::monoFont (14.0f);
}

juce::Font FavKicksLookAndFeel::getAlertWindowFont()
{
    return Theme::monoFont (15.0f);
}

int FavKicksLookAndFeel::getAlertWindowButtonHeight()
{
    return 34;
}

void FavKicksLookAndFeel::styleDialog (juce::AlertWindow& alert, const juce::String& primaryButtonText)
{
    alert.setLookAndFeel (this);

    for (auto* child : alert.getChildren())
    {
        if (auto* editor = dynamic_cast<juce::TextEditor*> (child))
        {
            editor->setColour (juce::TextEditor::backgroundColourId, Theme::display);
            editor->setColour (juce::TextEditor::textColourId, Theme::displayText);
            editor->setColour (juce::TextEditor::outlineColourId, Theme::headerSubText.withAlpha (0.6f));
            editor->setColour (juce::TextEditor::focusedOutlineColourId, Theme::accent);
            editor->setColour (juce::TextEditor::highlightColourId, Theme::accent.withAlpha (0.4f));
            editor->setColour (juce::CaretComponent::caretColourId, Theme::displayText);
            editor->applyFontToAllText (Theme::monoFont (16.0f));
        }
        else if (auto* button = dynamic_cast<juce::TextButton*> (child))
        {
            const bool primary = button->getButtonText() == primaryButtonText;
            button->setColour (juce::TextButton::buttonColourId, primary ? Theme::accent : juce::Colours::transparentBlack);
            button->setColour (juce::TextButton::textColourOffId, primary ? Theme::accentText : Theme::headerText);
            button->getProperties().set (kCompactButtonProperty, true);
        }
    }

    alert.repaint();
}
