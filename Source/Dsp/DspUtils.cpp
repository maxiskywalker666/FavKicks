#include "DspUtils.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr double kPi = 3.14159265358979323846;
}

//==============================================================================
void SvfLowpass::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    reset();
}

void SvfLowpass::setCutoff (float cutoffHz, float resonanceQ)
{
    // Keep the cutoff safely below Nyquist.
    const float maxCutoff = static_cast<float> (sampleRate * 0.45);
    cutoffHz = std::clamp (cutoffHz, 20.0f, maxCutoff);

    g = static_cast<float> (std::tan (kPi * cutoffHz / sampleRate));
    k = 1.0f / std::max (resonanceQ, 0.1f);
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

void SvfLowpass::reset()
{
    ic1eq = 0.0f;
    ic2eq = 0.0f;
}

float SvfLowpass::process (float input)
{
    const float v3 = input - ic2eq;
    const float v1 = a1 * ic1eq + a2 * v3;
    const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
    ic1eq = 2.0f * v1 - ic1eq;
    ic2eq = 2.0f * v2 - ic2eq;
    return v2;
}

//==============================================================================
void OnePoleHighpass::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    reset();
}

void OnePoleHighpass::setCutoff (float cutoffHz)
{
    coeff = 1.0f - static_cast<float> (std::exp (-2.0 * kPi * cutoffHz / sampleRate));
}

void OnePoleHighpass::reset()
{
    lowState = 0.0f;
}

float OnePoleHighpass::process (float input)
{
    lowState += coeff * (input - lowState);
    return input - lowState;
}

//==============================================================================
void WhiteNoise::seed (uint32_t newSeed)
{
    state = (newSeed == 0) ? 0x12345678u : newSeed;
}

float WhiteNoise::next()
{
    // xorshift32
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<float> (static_cast<int32_t> (state)) * (1.0f / 2147483648.0f);
}

//==============================================================================
float exponentialDecayCoeff (float timeConstantMs, double sampleRate)
{
    const double tauSamples = std::max (0.001, static_cast<double> (timeConstantMs) * 0.001 * sampleRate);
    return static_cast<float> (std::exp (-1.0 / tauSamples));
}
