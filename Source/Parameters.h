#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs shared by the processor and the editor.
namespace ParamIds
{
    inline constexpr const char* model = "model";
    inline constexpr const char* tune = "tune";
    inline constexpr const char* decay = "decay";
    inline constexpr const char* click = "click";
    inline constexpr const char* tone = "tone";
    inline constexpr const char* drive = "drive";
    inline constexpr const char* level = "level";
    inline constexpr const char* compress = "compress";

    // Amp envelope (gate = note length)
    inline constexpr const char* ampAttack = "ampAttack";
    inline constexpr const char* ampDecay = "ampDecay";
    inline constexpr const char* ampSustain = "ampSustain";
    inline constexpr const char* ampRelease = "ampRelease";

    // Multimode filter and its envelope
    inline constexpr const char* filterType = "filterType";
    inline constexpr const char* filterFreq = "filterFreq";
    inline constexpr const char* filterReso = "filterReso";
    inline constexpr const char* filterEnv = "filterEnv";
    inline constexpr const char* filterAttack = "filterAttack";
    inline constexpr const char* filterDecay = "filterDecay";
    inline constexpr const char* filterSustain = "filterSustain";
    inline constexpr const char* filterRelease = "filterRelease";
    inline constexpr const char* loopLength = "loopLength";
    inline constexpr const char* loopRelease = "loopRelease";
    inline constexpr const char* loopSync = "loopSync";
    inline constexpr const char* loopDivision = "loopDivision";
    inline constexpr float loopLengthOffMs = 670.0f;     // Loop knob fully clockwise: loop off (just above 1/4 at 90 BPM)
    inline constexpr float loopReleaseOffMs = 10000.0f;  // Loop release at the top: no fade (infinite)
    inline constexpr const char* bpm = "bpm";
    inline constexpr const char* volume = "volume";             // Master output volume (dB), not part of a kick
    inline constexpr float volumeOffDb = -60.0f;                // Volume knob fully down: silence
    inline constexpr const char* mute = "mute";                 // Master mute (M square in the header)
    inline constexpr const char* kick707Mix = "kick707Mix";

    // Synth/sample blend for each synth model's sample slot
    inline constexpr const char* blend808 = "blend808";
    inline constexpr const char* blend909 = "blend909";
    inline constexpr const char* blend606 = "blend606";

    // SAMPLE tab and saved tabs: blend between layer A (0) and layer B (1)
    inline constexpr const char* sampleBlend = "sampleBlend";

    // Blend parameter of a model, or nullptr if the model has no sample slot.
    const char* blendParamForModel (int modelIndex);
    inline constexpr const char* keyTracking = "keyTracking";
    inline constexpr const char* noteLocks = "noteLocks";
    inline constexpr const char* seqLength = "seqLength";     // Step sequencer: number of steps (1..64)
    inline constexpr const char* seqShuffle = "seqShuffle";   // Step sequencer: shuffle (0..1)   // P-LOCK: each MIDI note plays its own locked variation
}

// Note divisions of the synced loop, shortest first. The last choice is "off".
namespace LoopDivisions
{
    int getNumChoices();                    // Divisions plus "off"
    int getOffIndex();
    const char* getName (int index);
    double getBeats (int index);            // Length in quarter notes
    int findNearest (double lengthMs, double bpm);   // Nearest division to a free length (never "off")
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
