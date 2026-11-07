#pragma once

#include <vector>

// Shifts `other` in time so it lines up with `reference` (best cross-correlation over
// the first part of the sound), by adding or removing samples at its start.
// Used so that two takes of the same drum can be mixed without phasing.
std::vector<float> alignToReference (const std::vector<float>& reference,
                                     const std::vector<float>& other,
                                     int maxLagSamples);
