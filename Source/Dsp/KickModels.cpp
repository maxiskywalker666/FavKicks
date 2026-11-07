#include "KickModels.h"

namespace
{
    // Order must match KickModelId.
    const KickModelSpec kModelSpecs[] =
    {
        // 808-style: bridged-T sine, long boomy decay, tiny pitch drop, soft pulse click.
        { "808",   49.0f, 0.00f,  4.0f, 18.0f, 900.0f, ClickType::Pulse,          0.35f, 0.8f,  80.0f, 2500.0f, 0.10f, 0, 0.0f,     1.00f, false },

        // 909-style: VCO with strong pitch sweep, waveshaped body, noise + pulse attack.
        { "909",   55.0f, 0.40f, 20.0f, 28.0f, 500.0f, ClickType::PulseAndNoise,  0.55f, 3.5f, 1200.0f, 7000.0f, 0.35f, 0, 0.0f,    0.90f, false },

        // 606-style: short, tight, slightly higher pitch, clicky pulse.
        { "606",   62.0f, 0.05f,  7.0f, 10.0f, 220.0f, ClickType::Pulse,          0.60f, 0.6f, 150.0f, 4000.0f, 0.15f, 0, 0.0f,     1.00f, false },

        // LinnDrum: plays the embedded sample of the original machine (Resources/Samples/LinnDrum-Kick.wav).
        { "LinnDrum", 0.0f, 0.00f, 12.0f, 15.0f,  0.0f, ClickType::PulseAndNoise,  0.50f, 2.0f, 800.0f, 20000.0f, 0.00f, 0, 0.0f,  1.00f, true },

        // 707: plays the embedded sample of the original machine (Resources/Samples/TR707-Kick.wav).
        { "707",     0.0f, 0.00f, 12.0f, 15.0f,   0.0f, ClickType::PulseAndNoise,  0.50f, 2.0f, 800.0f, 20000.0f, 0.00f, 0, 0.0f,  1.00f, true },

        // Sample mode: neutral settings so the default controls leave the sample untouched.
        // pitchEnvSemitones and clickLevel are the values reached at x2 on their knobs (x1 = off).
        { "Sample",  0.0f, 0.00f, 12.0f, 15.0f,   0.0f, ClickType::PulseAndNoise,  0.50f, 2.0f, 800.0f, 20000.0f, 0.00f, 0, 0.0f,  1.00f, false }
    };

    static_assert (sizeof (kModelSpecs) / sizeof (kModelSpecs[0]) == static_cast<int> (KickModelId::Count),
                   "Model table must match KickModelId");
}

int getNumKickModels()
{
    return static_cast<int> (KickModelId::Count);
}

const KickModelSpec& getKickModelSpec (KickModelId id)
{
    return getKickModelSpec (static_cast<int> (id));
}

const KickModelSpec& getKickModelSpec (int index)
{
    if (index < 0 || index >= getNumKickModels())
        index = 0;

    return kModelSpecs[index];
}
