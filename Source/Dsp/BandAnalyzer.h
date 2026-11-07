#pragma once

#include <array>

// Splits a signal into octave bands (31 Hz .. 16 kHz) and reports the RMS level of
// each band per block. Used by the arc visualizer to place energy from left (lows)
// to right (highs).
class BandAnalyzer
{
public:
    static constexpr int kNumBands = 10;

    void prepare (double sampleRate);
    void reset();

    // Analyses one block; bandRms receives the RMS of each band (0 for unused bands).
    void process (const float* samples, int numSamples, std::array<float, kNumBands>& bandRms);

    // Centre frequency of a band, in Hz
    static double getCentreFrequency (int band);

private:
    struct Biquad
    {
        float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;
    };

    static void setBandpass (Biquad& filter, double sampleRate, double centreHz, double q);
    static float processBiquad (Biquad& filter, float x);

    // Two cascaded band-pass sections per band, for steeper skirts
    std::array<std::array<Biquad, 2>, kNumBands> bands {};
    int activeBands = kNumBands;
};
