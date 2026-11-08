#pragma once

#include <cstdint>

// Kick sequencer of up to 64 steps in sixteenth notes, with shuffle (odd steps are delayed).
// Free-running at a tempo, or locked to the host's musical position. Produces note-on
// and note-off events with their sample position inside the block.
class StepSequencer
{
public:
    static constexpr int kNumSteps = 64;

    struct Settings
    {
        std::uint64_t pattern = 0;   // Bit n set: step n plays
        int length = 16;             // 1..64 steps
        float shuffle = 0.0f;        // 0..1: odd steps delayed by up to half a step
        double bpm = 120.0;
    };

    struct Event
    {
        int samplePosition = 0;
        int step = 0;                // Step that triggered the note (note-offs: the same step)
        bool noteOn = true;
    };

    void prepare (double sampleRate);

    // Next free-running block starts on step 1.
    void restart();

    // Free-running position, in steps from the start (pause keeps it, cue moves it)
    double getFreePosition() const;
    void setFreePosition (double positionInSteps);

    // Ends the sounding note, if any. Returns the number of events written (0 or 1).
    int stop (Event* events, int maxEvents);

    // Free-running block. Returns the number of events written, in time order.
    int processFree (const Settings& settings, int numSamples, Event* events, int maxEvents);

    // Block locked to the host: ppqAtStart is the host position in quarter notes.
    int processSynced (const Settings& settings, double ppqAtStart, int numSamples, Event* events, int maxEvents);

    // Step under the playhead, or -1 when stopped
    int getCurrentStep() const;

    // Position of the last rendered block, in steps from the start, and its step length.
    double getBlockStartPosition() const;
    double getSamplesPerStep() const;

    // Absolute step where the pattern's step 0 falls (a new pattern starts on a loop end).
    // Positions inside the pattern count from there.
    long long getOrigin() const;
    void setOrigin (long long newOrigin);
    double getPatternPosition() const;   // Block start, from the origin

private:
    int render (const Settings& settings, double startPosition, int numSamples, Event* events, int maxEvents);

    double sampleRate = 44100.0;
    double freePosition = 0.0;              // In sixteenths
    double samplesUntilNoteOff = -1.0;      // Gate of the sounding note
    int soundingStep = 0;
    int currentStep = -1;
    double blockStartPosition = 0.0;
    double samplesPerStepNow = 1.0;
    long long origin = 0;
};
