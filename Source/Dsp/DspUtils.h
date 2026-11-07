#pragma once

#include <cstdint>

// Small JUCE-free DSP building blocks.

// Topology-preserving-transform state variable filter (lowpass output only).
class SvfLowpass
{
public:
    void prepare (double sampleRate);
    void setCutoff (float cutoffHz, float resonanceQ);
    void reset();
    float process (float input);

private:
    double sampleRate = 44100.0;
    float g = 0.0f;
    float k = 1.414f;
    float a1 = 0.0f;
    float a2 = 0.0f;
    float a3 = 0.0f;
    float ic1eq = 0.0f;
    float ic2eq = 0.0f;
};

// One-pole highpass.
class OnePoleHighpass
{
public:
    void prepare (double sampleRate);
    void setCutoff (float cutoffHz);
    void reset();
    float process (float input);

private:
    double sampleRate = 44100.0;
    float coeff = 0.0f;
    float lowState = 0.0f;
};

// Fast white noise generator in [-1, 1].
class WhiteNoise
{
public:
    void seed (uint32_t newSeed);
    float next();

private:
    uint32_t state = 0x12345678u;
};

// Per-sample multiplier for an exponential decay with the given time constant.
float exponentialDecayCoeff (float timeConstantMs, double sampleRate);
