#include "Automation.h"

#include <cmath>
#include <limits>

namespace
{
    const float kEmpty = std::numeric_limits<float>::quiet_NaN();
    const juce::Identifier kParamType ("Param");
    const juce::Identifier kIdProperty ("id");
    const juce::Identifier kPointsProperty ("points");   // "index:value index:value ..."
}

const juce::Identifier Automation::treeType ("Automation");

Automation::Automation()
    : points (std::make_unique<std::array<std::atomic<float>, static_cast<size_t> (kNumParams * kMaxPoints)>>())
{
    clearAll();
}

int Automation::pointAt (double positionInSteps, int loopSteps)
{
    const double loop = static_cast<double> (juce::jlimit (1, kMaxSteps, loopSteps));
    double wrapped = std::fmod (positionInSteps, loop);
    if (wrapped < 0.0)
        wrapped += loop;
    return juce::jlimit (0, kMaxPoints - 1, static_cast<int> (wrapped * kPointsPerStep));
}

bool Automation::isValid (int param, int point)
{
    return param >= 0 && param < kNumParams && point >= 0 && point < kMaxPoints;
}

std::atomic<float>& Automation::at (int param, int point)
{
    return (*points)[static_cast<size_t> (param * kMaxPoints + point)];
}

const std::atomic<float>& Automation::at (int param, int point) const
{
    return (*points)[static_cast<size_t> (param * kMaxPoints + point)];
}

bool Automation::has (int param, int point) const
{
    return isValid (param, point) && ! std::isnan (at (param, point).load (std::memory_order_relaxed));
}

float Automation::get (int param, int point) const
{
    return isValid (param, point) ? at (param, point).load (std::memory_order_relaxed) : 0.0f;
}

bool Automation::get (int param, int point, float& value) const
{
    if (! isValid (param, point))
        return false;

    const float stored = at (param, point).load (std::memory_order_relaxed);
    if (std::isnan (stored))
        return false;

    value = stored;
    return true;
}

void Automation::write (int param, int point, float value)
{
    if (isValid (param, point))
        at (param, point).store (value, std::memory_order_relaxed);
}

bool Automation::getAt (int param, double positionInSteps, int loopSteps, float& value) const
{
    const int loop = juce::jlimit (1, kMaxSteps, loopSteps);
    const double loopPoints = static_cast<double> (loop * kPointsPerStep);
    double position = std::fmod (positionInSteps * kPointsPerStep, loopPoints);
    if (position < 0.0)
        position += loopPoints;

    const int point = juce::jlimit (0, kMaxPoints - 1, static_cast<int> (position));
    float current = 0.0f;
    if (! get (param, point, current))
        return false;

    float next = 0.0f;
    const int nextPoint = (point + 1) % (loop * kPointsPerStep);
    const auto fraction = static_cast<float> (position - static_cast<double> (point));
    value = get (param, nextPoint, next) ? current + (next - current) * fraction : current;
    return true;
}

bool Automation::hasAny (int param) const
{
    if (param < 0 || param >= kNumParams)
        return false;

    for (int point = 0; point < kMaxPoints; ++point)
        if (has (param, point))
            return true;
    return false;
}

void Automation::clear (int param)
{
    if (param < 0 || param >= kNumParams)
        return;

    for (int point = 0; point < kMaxPoints; ++point)
        at (param, point).store (kEmpty, std::memory_order_relaxed);
}

void Automation::clearAll()
{
    for (int param = 0; param < kNumParams; ++param)
        clear (param);
}

void Automation::extend (int oldSteps, int newSteps)
{
    oldSteps = juce::jlimit (1, kMaxSteps, oldSteps);
    newSteps = juce::jlimit (1, kMaxSteps, newSteps);
    if (newSteps <= oldSteps)
        return;

    const int oldPoints = oldSteps * kPointsPerStep;
    const int newPoints = newSteps * kPointsPerStep;
    for (int param = 0; param < kNumParams; ++param)
        for (int point = oldPoints; point < newPoints; ++point)
            at (param, point).store (at (param, point % oldPoints).load (std::memory_order_relaxed), std::memory_order_relaxed);
}

juce::ValueTree Automation::toValueTree() const
{
    juce::ValueTree tree (treeType);
    for (int param = 0; param < kNumParams; ++param)
    {
        juce::String text;
        for (int point = 0; point < kMaxPoints; ++point)
        {
            float value = 0.0f;
            if (get (param, point, value))
                text << point << ':' << juce::String (value, 6) << ' ';
        }

        if (text.isEmpty())
            continue;

        juce::ValueTree child (kParamType);
        child.setProperty (kIdProperty, juce::String (NoteLocks::getParamId (param)), nullptr);
        child.setProperty (kPointsProperty, text.trimEnd(), nullptr);
        tree.appendChild (child, nullptr);
    }
    return tree;
}

void Automation::loadFrom (const juce::ValueTree& tree)
{
    clearAll();
    if (! tree.hasType (treeType))
        return;

    for (const auto& child : tree)
    {
        const int param = NoteLocks::findParam (child.getProperty (kIdProperty).toString());
        if (param < 0)
            continue;

        const auto entries = juce::StringArray::fromTokens (child.getProperty (kPointsProperty).toString(), " ", "");
        for (const auto& entry : entries)
        {
            const int point = entry.upToFirstOccurrenceOf (":", false, false).getIntValue();
            write (param, point, entry.fromFirstOccurrenceOf (":", false, false).getFloatValue());
        }
    }
}
