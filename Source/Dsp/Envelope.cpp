#include "Envelope.h"

#include "DspUtils.h"

#include <algorithm>

namespace
{
    constexpr float kSilence = 1.0e-5f;    // About -100 dB: the release is over
    constexpr float kLn1000 = 6.9078f;     // Time constants span 60 dB
}

void Envelope::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    setSettings (settings);
    reset();
}

void Envelope::setSettings (const Settings& newSettings)
{
    settings = newSettings;
    settings.sustain = std::clamp (settings.sustain, 0.0f, 1.0f);

    const double attackSamples = static_cast<double> (settings.attackMs) * 0.001 * sampleRate;
    attackIncrement = attackSamples >= 1.0 ? static_cast<float> (1.0 / attackSamples) : 1.0f;
    decayCoeff = exponentialDecayCoeff (std::max (0.1f, settings.decayMs) / kLn1000, sampleRate);
    releaseCoeff = exponentialDecayCoeff (std::max (0.1f, settings.releaseMs) / kLn1000, sampleRate);
}

void Envelope::noteOn()
{
    // Zero attack starts at full level on the very first sample.
    stage = Stage::Attack;
    value = attackIncrement >= 1.0f ? 1.0f : 0.0f;
    if (value >= 1.0f)
        stage = Stage::Decay;
}

void Envelope::noteOff()
{
    if (stage != Stage::Idle)
        stage = Stage::Release;
}

void Envelope::reset()
{
    stage = Stage::Idle;
    value = 0.0f;
}

float Envelope::next()
{
    const float current = value;

    switch (stage)
    {
        case Stage::Idle:
            break;

        case Stage::Attack:
            value += attackIncrement;
            if (value >= 1.0f)
            {
                value = 1.0f;
                stage = Stage::Decay;
            }
            break;

        case Stage::Decay:
            value = settings.sustain + (value - settings.sustain) * decayCoeff;
            if (value - settings.sustain < kSilence)
            {
                value = settings.sustain;
                stage = Stage::Sustain;
            }
            break;

        case Stage::Sustain:
            value = settings.sustain;
            break;

        case Stage::Release:
            value *= releaseCoeff;
            if (value < kSilence)
                reset();
            break;
    }

    return current;
}

bool Envelope::isActive() const
{
    // A held sustain of zero is silent too.
    return stage != Stage::Idle && ! (stage == Stage::Sustain && value <= 0.0f);
}

float Envelope::getValue() const
{
    return value;
}
