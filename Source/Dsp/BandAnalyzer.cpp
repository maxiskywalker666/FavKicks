#include "BandAnalyzer.h"

#include <cmath>

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kFirstCentreHz = 31.25;   // 31, 62, 125 ... 16 kHz
    constexpr double kBandQ = 1.2;
}

double BandAnalyzer::getCentreFrequency (int band)
{
    return kFirstCentreHz * std::pow (2.0, band);
}

void BandAnalyzer::prepare (double sampleRate)
{
    activeBands = 0;
    for (int i = 0; i < kNumBands; ++i)
    {
        const double centre = getCentreFrequency (i);
        if (centre > sampleRate * 0.42)
            break;

        for (auto& section : bands[static_cast<size_t> (i)])
            setBandpass (section, sampleRate, centre, kBandQ);
        ++activeBands;
    }

    reset();
}

void BandAnalyzer::reset()
{
    for (auto& band : bands)
        for (auto& section : band)
            section.z1 = section.z2 = 0.0f;
}

void BandAnalyzer::setBandpass (Biquad& filter, double sampleRate, double centreHz, double q)
{
    // RBJ band-pass, 0 dB peak gain
    const double w = 2.0 * kPi * centreHz / sampleRate;
    const double alpha = std::sin (w) / (2.0 * q);
    const double a0 = 1.0 + alpha;

    filter.b0 = static_cast<float> (alpha / a0);
    filter.b1 = 0.0f;
    filter.b2 = static_cast<float> (-alpha / a0);
    filter.a1 = static_cast<float> (-2.0 * std::cos (w) / a0);
    filter.a2 = static_cast<float> ((1.0 - alpha) / a0);
}

float BandAnalyzer::processBiquad (Biquad& f, float x)
{
    // Transposed direct form II
    const float y = f.b0 * x + f.z1;
    f.z1 = f.b1 * x - f.a1 * y + f.z2;
    f.z2 = f.b2 * x - f.a2 * y;
    return y;
}

void BandAnalyzer::process (const float* samples, int numSamples, std::array<float, kNumBands>& bandRms)
{
    bandRms.fill (0.0f);
    if (numSamples <= 0)
        return;

    for (int b = 0; b < activeBands; ++b)
    {
        auto& band = bands[static_cast<size_t> (b)];
        double sum = 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            const float y = processBiquad (band[1], processBiquad (band[0], samples[i]));
            sum += static_cast<double> (y) * y;
        }
        bandRms[static_cast<size_t> (b)] = static_cast<float> (std::sqrt (sum / numSamples));
    }
}
