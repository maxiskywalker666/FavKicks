#pragma once

// Static description of each emulated drum machine kick.
// Values are "by ear" approximations, not circuit simulations.

enum class KickModelId
{
    TR808 = 0,
    TR909,
    TR606,
    LinnDrum,
    TR707,
    Sample,   // Plays a user-loaded sample through the same processing chain
    Count
};

enum class ClickType
{
    Pulse,         // Short trigger pulse (analog bridged-T style machines)
    Noise,         // Short filtered noise burst
    PulseAndNoise  // Both (909-style attack)
};

struct KickModelSpec
{
    const char* name;

    // Body oscillator
    float baseFreqHz;          // Resting pitch of the body
    float waveShape;           // 0 = pure sine, 1 = strongly rounded-square

    // Pitch envelope (exponential drop from baseFreq * 2^(semitones/12) to baseFreq)
    float pitchEnvSemitones;
    float pitchEnvDecayMs;     // Time constant

    // Amplitude envelope
    float ampDecay60Ms;        // Time to reach -60 dB

    // Attack click
    ClickType clickType;
    float clickLevel;
    float clickDecayMs;        // Time constant
    float clickHighpassHz;

    // Output stage
    float toneCutoffHz;        // Lowpass cutoff
    float drive;               // 0..1 base saturation
    int lofiBits;              // 0 = disabled
    float lofiRateHz;          // Sample-and-hold rate when lofi is enabled
    float outputGain;          // Linear gain used to level-match models

    // Plays the processor's built-in sample instead of the synth body (sample rules apply:
    // knobs at their defaults leave the sample untouched).
    bool usesBuiltInSample;
};

int getNumKickModels();
const KickModelSpec& getKickModelSpec (KickModelId id);
const KickModelSpec& getKickModelSpec (int index);
