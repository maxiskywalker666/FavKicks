#include "KickEngine.h"

#include <cstddef>

void KickEngine::prepare (double sampleRate)
{
    for (auto& voice : voices)
        voice.prepare (sampleRate);

    nextVoice = 0;
}

void KickEngine::setControls (const KickControls& newControls)
{
    controls = newControls;
}

void KickEngine::noteOn (int midiNote, float velocity)
{
    for (auto& voice : voices)
        voice.beginFastRelease();

    voices[static_cast<size_t> (nextVoice)].trigger (controls, velocity, midiNote);
    nextVoice = (nextVoice + 1) % kNumVoices;
}

void KickEngine::noteOff (int midiNote)
{
    for (auto& voice : voices)
        voice.noteOff (midiNote);
}

void KickEngine::allNotesOff()
{
    for (auto& voice : voices)
        voice.beginFastRelease();
}

void KickEngine::updateTimbre (const KickControls& live)
{
    for (auto& voice : voices)
        voice.updateTimbre (live);
}

void KickEngine::render (float* output, int numSamples)
{
    for (auto& voice : voices)
        if (voice.isActive())
            voice.render (output, numSamples);
}
