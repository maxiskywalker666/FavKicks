#include "BendKeys.h"

#include "Theme.h"

BendKeys::BendKeys()
{
    setTooltip ("Pitch bend: hold + to speed the sequencer up, - to slow it down (arrow keys too)");
}

void BendKeys::setLitDirection (int direction)
{
    if (litDirection != direction)
    {
        litDirection = direction;
        repaint();
    }
}

int BendKeys::directionAt (juce::Point<float> position) const
{
    return position.y < static_cast<float> (getHeight()) * 0.5f ? 1 : -1;
}

void BendKeys::paint (juce::Graphics& g)
{
    // Same body as the tempo display, square on its left side where the two meet
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    juce::Path body;
    body.addRoundedRectangle (bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(), 4.0f, 4.0f, false, true, false, true);
    g.setColour (Theme::display);
    g.fillPath (body);

    const auto top = bounds.withHeight (bounds.getHeight() * 0.5f);
    const auto bottom = bounds.withTrimmedTop (bounds.getHeight() * 0.5f);

    // Lit half: the bend in progress
    const auto lightHalf = [&g, &bounds] (juce::Rectangle<float> half, bool isTop)
    {
        juce::Path shape;
        shape.addRoundedRectangle (half.getX(), half.getY(), half.getWidth(), half.getHeight(), 4.0f, 4.0f,
                                   false, isTop, false, ! isTop);
        g.setColour (Theme::displayText.withAlpha (0.25f));
        g.fillPath (shape);
        juce::ignoreUnused (bounds);
    };
    if (litDirection > 0 || pressedDirection > 0)
        lightHalf (top, true);
    if (litDirection < 0 || pressedDirection < 0)
        lightHalf (bottom, false);

    // Outline, divider and the separation with the display
    g.setColour (Theme::headerSubText.withAlpha (hovered ? 0.9f : 0.5f));
    g.strokePath (body, juce::PathStrokeType (1.0f));
    g.drawHorizontalLine (juce::roundToInt (top.getBottom()), bounds.getX() + 3.0f, bounds.getRight() - 3.0f);
    g.drawVerticalLine (juce::roundToInt (bounds.getX()), bounds.getY() + 4.0f, bounds.getBottom() - 4.0f);

    // Signs, in the display's digit colour
    const float arm = juce::jmin (bounds.getWidth(), top.getHeight()) * 0.22f;
    const auto drawSign = [&g, arm] (juce::Point<float> centre, bool plus, bool active)
    {
        g.setColour (active ? Theme::displayText : Theme::displayText.withAlpha (0.7f));
        g.fillRect (juce::Rectangle<float> (arm * 2.0f, 1.6f).withCentre (centre));
        if (plus)
            g.fillRect (juce::Rectangle<float> (1.6f, arm * 2.0f).withCentre (centre));
    };
    drawSign (top.getCentre(), true, litDirection > 0 || pressedDirection > 0);
    drawSign (bottom.getCentre(), false, litDirection < 0 || pressedDirection < 0);
}

void BendKeys::mouseDown (const juce::MouseEvent& e)
{
    pressedDirection = directionAt (e.position);
    repaint();
    if (onBendChange != nullptr)
        onBendChange (pressedDirection);
}

void BendKeys::mouseUp (const juce::MouseEvent&)
{
    pressedDirection = 0;
    repaint();
    if (onBendChange != nullptr)
        onBendChange (0);
}

void BendKeys::mouseEnter (const juce::MouseEvent&)
{
    hovered = true;
    repaint();
}

void BendKeys::mouseExit (const juce::MouseEvent&)
{
    hovered = false;
    repaint();
}
