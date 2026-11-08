#include "KickCompressor.h"

#include "DspUtils.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr float kMakeupSmoothing = 0.002f;   // Per-sample glide of live makeup changes (about 10 ms)

    // The knob has two halves. 0 to 0.5: a classic punchy kick compressor, reaching
    // -18 dB / 4:1. 0.5 to 1: towards limiting, with a faster release, more makeup
    // and a harder clip, for a squashed, saturated techno kick.
    struct Setting
    {
        float thresholdDb;
        float ratio;
        float attackMs;
        float releaseMs;
        float makeupFraction;   // Share of the full-scale gain reduction given back
        float maxMakeupDb;
        float clipKnee;         // Soft clip starts here, output never exceeds 1
    };

    constexpr Setting kOff     {   0.0f,  1.0f, 12.0f, 120.0f, 0.8f,  0.0f, 0.8f };
    constexpr Setting kPunchy  { -18.0f,  4.0f, 12.0f, 120.0f, 0.8f, 12.0f, 0.8f };
    constexpr Setting kExtreme { -40.0f, 20.0f,  8.0f,  50.0f, 1.0f, 40.0f, 0.4f };

    constexpr float kKneeDb = 6.0f;

    float lerp (float a, float b, float t)
    {
        return a + (b - a) * t;
    }

    Setting interpolate (const Setting& a, const Setting& b, float t)
    {
        return { lerp (a.thresholdDb, b.thresholdDb, t), lerp (a.ratio, b.ratio, t),
                 lerp (a.attackMs, b.attackMs, t),       lerp (a.releaseMs, b.releaseMs, t),
                 lerp (a.makeupFraction, b.makeupFraction, t),
                 lerp (a.maxMakeupDb, b.maxMakeupDb, t), lerp (a.clipKnee, b.clipKnee, t) };
    }

    float softClip (float x, float knee)
    {
        const float magnitude = std::fabs (x);
        if (magnitude <= knee)
            return x;

        const float headroom = 1.0f - knee;
        const float clipped = knee + headroom * std::tanh ((magnitude - knee) / headroom);
        return std::copysign (clipped, x);
    }
}

void KickCompressor::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    setAmount (0.0f);
    reset();
}

void KickCompressor::setAmount (float amount)
{
    amount = std::clamp (amount, 0.0f, 1.0f);
    enabled = amount > 0.0f;

    const Setting setting = (amount <= 0.5f) ? interpolate (kOff, kPunchy, amount * 2.0f)
                                             : interpolate (kPunchy, kExtreme, (amount - 0.5f) * 2.0f);

    thresholdDb = setting.thresholdDb;
    ratio = setting.ratio;
    clipKnee = setting.clipKnee;
    attackCoeff = exponentialDecayCoeff (setting.attackMs, sampleRate);
    releaseCoeff = exponentialDecayCoeff (setting.releaseMs, sampleRate);

    // Gain reduction a full-scale signal would get, partly given back as makeup.
    const float fullScaleReductionDb = -thresholdDb * (1.0f - 1.0f / ratio);
    const float makeupDb = std::min (setting.makeupFraction * fullScaleReductionDb, setting.maxMakeupDb);
    makeupTarget = std::pow (10.0f, makeupDb / 20.0f);
}

void KickCompressor::reset()
{
    gainReductionDb = 0.0f;
    makeupGain = makeupTarget;
}

float KickCompressor::process (float input)
{
    if (! enabled)
        return input;

    // Gain computer with a soft knee
    const float levelDb = 20.0f * std::log10 (std::max (std::fabs (input), 1.0e-6f));
    const float overDb = levelDb - thresholdDb;
    const float slope = 1.0f - 1.0f / ratio;

    float targetReductionDb = 0.0f;
    if (overDb >= kKneeDb * 0.5f)
        targetReductionDb = slope * overDb;
    else if (overDb > -kKneeDb * 0.5f)
    {
        const float x = overDb + kKneeDb * 0.5f;
        targetReductionDb = slope * x * x / (2.0f * kKneeDb);
    }

    // Attack when reduction grows, release when it shrinks
    const float coeff = (targetReductionDb > gainReductionDb) ? attackCoeff : releaseCoeff;
    gainReductionDb = targetReductionDb + coeff * (gainReductionDb - targetReductionDb);

    makeupGain += (makeupTarget - makeupGain) * kMakeupSmoothing;
    const float gain = std::pow (10.0f, -gainReductionDb / 20.0f) * makeupGain;
    return softClip (input * gain, clipKnee);
}
