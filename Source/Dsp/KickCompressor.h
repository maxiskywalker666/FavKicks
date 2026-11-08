#pragma once

// One-knob compressor tuned for electronic music kicks.
//
// The amount (0..1) moves threshold, ratio, timing and clipping together:
// up to 0.5 a punchy kick compressor, beyond that a squashing limiter with a hard clip.
// The attack lets the click through, the release brings the body and tail up,
// and a soft clipper catches the transient that passes before the attack.
// Amount 0 is a true bypass.
class KickCompressor
{
public:
    void prepare (double sampleRate);
    void setAmount (float amount);
    void reset();
    float process (float input);

private:
    double sampleRate = 44100.0;
    bool enabled = false;

    float thresholdDb = 0.0f;
    float ratio = 1.0f;
    float makeupGain = 1.0f;
    float makeupTarget = 1.0f;   // Live amount changes glide to it (no zipper noise)
    float clipKnee = 0.8f;
    float attackCoeff = 0.0f;
    float releaseCoeff = 0.0f;

    float gainReductionDb = 0.0f;   // Smoothed, >= 0
};
