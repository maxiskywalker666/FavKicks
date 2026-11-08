#include "WindowControls.h"

namespace
{
    constexpr float kDotSize = 12.0f;
    constexpr float kDotGap = 8.0f;

    const juce::Colour kDotColours[3] = { juce::Colour (0xffff5f57),    // Close
                                          juce::Colour (0xfffebc2e),    // Minimise
                                          juce::Colour (0xff28c840) };  // Zoom
}

WindowControls::WindowControls()
{
    setWantsKeyboardFocus (false);
}

int WindowControls::idealWidth()
{
    return static_cast<int> (3.0f * kDotSize + 2.0f * kDotGap);
}

int WindowControls::idealHeight()
{
    return static_cast<int> (kDotSize);
}

juce::Rectangle<float> WindowControls::dotBounds (int index) const
{
    const float y = (static_cast<float> (getHeight()) - kDotSize) * 0.5f;
    return { static_cast<float> (index) * (kDotSize + kDotGap), y, kDotSize, kDotSize };
}

int WindowControls::indexAt (juce::Point<float> position) const
{
    for (int i = 0; i < 3; ++i)
        if (dotBounds (i).expanded (2.0f).contains (position))
            return i;

    return -1;
}

void WindowControls::paint (juce::Graphics& g)
{
    for (int i = 0; i < 3; ++i)
    {
        const auto bounds = dotBounds (i);
        auto colour = kDotColours[i];
        if (pressedIndex == i)
            colour = colour.darker (0.35f);

        g.setColour (colour);
        g.fillEllipse (bounds);

        // The glyphs only appear while the pointer is over the group, as macOS does.
        if (! hovered)
            continue;

        const auto centre = bounds.getCentre();
        const float r = kDotSize * 0.25f;
        const float thickness = 1.4f;
        g.setColour (colour.darker (0.9f));

        if (i == 0)
        {
            g.drawLine (centre.x - r, centre.y - r, centre.x + r, centre.y + r, thickness);
            g.drawLine (centre.x - r, centre.y + r, centre.x + r, centre.y - r, thickness);
        }
        else if (i == 1)
        {
            g.drawLine (centre.x - r, centre.y, centre.x + r, centre.y, thickness);
        }
        else
        {
            juce::Path arrows;
            arrows.addTriangle (centre.x - r, centre.y - r, centre.x + r * 0.2f, centre.y - r, centre.x - r, centre.y + r * 0.2f);
            arrows.addTriangle (centre.x + r, centre.y + r, centre.x - r * 0.2f, centre.y + r, centre.x + r, centre.y - r * 0.2f);
            g.fillPath (arrows);
        }
    }
}

void WindowControls::mouseEnter (const juce::MouseEvent&)
{
    hovered = true;
    repaint();
}

void WindowControls::mouseExit (const juce::MouseEvent&)
{
    hovered = false;
    repaint();
}

void WindowControls::mouseDown (const juce::MouseEvent& e)
{
    pressedIndex = indexAt (e.position);
    repaint();
}

void WindowControls::mouseUp (const juce::MouseEvent& e)
{
    const int index = indexAt (e.position);
    const int wasPressed = pressedIndex;
    pressedIndex = -1;
    repaint();

    if (index < 0 || index != wasPressed)
        return;

    // Closing destroys this component, so nothing may run after the callback.
    if (index == 0 && onClose != nullptr)
        onClose();
    else if (index == 1 && onMinimise != nullptr)
        onMinimise();
    else if (index == 2 && onZoom != nullptr)
        onZoom();
}
