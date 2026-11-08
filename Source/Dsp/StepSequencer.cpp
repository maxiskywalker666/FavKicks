#include "StepSequencer.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr double kGate = 0.75;          // Note length, in steps (the gate seen by the envelopes)
    constexpr double kMaxShuffle = 0.5;     // Odd steps move by up to half a step
}

void StepSequencer::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    restart();
    samplesUntilNoteOff = -1.0;
}

void StepSequencer::restart()
{
    freePosition = 0.0;
}

double StepSequencer::getFreePosition() const
{
    return freePosition;
}

void StepSequencer::setFreePosition (double positionInSteps)
{
    freePosition = positionInSteps;
}

int StepSequencer::stop (Event* events, int maxEvents)
{
    currentStep = -1;
    if (samplesUntilNoteOff < 0.0)
        return 0;

    samplesUntilNoteOff = -1.0;
    if (maxEvents < 1)
        return 0;

    events[0] = { 0, soundingStep, false };
    return 1;
}

int StepSequencer::processFree (const Settings& settings, int numSamples, Event* events, int maxEvents)
{
    const int count = render (settings, freePosition, numSamples, events, maxEvents);
    const double samplesPerStep = sampleRate * 60.0 / std::max (settings.bpm, 1.0) / 4.0;
    freePosition += static_cast<double> (numSamples) / samplesPerStep;
    return count;
}

int StepSequencer::processSynced (const Settings& settings, double ppqAtStart, int numSamples, Event* events, int maxEvents)
{
    return render (settings, ppqAtStart * 4.0, numSamples, events, maxEvents);
}

int StepSequencer::render (const Settings& settings, double startPosition, int numSamples, Event* events, int maxEvents)
{
    const int length = std::clamp (settings.length, 1, kNumSteps);
    const double samplesPerStep = sampleRate * 60.0 / std::max (settings.bpm, 1.0) / 4.0;
    const double endPosition = startPosition + static_cast<double> (numSamples) / samplesPerStep;
    const double swing = std::clamp (static_cast<double> (settings.shuffle), 0.0, 1.0) * kMaxShuffle;
    const double gateSamples = kGate * samplesPerStep;
    blockStartPosition = startPosition;
    samplesPerStepNow = samplesPerStep;

    int count = 0;
    const auto push = [&] (double samplePos, int step, bool noteOn)
    {
        if (count < maxEvents)
            events[count++] = { std::clamp (static_cast<int> (std::lround (samplePos)), 0, numSamples - 1), step, noteOn };
    };

    // Grid steps whose (swung) time falls in this block. The step count is taken
    // from the absolute position, so the pattern stays in phase with the host bar.
    const auto first = static_cast<long long> (std::floor (startPosition)) - 1;
    const auto last = static_cast<long long> (std::floor (endPosition)) + 1;
    for (long long n = first; n <= last; ++n)
    {
        const double time = static_cast<double> (n) + ((n % 2 != 0) ? swing : 0.0);
        if (time < startPosition || time >= endPosition)
            continue;

        const double samplePos = (time - startPosition) * samplesPerStep;
        const int step = static_cast<int> (((n % length) + length) % length);

        // The previous note ends before this one if its gate runs out first.
        if (samplesUntilNoteOff >= 0.0 && samplesUntilNoteOff <= samplePos)
        {
            push (samplesUntilNoteOff, soundingStep, false);
            samplesUntilNoteOff = -1.0;
        }

        if ((settings.pattern >> step) & 1u)
        {
            push (samplePos, step, true);
            soundingStep = step;
            samplesUntilNoteOff = samplePos + gateSamples;
        }
    }

    if (samplesUntilNoteOff >= 0.0 && samplesUntilNoteOff < static_cast<double> (numSamples))
    {
        push (samplesUntilNoteOff, soundingStep, false);
        samplesUntilNoteOff = -1.0;
    }

    if (samplesUntilNoteOff >= 0.0)
        samplesUntilNoteOff -= static_cast<double> (numSamples);

    // The playhead shows the step being played (swing ignored for the display).
    const auto now = static_cast<long long> (std::floor (endPosition - 1.0e-9));
    currentStep = static_cast<int> (((now % length) + length) % length);

    return count;
}

int StepSequencer::getCurrentStep() const
{
    return currentStep;
}

double StepSequencer::getBlockStartPosition() const
{
    return blockStartPosition;
}

double StepSequencer::getSamplesPerStep() const
{
    return samplesPerStepNow;
}
