#pragma once

// Multimode filter modelled on the Digitakt's filter types:
// LP2 / HP2 (12 dB/oct), LP1 / HP1 (6 dB/oct), band-pass, band-stop and peak.
// Built on a topology-preserving state variable filter, so the cutoff can be
// modulated every sample without zipper noise or instability.
class MultiFilter
{
public:
    enum class Type
    {
        LP2 = 0,
        LP1,
        BP,
        HP1,
        HP2,
        BS,
        PK,
        Count
    };

    static const char* getTypeName (int typeIndex);

    // Linear gain at freqHz for the given settings (analog prototype, for displays).
    static float getMagnitude (int typeIndex, float cutoffHz, float resonance, float freqHz);

    void prepare (double sampleRate);
    void reset();

    // resonance 0..1. For PK, resonance also sets the boost.
    void setType (Type newType);
    void setCutoff (float cutoffHz, float resonance);
    float process (float input);

private:
    double sampleRate = 44100.0;
    Type type = Type::LP2;

    // State variable filter
    float g = 0.0f;
    float k = 1.414f;
    float a1 = 0.0f;
    float a2 = 0.0f;
    float a3 = 0.0f;
    float ic1eq = 0.0f;
    float ic2eq = 0.0f;
    float peakGain = 0.0f;

    // One-pole sections (LP1 / HP1)
    float onePoleCoeff = 0.0f;
    float onePoleState = 0.0f;
};
