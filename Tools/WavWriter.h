#pragma once

#include <string>
#include <vector>

// Writes a mono 16-bit PCM WAV file. Returns false on failure.
bool writeMonoWav16 (const std::string& path, const std::vector<float>& samples, int sampleRate);
