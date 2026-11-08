#include "Automation.h"

#include <algorithm>
#include <cmath>

namespace
{
    const juce::Identifier kParamType ("Param");
    const juce::Identifier kIdProperty ("id");
    const juce::Identifier kPointsProperty ("points");   // "position:value position:value ..."
}

const juce::Identifier Automation::treeType ("Automation");

Automation::Automation()
    : lanes (std::make_unique<std::array<Lane, kNumParams>>())
{
}

juce::SpinLock& Automation::getLock()
{
    return lock;
}

bool Automation::isValid (int param)
{
    return param >= 0 && param < kNumParams;
}

int Automation::countBefore (const Lane& lane, double position) const
{
    const auto* begin = lane.points.data();
    const auto* found = std::lower_bound (begin, begin + lane.count, position,
                                          [] (const Point& point, double p) { return static_cast<double> (point.position) < p; });
    return static_cast<int> (found - begin);
}

bool Automation::hasAny (int param) const
{
    return isValid (param) && (*lanes)[static_cast<size_t> (param)].count > 0;
}

bool Automation::getAt (int param, double positionInSteps, int loopSteps, float& value) const
{
    if (! isValid (param))
        return false;

    const auto& lane = (*lanes)[static_cast<size_t> (param)];
    const double loop = static_cast<double> (juce::jlimit (1, kMaxSteps, loopSteps));
    const int count = countBefore (lane, loop);   // Breakpoints past the loop end are ignored
    if (count == 0)
        return false;

    double position = std::fmod (positionInSteps, loop);
    if (position < 0.0)
        position += loop;

    // Breakpoints around the position, wrapping around the loop
    const int next = countBefore (lane, position);
    const auto& after = lane.points[static_cast<size_t> (next < count ? next : 0)];
    const auto& before = lane.points[static_cast<size_t> (next > 0 ? next - 1 : count - 1)];

    double beforePos = before.position;
    double afterPos = after.position;
    if (beforePos > position)
        beforePos -= loop;
    if (afterPos < position || (next >= count))
        afterPos += loop;

    const double span = afterPos - beforePos;
    if (span <= 1.0e-9)
    {
        value = after.value;
        return true;
    }

    const auto fraction = static_cast<float> ((position - beforePos) / span);
    value = before.value + (after.value - before.value) * fraction;
    return true;
}

void Automation::erase (int param, double from, double to)
{
    if (! isValid (param) || to <= from)
        return;

    auto& lane = (*lanes)[static_cast<size_t> (param)];
    const int first = countBefore (lane, from);
    const int last = countBefore (lane, to);
    if (last <= first)
        return;

    std::move (lane.points.begin() + last, lane.points.begin() + lane.count, lane.points.begin() + first);
    lane.count -= last - first;
}

void Automation::add (int param, double positionInSteps, float value)
{
    if (! isValid (param))
        return;

    auto& lane = (*lanes)[static_cast<size_t> (param)];
    if (lane.count >= kMaxPointsPerParam)
        return;

    const int index = countBefore (lane, positionInSteps);
    std::move_backward (lane.points.begin() + index, lane.points.begin() + lane.count, lane.points.begin() + lane.count + 1);
    lane.points[static_cast<size_t> (index)] = { static_cast<float> (positionInSteps), value };
    ++lane.count;
}

void Automation::clear (int param)
{
    if (isValid (param))
        (*lanes)[static_cast<size_t> (param)].count = 0;
}

void Automation::clearAll()
{
    for (auto& lane : *lanes)
        lane.count = 0;
}

void Automation::extend (int oldSteps, int newSteps)
{
    oldSteps = juce::jlimit (1, kMaxSteps, oldSteps);
    newSteps = juce::jlimit (1, kMaxSteps, newSteps);
    if (newSteps <= oldSteps)
        return;

    for (int param = 0; param < kNumParams; ++param)
    {
        auto& lane = (*lanes)[static_cast<size_t> (param)];
        erase (param, static_cast<double> (oldSteps), static_cast<double> (kMaxSteps) + 1.0);
        const int count = lane.count;   // The breakpoints of the old loop

        for (int copy = 1; copy * oldSteps < newSteps; ++copy)
        {
            const double offset = static_cast<double> (copy * oldSteps);
            for (int i = 0; i < count; ++i)
            {
                const double position = static_cast<double> (lane.points[static_cast<size_t> (i)].position) + offset;
                if (position < static_cast<double> (newSteps))
                    add (param, position, lane.points[static_cast<size_t> (i)].value);
            }
        }
    }
}

juce::ValueTree Automation::toValueTree() const
{
    juce::ValueTree tree (treeType);
    for (int param = 0; param < kNumParams; ++param)
    {
        const auto& lane = (*lanes)[static_cast<size_t> (param)];
        if (lane.count == 0)
            continue;

        juce::String text;
        for (int i = 0; i < lane.count; ++i)
        {
            const auto& point = lane.points[static_cast<size_t> (i)];
            text << juce::String (point.position, 5) << ':' << juce::String (point.value, 6) << ' ';
        }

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
            add (param, entry.upToFirstOccurrenceOf (":", false, false).getDoubleValue(),
                 entry.fromFirstOccurrenceOf (":", false, false).getFloatValue());
    }
}
