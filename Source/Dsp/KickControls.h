#pragma once

#include "Envelope.h"
#include "KickModels.h"
#include "KickSample.h"

#include <memory>

// User-facing controls. Every control is relative to the selected model,
// so the default values always reproduce the model's original character.
struct KickControls
{
    KickModelId model = KickModelId::TR808;

    float tuneSemitones = 0.0f;        // -24..+24, offset from model pitch
    float decayScale = 1.0f;           // 0.25..4, multiplies model decay
    float pitchAmountScale = 1.0f;     // 0..3, multiplies pitch sweep depth (not exposed: model default)
    float pitchDecayScale = 1.0f;      // 0.25..4, multiplies pitch sweep time (not exposed: model default)
    float clickScale = 1.0f;           // 0..3, multiplies attack click level
    float toneOctaves = 0.0f;          // -3..+3, shifts lowpass cutoff
    float extraDrive = 0.0f;           // 0..1, added to model drive
    float levelDb = 0.0f;              // -36..+6
    float velocitySensitivity = 0.5f;  // 0..1 (not exposed)
    float compressAmount = 0.0f;       // 0..1, one-knob compressor (0 = bypass)
    bool keyTracking = false;          // Pitch follows MIDI note (reference: C1 = 36)

    // Amp envelope over the whole voice; the gate is the note length.
    // Defaults (no attack, full sustain, very long release) leave the kick untouched.
    Envelope::Settings ampEnvelope;

    // Multimode filter after the compressor, with its own envelope.
    int filterType = 0;                 // MultiFilter::Type
    float filterCutoffHz = 20000.0f;
    float filterResonance = 0.0f;       // 0..1
    float filterEnvAmount = 0.0f;       // -1..+1, scaled to +/- kFilterEnvOctaves
    Envelope::Settings filterEnvelope { 0.0f, 300.0f, 0.0f, 300.0f };

    // Loop: the kick restarts every loopLengthMs (0 = off), cut to that length.
    // loopReleaseMs is the time the repeats take to fade out (-60 dB); 0 = no fade.
    float loopLengthMs = 0.0f;
    float loopReleaseMs = 1000.0f;

    // Sample used by the Sample model (may be null). Owned and kept alive by the processor.
    std::shared_ptr<const KickSample> sample;
    std::shared_ptr<const KickSample> sampleB;   // Optional second layer of the Sample model
    float sampleMix = 0.0f;                      // 0 = sample only, 1 = sampleB only

    // Samples used by models flagged usesBuiltInSample (the 707: kick 1 and kick 2; the LinnDrum: A only),
    // kept alive by the processor. builtInMix crossfades them: 0 = A only, 1 = B only.
    std::shared_ptr<const KickSample> builtInSampleA;
    std::shared_ptr<const KickSample> builtInSampleB;
    float builtInMix = 0.0f;

    // Synth models: optional user sample layered with the synthesis.
    // layerMix crossfades them: 0 = synth only, 1 = sample only.
    std::shared_ptr<const KickSample> layerSample;
    float layerMix = 0.0f;
};
