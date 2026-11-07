#pragma once

// ADSR envelope (0..1). Linear attack, exponential decay and release.
// Times are the time to reach the target (decay/release: to within -60 dB of it).
class Envelope
{
public:
    struct Settings
    {
        float attackMs = 0.0f;
        float decayMs = 500.0f;
        float sustain = 1.0f;     // 0..1
        float releaseMs = 10000.0f;
    };

    void prepare (double sampleRate);
    void setSettings (const Settings& newSettings);

    void noteOn();
    void noteOff();
    void reset();

    float next();
    bool isActive() const;
    float getValue() const;

private:
    enum class Stage { Idle, Attack, Decay, Sustain, Release };

    double sampleRate = 44100.0;
    Settings settings;
    Stage stage = Stage::Idle;
    float value = 0.0f;
    float attackIncrement = 1.0f;
    float decayCoeff = 0.0f;
    float releaseCoeff = 0.0f;
};
