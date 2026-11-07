#pragma once

#include "Dsp/BandAnalyzer.h"

#include <array>
#include <atomic>
#include <cstdint>

// Sound features written by the audio thread once per block and read by the visualizer.
struct VisualizerFeed
{
    std::atomic<float> level { 0.0f };    // Peak of the last block (linear)
    std::array<std::atomic<float>, BandAnalyzer::kNumBands> bandRms {};   // Octave bands, lows first
    std::atomic<uint32_t> hits { 0 };     // Incremented on every kick hit
};
