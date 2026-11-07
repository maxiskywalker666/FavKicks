#include "WavWriter.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>

namespace
{
    void writeU32 (std::ofstream& out, uint32_t v) { out.write (reinterpret_cast<const char*> (&v), 4); }
    void writeU16 (std::ofstream& out, uint16_t v) { out.write (reinterpret_cast<const char*> (&v), 2); }
}

bool writeMonoWav16 (const std::string& path, const std::vector<float>& samples, int sampleRate)
{
    std::ofstream out (path, std::ios::binary);
    if (! out)
        return false;

    const uint32_t dataBytes = static_cast<uint32_t> (samples.size() * 2);

    out.write ("RIFF", 4);
    writeU32 (out, 36 + dataBytes);
    out.write ("WAVE", 4);
    out.write ("fmt ", 4);
    writeU32 (out, 16);
    writeU16 (out, 1);                                    // PCM
    writeU16 (out, 1);                                    // Mono
    writeU32 (out, static_cast<uint32_t> (sampleRate));
    writeU32 (out, static_cast<uint32_t> (sampleRate * 2));
    writeU16 (out, 2);
    writeU16 (out, 16);
    out.write ("data", 4);
    writeU32 (out, dataBytes);

    for (float s : samples)
    {
        const float clipped = std::clamp (s, -1.0f, 1.0f);
        const auto value = static_cast<int16_t> (std::lround (clipped * 32767.0f));
        out.write (reinterpret_cast<const char*> (&value), 2);
    }

    return static_cast<bool> (out);
}
