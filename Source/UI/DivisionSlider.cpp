#include "DivisionSlider.h"

#include "Theme.h"

#include <cmath>

namespace
{
    struct DivisionSpec
    {
        const char* name;
        double beats;
    };

    const DivisionSpec kDivisions[] =
    {
        { "1/1", 4.0 }, { "1/2", 2.0 }, { "1/4", 1.0 }, { "1/8", 0.5 },
        { "1/16", 0.25 }, { "1/32", 0.125 }, { "1/64", 0.0625 }
    };

    constexpr double kNameTolerance = 0.002;   // Relative: value text shows the division name within 0.2%
}

void DivisionSlider::setTempoSource (std::function<double()> source)
{
    tempoSource = std::move (source);
    refreshForTempo();
}

void DivisionSlider::refreshForTempo()
{
    const double tempo = tempoSource != nullptr ? tempoSource() : 0.0;
    if (std::abs (tempo - lastTempo) < 1.0e-3)
        return;

    lastTempo = tempo;
    updateText();
    repaint();
}

std::vector<DivisionSlider::Division> DivisionSlider::getDivisions() const
{
    std::vector<Division> divisions;
    const double tempo = tempoSource != nullptr ? tempoSource() : 0.0;
    if (tempo <= 0.0)
        return divisions;

    for (const auto& spec : kDivisions)
    {
        const double ms = spec.beats * 60000.0 / tempo;
        if (ms > getMinimum() && ms < getMaximum() - 0.5)
            divisions.push_back ({ spec.name, ms });
    }

    return divisions;
}

double DivisionSlider::snapValue (double attemptedValue, DragMode dragMode)
{
    if (dragMode == notDragging || ! juce::ModifierKeys::currentModifiers.isShiftDown())
        return Slider::snapValue (attemptedValue, dragMode);

    const auto divisions = getDivisions();
    if (divisions.empty())
        return Slider::snapValue (attemptedValue, dragMode);

    // Nearest division along the knob travel; the top of the range (off) is a step too.
    const double attemptedPosition = valueToProportionOfLength (attemptedValue);
    double best = getMaximum();
    double bestDistance = std::abs (1.0 - attemptedPosition);

    for (const auto& division : divisions)
    {
        const double distance = std::abs (valueToProportionOfLength (division.valueMs) - attemptedPosition);
        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = division.valueMs;
        }
    }

    return best;
}

juce::String DivisionSlider::getTextFromValue (double value)
{
    for (const auto& division : getDivisions())
        if (std::abs (value - division.valueMs) <= division.valueMs * kNameTolerance)
            return division.name;

    return Slider::getTextFromValue (value);
}

void DivisionSlider::paint (juce::Graphics& g)
{
    Slider::paint (g);

    const auto divisions = getDivisions();
    if (divisions.empty() || ! isRotary())
        return;

    // Same geometry as the knob's scale ticks (see FavKicksLookAndFeel::drawRotarySlider).
    const auto bounds = getLookAndFeel().getSliderLayout (*this).sliderBounds.toFloat();
    const float diameter = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float radius = diameter * 0.5f - 2.0f;
    const auto rotary = getRotaryParameters();

    g.setColour (Theme::accent);
    for (const auto& division : divisions)
    {
        const auto proportion = static_cast<float> (valueToProportionOfLength (division.valueMs));
        const float angle = rotary.startAngleRadians + proportion * (rotary.endAngleRadians - rotary.startAngleRadians);
        const auto mark = centre.getPointOnCircumference (radius, angle);
        g.fillEllipse (mark.x - 2.5f, mark.y - 2.5f, 5.0f, 5.0f);
    }
}
