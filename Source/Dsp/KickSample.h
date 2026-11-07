#pragma once

#include <vector>

// Mono sample data played by the Sample model. Immutable once created.
struct KickSample
{
    std::vector<float> data;
    double sampleRate = 44100.0;
};
