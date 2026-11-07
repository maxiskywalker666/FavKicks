#include "MultiFilter.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr float kMinQ = 0.5f;
    constexpr float kMaxQ = 18.0f;
    constexpr float kMaxPeakGain = 4.0f;   // About +14 dB at full resonance

    const char* const kTypeNames[] = { "LP2", "LP1", "BP", "HP1", "HP2", "BS", "PK" };

    float resonanceToQ (float resonance)
    {
        // Resonance on an exponential curve feels even across the knob.
        return kMinQ * std::pow (kMaxQ / kMinQ, std::clamp (resonance, 0.0f, 1.0f));
    }
}

const char* MultiFilter::getTypeName (int typeIndex)
{
    if (typeIndex < 0 || typeIndex >= static_cast<int> (Type::Count))
        return "";
    return kTypeNames[typeIndex];
}

float MultiFilter::getMagnitude (int typeIndex, float cutoffHz, float resonance, float freqHz)
{
    const float w = freqHz / std::max (cutoffHz, 1.0f);
    const float k = 1.0f / resonanceToQ (resonance);

    // Second-order sections share the denominator s^2 + k s + 1 with s = jw.
    const float realPart = 1.0f - w * w;
    const float denominator = std::sqrt (realPart * realPart + k * k * w * w);
    const float onePoleDenominator = std::sqrt (1.0f + w * w);

    switch (static_cast<Type> (typeIndex))
    {
        case Type::LP2: return 1.0f / denominator;
        case Type::HP2: return w * w / denominator;
        case Type::BP:  return k * w / denominator;
        case Type::BS:  return std::abs (realPart) / denominator;
        case Type::PK:
        {
            const float imagPart = k * w * (1.0f + kMaxPeakGain * std::clamp (resonance, 0.0f, 1.0f));
            return std::sqrt (realPart * realPart + imagPart * imagPart) / denominator;
        }
        case Type::LP1: return 1.0f / onePoleDenominator;
        case Type::HP1: return w / onePoleDenominator;
        case Type::Count:
        default:        return 1.0f;
    }
}

void MultiFilter::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    reset();
}

void MultiFilter::reset()
{
    ic1eq = ic2eq = 0.0f;
    onePoleState = 0.0f;
}

void MultiFilter::setType (Type newType)
{
    type = newType;
}

void MultiFilter::setCutoff (float cutoffHz, float resonance)
{
    const float maxCutoff = static_cast<float> (sampleRate * 0.45);
    cutoffHz = std::clamp (cutoffHz, 16.0f, maxCutoff);
    resonance = std::clamp (resonance, 0.0f, 1.0f);

    const float q = resonanceToQ (resonance);
    g = static_cast<float> (std::tan (kPi * cutoffHz / sampleRate));
    k = 1.0f / q;
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
    peakGain = kMaxPeakGain * resonance;

    onePoleCoeff = g / (1.0f + g);
}

float MultiFilter::process (float input)
{
    if (type == Type::LP1 || type == Type::HP1)
    {
        // TPT one-pole
        const float v = (input - onePoleState) * onePoleCoeff;
        const float low = v + onePoleState;
        onePoleState = low + v;
        return type == Type::LP1 ? low : input - low;
    }

    const float v3 = input - ic2eq;
    const float v1 = a1 * ic1eq + a2 * v3;
    const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
    ic1eq = 2.0f * v1 - ic1eq;
    ic2eq = 2.0f * v2 - ic2eq;

    const float low = v2;
    const float band = v1;
    const float high = input - k * band - low;

    switch (type)
    {
        case Type::LP2: return low;
        case Type::HP2: return high;
        case Type::BP:  return k * band;                    // 0 dB at the centre
        case Type::BS:  return input - k * band;            // Notch
        case Type::PK:  return input + peakGain * k * band; // Bell boost
        case Type::LP1:
        case Type::HP1:
        case Type::Count:
        default:        return input;
    }
}
