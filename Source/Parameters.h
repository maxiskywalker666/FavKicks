#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs shared by the processor and the editor.
namespace ParamIds
{
    inline constexpr const char* model = "model";
    inline constexpr const char* tune = "tune";
    inline constexpr const char* decay = "decay";
    inline constexpr const char* pitchAmount = "pitchAmount";
    inline constexpr const char* pitchDecay = "pitchDecay";
    inline constexpr const char* click = "click";
    inline constexpr const char* tone = "tone";
    inline constexpr const char* drive = "drive";
    inline constexpr const char* level = "level";
    inline constexpr const char* velocity = "velocity";
    inline constexpr const char* compress = "compress";
    inline constexpr const char* bpm = "bpm";
    inline constexpr const char* kick707Mix = "kick707Mix";

    // Synth/sample blend for each synth model's sample slot
    inline constexpr const char* blend808 = "blend808";
    inline constexpr const char* blend909 = "blend909";
    inline constexpr const char* blend606 = "blend606";
    inline constexpr const char* blendCR78 = "blendCR78";

    // SAMPLE tab and saved tabs: blend between layer A (0) and layer B (1)
    inline constexpr const char* sampleBlend = "sampleBlend";

    // Blend parameter of a model, or nullptr if the model has no sample slot.
    const char* blendParamForModel (int modelIndex);
    inline constexpr const char* keyTracking = "keyTracking";
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
