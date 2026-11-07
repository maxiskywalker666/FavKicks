#include "Parameters.h"

#include "Dsp/KickModels.h"

namespace
{
    // Range with a centre value at the midpoint of the knob (used for x0.25..x4 scales).
    juce::NormalisableRange<float> scaleRange (float minValue, float maxValue)
    {
        juce::NormalisableRange<float> range (minValue, maxValue);
        range.setSkewForCentre (1.0f);
        return range;
    }

    juce::String formatScale (float value, int)
    {
        return "x" + juce::String (value, 2);
    }

    juce::String formatSigned (float value, const char* unit)
    {
        return (value > 0.0f ? "+" : "") + juce::String (value, 1) + " " + unit;
    }

    // Reads back typed values: ignores prefixes and units such as "x", "st" or "dB".
    float parseNumber (const juce::String& text)
    {
        return text.retainCharacters ("0123456789.-+").getFloatValue();
    }

    juce::AudioParameterFloatAttributes scaleAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction (formatScale)
            .withValueFromStringFunction (parseNumber);
    }

    juce::AudioParameterFloatAttributes unitAttributes (const char* unit, bool showSign)
    {
        return juce::AudioParameterFloatAttributes()
            .withLabel (unit)
            .withStringFromValueFunction ([unit, showSign] (float value, int)
            {
                return showSign ? formatSigned (value, unit) : juce::String (value, 1) + " " + unit;
            })
            .withValueFromStringFunction (parseNumber);
    }

    juce::AudioParameterFloatAttributes amountAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float value, int) { return juce::String (value, 2); })
            .withValueFromStringFunction (parseNumber);
    }
}

const char* ParamIds::blendParamForModel (int modelIndex)
{
    switch (static_cast<KickModelId> (modelIndex))
    {
        case KickModelId::TR808: return blend808;
        case KickModelId::TR909: return blend909;
        case KickModelId::TR606: return blend606;
        case KickModelId::CR78:  return blendCR78;
        case KickModelId::TR707:
        case KickModelId::Sample:
        case KickModelId::Count:
        default:                 return nullptr;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    StringArray modelNames;
    for (int i = 0; i < getNumKickModels(); ++i)
        modelNames.add (getKickModelSpec (i).name);

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIds::model, 1 }, "Model", modelNames, 0));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::tune, 1 }, "Tune",
        NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
        unitAttributes ("st", true)));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::decay, 1 }, "Decay",
        scaleRange (0.25f, 4.0f), 1.0f,
        scaleAttributes()));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::pitchAmount, 1 }, "Pitch Amount",
        scaleRange (0.0f, 3.0f), 1.0f,
        scaleAttributes()));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::pitchDecay, 1 }, "Pitch Decay",
        scaleRange (0.25f, 4.0f), 1.0f,
        scaleAttributes()));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::click, 1 }, "Click",
        scaleRange (0.0f, 3.0f), 1.0f,
        scaleAttributes()));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::tone, 1 }, "Tone",
        NormalisableRange<float> (-3.0f, 3.0f, 0.01f), 0.0f,
        unitAttributes ("oct", true)));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::drive, 1 }, "Drive",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, amountAttributes()));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::level, 1 }, "Level",
        NormalisableRange<float> (-36.0f, 6.0f, 0.1f), 0.0f,
        unitAttributes ("dB", false)));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::velocity, 1 }, "Velocity Sens",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, amountAttributes()));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::compress, 1 }, "Compress",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, amountAttributes()));

    // 707 only: crossfade between the machine's kick 1 (0) and kick 2 (1)
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::kick707Mix, 1 }, "707 Kick 1/2",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, amountAttributes()));

    // Synth models: crossfade between the synthesis (0) and the model's loaded sample (1)
    for (int model = 0; model < getNumKickModels(); ++model)
        if (const char* id = ParamIds::blendParamForModel (model))
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 },
                juce::String (getKickModelSpec (model).name) + " Synth/Sample",
                NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, amountAttributes()));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::sampleBlend, 1 }, "Sample A/B",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, amountAttributes()));

    // Tempo of the built-in 4/4 player (not a sound parameter)
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::bpm, 1 }, "BPM",
        NormalisableRange<float> (40.0f, 300.0f, 1.0f), 128.0f,
        AudioParameterFloatAttributes()
            .withLabel ("BPM")
            .withStringFromValueFunction ([] (float value, int) { return juce::String (juce::roundToInt (value)); })
            .withValueFromStringFunction (parseNumber)));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIds::keyTracking, 1 }, "Key Tracking", false));

    return layout;
}
