#include "SampleAlign.h"

#include <algorithm>
#include <cstddef>

namespace
{
    constexpr size_t kWindowSamples = 2048;   // About 46 ms at 44.1 kHz: attack and first cycles

    // Correlation of reference[i] with other[i - lag] over the window.
    double correlationAtLag (const std::vector<float>& reference, const std::vector<float>& other, int lag)
    {
        double sum = 0.0;
        const size_t end = std::min (reference.size(), kWindowSamples);

        for (size_t i = 0; i < end; ++i)
        {
            const long j = static_cast<long> (i) - lag;
            if (j >= 0 && j < static_cast<long> (other.size()))
                sum += static_cast<double> (reference[i]) * static_cast<double> (other[static_cast<size_t> (j)]);
        }

        return sum;
    }
}

std::vector<float> alignToReference (const std::vector<float>& reference,
                                     const std::vector<float>& other,
                                     int maxLagSamples)
{
    if (reference.empty() || other.empty())
        return other;

    int bestLag = 0;
    double bestCorrelation = correlationAtLag (reference, other, 0);

    for (int lag = -maxLagSamples; lag <= maxLagSamples; ++lag)
    {
        const double correlation = correlationAtLag (reference, other, lag);
        if (correlation > bestCorrelation)
        {
            bestCorrelation = correlation;
            bestLag = lag;
        }
    }

    // Positive lag: delay `other` by padding its start. Negative: trim its start.
    std::vector<float> aligned;
    if (bestLag >= 0)
    {
        aligned.assign (static_cast<size_t> (bestLag), 0.0f);
        aligned.insert (aligned.end(), other.begin(), other.end());
    }
    else
    {
        const auto trim = std::min (static_cast<size_t> (-bestLag), other.size());
        aligned.assign (other.begin() + static_cast<long> (trim), other.end());
    }

    return aligned;
}
