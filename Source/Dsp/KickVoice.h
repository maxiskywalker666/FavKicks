#pragma once

#include "DspUtils.h"
#include "Envelope.h"
#include "KickCompressor.h"
#include "MultiFilter.h"
#include "KickControls.h"

#include <memory>

// One kick hit. Controls are captured at trigger time, like a drum machine voice.
class KickVoice
{
public:
    void prepare (double sampleRate);
    void trigger (const KickControls& controls, float velocity, int midiNote);
    void beginFastRelease();
    void noteOff (int midiNote);   // Starts the release of the envelopes if this voice plays the note

    // Live timbre changes (tone, drive, compress, level, filter) while the voice plays,
    // except for the controls locked at trigger time.
    void updateTimbre (const KickControls& live);
    bool isActive() const;

    // Adds the voice output into the buffer.
    void render (float* output, int numSamples);

private:
    // Body set-up, called by trigger(). Return false if the voice cannot play.
    bool setUpSynthBody (const KickModelSpec& spec, const KickControls& controls, float semitoneOffset);
    bool setUpSampleBody (const KickModelSpec& spec, const KickControls& controls, float semitoneOffset);
    void setUpLayer (const KickControls& controls, float semitoneOffset);
    float nextLayerSample();

    void restartBody();   // Loop: plays the kick again from the start

    float renderSample();
    float nextSynthBody();
    float nextSampleBody();
    static float readSample (const KickSample& source, double position);

    double sampleRate = 44100.0;
    float maxFreqHz = 20000.0f;   // Keeps the sweep below Nyquist
    bool active = false;
    bool sampleMode = false;

    // Pitch envelope (shared by both body types)
    float pitchEnvSemitones = 0.0f;
    float pitchEnv = 0.0f;
    float pitchEnvCoeff = 0.0f;

    // Synth body oscillator
    double phase = 0.0;
    float baseFreqHz = 50.0f;
    float shapeAmount = 1.0f;
    float shapeNormalise = 1.0f;

    // Sample body playback (sampleB is optional and mixed with sample)
    std::shared_ptr<const KickSample> sample;
    std::shared_ptr<const KickSample> sampleB;
    float sampleGainA = 1.0f;
    float sampleGainB = 0.0f;
    double positionScaleB = 1.0;   // Converts positions in sample's frames to sampleB's frames
    double playLength = 0.0;       // In sample's frames: the longer of the two
    double samplePosition = 0.0;
    double sampleIncrement = 1.0;
    bool sampleFinished = false;

    // Sample layered under a synth body (synth models only)
    std::shared_ptr<const KickSample> layer;
    float layerGain = 0.0f;
    float synthGain = 1.0f;
    double layerPosition = 0.0;
    double layerIncrement = 1.0;
    float layerEnv = 1.0f;
    float layerEnvCoeff = 1.0f;
    bool layerFinished = true;

    // Amplitude
    float ampEnv = 0.0f;
    float ampCoeff = 0.0f;
    int attackSamples = 1;
    int sampleCounter = 0;

    // Click
    ClickType clickType = ClickType::Pulse;
    float clickLevel = 0.0f;
    float clickEnv = 0.0f;
    float clickCoeff = 0.0f;
    OnePoleHighpass clickHighpass;
    WhiteNoise noise;

    // Output stage
    SvfLowpass toneFilter;
    bool toneEnabled = true;
    bool driveEnabled = true;
    float driveGain = 1.0f;
    float driveNormalise = 1.0f;
    int lofiBits = 0;
    float lofiLevels = 0.0f;
    float lofiPhaseIncrement = 1.0f;
    float lofiPhase = 1.0f;
    float lofiHeld = 0.0f;
    KickCompressor compressor;

    // Filter and amp envelope
    MultiFilter filter;
    Envelope filterEnvelope;
    Envelope ampEnvelope;
    bool filterEnabled = false;
    float filterCutoffHz = 20000.0f;
    float filterResonance = 0.0f;
    float filterEnvOctaves = 0.0f;
    int filterUpdateCounter = 0;
    int playingNote = -1;

    float outputGain = 1.0f;
    float outputGainTarget = 1.0f;    // Smoothed towards by outputGain
    float driveGainTarget = 1.0f;     // Live drive changes glide (no zipper noise)
    float driveNormaliseTarget = 1.0f;
    float toneCutoffHz = 20000.0f;    // Current tone cutoff, gliding to toneCutoffTarget
    float toneCutoffTarget = 20000.0f;
    float filterCutoffTarget = 20000.0f;   // filterCutoffHz glides to it
    float filterResonanceTarget = 0.0f;    // filterResonance glides to it
    int toneUpdateCounter = 0;
    float velocityGain = 1.0f;
    const KickModelSpec* voiceSpec = nullptr;
    std::uint32_t lockedTimbre = 0;
    float currentToneOctaves = 0.0f;
    float currentExtraDrive = 0.0f;
    float currentCompress = 0.0f;
    float currentLevelDb = 0.0f;
    int currentFilterType = 0;

    // Loop
    bool loopEnabled = false;
    int loopLengthSamples = 0;
    int loopFadeSamples = 1;   // Fade-out before each restart, avoids a click
    int loopCounter = 0;
    float loopGain = 1.0f;
    float loopGainCoeff = 1.0f;

    // Voice stealing fade-out
    bool releasing = false;
    float releaseGain = 1.0f;
    float releaseCoeff = 0.0f;
};
