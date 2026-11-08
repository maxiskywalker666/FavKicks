#pragma once

#include "NoteLocks.h"

#include <juce_data_structures/juce_data_structures.h>

#include <array>
#include <atomic>
#include <memory>

// Recorded movements of the sound controls over the sequencer loop, 6 points per step
// (96 per bar). A point without a value leaves the control where it is. Points are
// atomics: the audio thread records and plays them, the message thread draws, clears,
// extends and saves them.
class Automation
{
public:
    static constexpr int kPointsPerStep = 6;
    static constexpr int kMaxSteps = 64;
    static constexpr int kMaxPoints = kPointsPerStep * kMaxSteps;
    static constexpr int kNumParams = NoteLocks::numParams;
    static const juce::Identifier treeType;

    Automation();

    // Point under a position in steps, for a loop of loopSteps steps
    static int pointAt (double positionInSteps, int loopSteps);

    bool has (int param, int point) const;
    float get (int param, int point) const;                // Only meaningful if has() is true
    bool get (int param, int point, float& value) const;   // False if the point has no value
    void write (int param, int point, float value);
    bool hasAny (int param) const;

    // Value at a position in steps, linearly interpolated with the next point when it has
    // a value too (smooth playback). False if the point under the position has no value.
    bool getAt (int param, double positionInSteps, int loopSteps, float& value) const;

    void clear (int param);
    void clearAll();

    // The loop grew from oldSteps to newSteps: the new part repeats the old loop.
    void extend (int oldSteps, int newSteps);

    juce::ValueTree toValueTree() const;
    void loadFrom (const juce::ValueTree& tree);

private:
    static bool isValid (int param, int point);
    std::atomic<float>& at (int param, int point);
    const std::atomic<float>& at (int param, int point) const;

    std::unique_ptr<std::array<std::atomic<float>, static_cast<size_t> (kNumParams * kMaxPoints)>> points;
};
