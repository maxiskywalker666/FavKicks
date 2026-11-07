// Offline test tool: renders one hit per model to WAV and prints basic measurements.
// Usage: RenderKicks [outputDirectory]

#include "../Source/Dsp/KickEngine.h"
#include "WavWriter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
    constexpr int kSampleRate = 48000;
    constexpr float kLengthSeconds = 1.5f;

    // Average frequency from zero crossings between two times.
    float estimateFrequency (const std::vector<float>& x, float startSec, float endSec)
    {
        const size_t start = static_cast<size_t> (startSec * kSampleRate);
        const size_t end = std::min (x.size(), static_cast<size_t> (endSec * kSampleRate));
        int crossings = 0;

        for (size_t i = start + 1; i < end; ++i)
            if (x[i - 1] < 0.0f && x[i] >= 0.0f)
                ++crossings;

        return static_cast<float> (crossings) / (endSec - startSec);
    }

    // Time at which the signal envelope falls below -60 dB relative to its peak.
    float decayTo60dB (const std::vector<float>& x, float peak)
    {
        const float threshold = peak * 0.001f;
        for (size_t i = x.size(); i-- > 0;)
            if (std::fabs (x[i]) > threshold)
                return static_cast<float> (i) / kSampleRate;
        return 0.0f;
    }
}

int main (int argc, char** argv)
{
    const std::string outDir = (argc > 1) ? argv[1] : ".";

    for (int m = 0; m < getNumKickModels(); ++m)
    {
        // Sample-based models need a sample loaded by the plugin, so they are skipped here.
        if (static_cast<KickModelId> (m) == KickModelId::Sample || getKickModelSpec (m).usesBuiltInSample)
            continue;

        KickEngine engine;
        engine.prepare (kSampleRate);

        KickControls controls;
        controls.model = static_cast<KickModelId> (m);
        engine.setControls (controls);
        engine.noteOn (36, 1.0f);

        std::vector<float> buffer (static_cast<size_t> (kLengthSeconds * kSampleRate), 0.0f);
        engine.render (buffer.data(), static_cast<int> (buffer.size()));

        float peak = 0.0f;
        for (float s : buffer)
            peak = std::max (peak, std::fabs (s));

        std::string name = getKickModelSpec (m).name;
        std::replace (name.begin(), name.end(), '-', '_');
        const std::string path = outDir + "/kick_" + name + ".wav";
        const bool ok = writeMonoWav16 (path, buffer, kSampleRate);

        std::printf ("%-6s peak %.2f  f(0-10ms) %5.0f Hz  f(80-150ms) %5.1f Hz  -60dB at %.2f s  %s\n",
                     getKickModelSpec (m).name, peak,
                     estimateFrequency (buffer, 0.0f, 0.010f),
                     estimateFrequency (buffer, 0.080f, 0.150f),
                     decayTo60dB (buffer, peak),
                     ok ? path.c_str() : "WRITE FAILED");
    }

    return 0;
}
