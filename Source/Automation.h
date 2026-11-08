#pragma once

#include "NoteLocks.h"

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

#include <array>
#include <memory>

// Recorded movements of the sound controls over the sequencer loop, stored per control
// as breakpoints (position in steps, value), like DAW automation. Playback interpolates
// linearly between breakpoints, around the loop.
//
// Threads: the audio thread records and plays while holding the lock (try-lock, once per
// block); the message thread takes the lock for the rare edits (clear, extend, load, save).
class Automation
{
public:
    static constexpr int kMaxSteps = 64;
    static constexpr int kMaxPointsPerParam = 4096;
    static constexpr int kNumParams = NoteLocks::numParams;
    static const juce::Identifier treeType;

    Automation();

    juce::SpinLock& getLock();

    // --- Under the lock
    bool hasAny (int param) const;

    // Value at a position in steps (wrapped into the loop). False when the control has no
    // breakpoint inside the loop.
    bool getAt (int param, double positionInSteps, int loopSteps, float& value) const;

    // Removes the breakpoints in [from, to) (positions inside the loop, from < to).
    void erase (int param, double from, double to);

    // Adds a breakpoint, keeping them sorted. Ignored when the control is full.
    void add (int param, double positionInSteps, float value);

    void clear (int param);
    void clearAll();

    // The loop grew from oldSteps to newSteps: the new part repeats the old loop.
    void extend (int oldSteps, int newSteps);

    juce::ValueTree toValueTree() const;
    void loadFrom (const juce::ValueTree& tree);

private:
    struct Point
    {
        float position;   // In steps, 0 .. kMaxSteps
        float value;
    };

    struct Lane
    {
        std::array<Point, kMaxPointsPerParam> points;
        int count = 0;
    };

    static bool isValid (int param);
    int countBefore (const Lane& lane, double position) const;   // Breakpoints with position < position

    juce::SpinLock lock;
    std::unique_ptr<std::array<Lane, kNumParams>> lanes;
};
