#pragma once

#include "KickControls.h"
#include "KickVoice.h"

#include <array>

// Monophonic kick engine. A new hit fades out the previous one quickly,
// which avoids clicks when retriggering while keeping the hits independent.
class KickEngine
{
public:
    void prepare (double sampleRate);
    void setControls (const KickControls& newControls);
    void noteOn (int midiNote, float velocity);
    void noteOff (int midiNote);
    void allNotesOff();

    // Live timbre changes for the playing voices (see KickVoice::updateTimbre)
    void updateTimbre (const KickControls& live);

    // Adds mono output into the buffer.
    void render (float* output, int numSamples);

private:
    static constexpr int kNumVoices = 2;

    std::array<KickVoice, kNumVoices> voices;
    int nextVoice = 0;
    KickControls controls;
};
