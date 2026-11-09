#include "Parameters.h"

#include <cmath>

#include "Dsp/KickModels.h"
#include "Dsp/MultiFilter.h"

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

    juce::NormalisableRange<float> timeRange (float minMs, float maxMs, float centreMs)
    {
        juce::NormalisableRange<float> range (minMs, maxMs, 0.1f);
        range.setSkewForCentre (centreMs);
        return range;
    }

    juce::AudioParameterFloatAttributes timeAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withLabel ("ms")
            .withStringFromValueFunction ([] (float ms, int)
            {
                return ms < 1000.0f ? juce::String (juce::roundToInt (ms)) + " ms" : juce::String (ms / 1000.0f, 2) + " s";
            })
            .withValueFromStringFunction ([] (const juce::String& text)
            {
                const float value = parseNumber (text);
                return text.containsIgnoreCase ("ms") || ! text.containsIgnoreCase ("s") ? value : value * 1000.0f;
            });
    }

    juce::AudioParameterFloatAttributes percentAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float value, int) { return juce::String (juce::roundToInt (value * 100.0f)) + "%"; })
            .withValueFromStringFunction ([] (const juce::String& text) { return parseNumber (text) / 100.0f; });
    }

    juce::AudioParameterFloatAttributes signedPercentAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float value, int)
            {
                const int percent = juce::roundToInt (value * 100.0f);
                return (percent > 0 ? "+" : "") + juce::String (percent) + "%";
            })
            .withValueFromStringFunction ([] (const juce::String& text) { return parseNumber (text) / 100.0f; });
    }

    juce::AudioParameterFloatAttributes frequencyAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withLabel ("Hz")
            .withStringFromValueFunction ([] (float hz, int)
            {
                return hz < 1000.0f ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000.0f, hz < 10000.0f ? 2 : 1) + " kHz";
            })
            .withValueFromStringFunction ([] (const juce::String& text)
            {
                const float value = parseNumber (text);
                return text.containsIgnoreCase ("k") ? value * 1000.0f : value;
            });
    }

    juce::AudioParameterFloatAttributes amountAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float value, int) { return juce::String (value, 2); })
            .withValueFromStringFunction (parseNumber);
    }
}

namespace
{
    struct LoopDivisionSpec
    {
        const char* name;
        double beats;
    };

    const LoopDivisionSpec kLoopDivisions[] =
    {
        // Straight, triplet (T) and dotted (3/x) values, in quarter notes
        { "1/128", 0.03125 },
        { "1/64",  0.0625 },
        { "1/32T", 0.125 * 2.0 / 3.0 },
        { "1/32",  0.125 },
        { "1/16T", 0.25 * 2.0 / 3.0 },
        { "3/64",  0.1875 },
        { "1/16",  0.25 },
        { "1/8T",  0.5 * 2.0 / 3.0 },
        { "3/32",  0.375 },
        { "1/8",   0.5 },
        { "1/4T",  2.0 / 3.0 },
        { "3/16",  0.75 },
        { "1/4",   1.0 },
        { "1/2T",  4.0 / 3.0 },
        { "3/8",   1.5 },
        { "1/2",   2.0 },
        { "3/4",   3.0 }
    };

    constexpr int kNumLoopDivisions = static_cast<int> (sizeof (kLoopDivisions) / sizeof (kLoopDivisions[0]));
}

int LoopDivisions::getNumChoices()
{
    return kNumLoopDivisions + 1;
}

int LoopDivisions::getOffIndex()
{
    return kNumLoopDivisions;
}

const char* LoopDivisions::getName (int index)
{
    return (index >= 0 && index < kNumLoopDivisions) ? kLoopDivisions[index].name : "off";
}

double LoopDivisions::getBeats (int index)
{
    return (index >= 0 && index < kNumLoopDivisions) ? kLoopDivisions[index].beats : 0.0;
}

int LoopDivisions::findNearest (double lengthMs, double bpm)
{
    // Compared on a log scale: halving the length is the same step everywhere.
    const double beats = lengthMs * bpm / 60000.0;
    int best = 0;
    double bestDistance = 1.0e9;
    for (int i = 0; i < kNumLoopDivisions; ++i)
    {
        const double distance = std::abs (std::log2 (beats / kLoopDivisions[i].beats));
        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = i;
        }
    }
    return best;
}

const char* ParamIds::blendParamForModel (int modelIndex)
{
    switch (static_cast<KickModelId> (modelIndex))
    {
        case KickModelId::TR808: return blend808;
        case KickModelId::TR909: return blend909;
        case KickModelId::TR606: return blend606;
        case KickModelId::LinnDrum:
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

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::compress, 1 }, "Compress",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, amountAttributes()));

    // Amp envelope. The defaults (no attack, full sustain, longest release) leave the kick as it is.
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::ampAttack, 1 }, "Amp Attack",
        timeRange (0.0f, 2000.0f, 100.0f), 0.0f, timeAttributes()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::ampDecay, 1 }, "Amp Decay",
        timeRange (1.0f, 4000.0f, 300.0f), 500.0f, timeAttributes()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::ampSustain, 1 }, "Amp Sustain",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f, percentAttributes()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::ampRelease, 1 }, "Amp Release",
        timeRange (1.0f, 10000.0f, 500.0f), 10000.0f, timeAttributes()));

    // Filter (Digitakt-style types). Default: open low-pass, which is bypassed.
    StringArray filterTypes;
    for (int i = 0; i < static_cast<int> (MultiFilter::Type::Count); ++i)
        filterTypes.add (MultiFilter::getTypeName (i));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIds::filterType, 1 }, "Filter Type", filterTypes, 0));

    NormalisableRange<float> freqRange (20.0f, 20000.0f);
    freqRange.setSkewForCentre (632.0f);   // Logarithmic feel: 20 Hz .. 20 kHz
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::filterFreq, 1 }, "Filter Freq",
        freqRange, 20000.0f, frequencyAttributes()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::filterReso, 1 }, "Filter Reso",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttributes()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::filterEnv, 1 }, "Filter Env Depth",
        NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f, signedPercentAttributes()));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::filterAttack, 1 }, "Filter Attack",
        timeRange (0.0f, 2000.0f, 100.0f), 0.0f, timeAttributes()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::filterDecay, 1 }, "Filter Decay",
        timeRange (1.0f, 4000.0f, 300.0f), 300.0f, timeAttributes()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::filterSustain, 1 }, "Filter Sustain",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttributes()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::filterRelease, 1 }, "Filter Release",
        timeRange (1.0f, 10000.0f, 500.0f), 300.0f, timeAttributes()));

    // Loop: restart the kick every n ms (top of the range = off), repeats fade over Loop Release
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::loopLength, 1 }, "Loop",
        timeRange (5.0f, ParamIds::loopLengthOffMs, 80.0f), ParamIds::loopLengthOffMs,
        juce::AudioParameterFloatAttributes()
            .withLabel ("ms")
            .withStringFromValueFunction ([] (float ms, int)
            {
                if (ms >= ParamIds::loopLengthOffMs - 0.05f)
                    return juce::String ("off");
                return ms < 1000.0f ? juce::String (juce::roundToInt (ms)) + " ms" : juce::String (ms / 1000.0f, 2) + " s";
            })
            .withValueFromStringFunction ([] (const juce::String& text)
            {
                if (text.trim().equalsIgnoreCase ("off"))
                    return ParamIds::loopLengthOffMs;
                const float value = parseNumber (text);
                return text.containsIgnoreCase ("ms") || ! text.containsIgnoreCase ("s") ? value : value * 1000.0f;
            })));
    // Synced loop: the length is a note division of the current tempo instead of Loop (ms)
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIds::loopSync, 1 }, "Loop Sync", false));
    StringArray loopDivisionNames;
    for (int i = 0; i < LoopDivisions::getNumChoices(); ++i)
        loopDivisionNames.add (LoopDivisions::getName (i));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIds::loopDivision, 1 }, "Loop Division",
        loopDivisionNames, LoopDivisions::getOffIndex()));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::loopRelease, 1 }, "Loop Release",
        timeRange (10.0f, ParamIds::loopReleaseOffMs, 800.0f), 1000.0f,
        juce::AudioParameterFloatAttributes()
            .withLabel ("ms")
            .withStringFromValueFunction ([] (float ms, int)
            {
                if (ms >= ParamIds::loopReleaseOffMs - 0.05f)
                    return juce::String ("off");
                return ms < 1000.0f ? juce::String (juce::roundToInt (ms)) + " ms" : juce::String (ms / 1000.0f, 2) + " s";
            })
            .withValueFromStringFunction ([] (const juce::String& text)
            {
                if (text.trim().equalsIgnoreCase ("off"))
                    return ParamIds::loopReleaseOffMs;
                const float value = parseNumber (text);
                return text.containsIgnoreCase ("ms") || ! text.containsIgnoreCase ("s") ? value : value * 1000.0f;
            })));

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
        NormalisableRange<float> (40.0f, 300.0f, 0.01f), 128.0f,
        AudioParameterFloatAttributes()
            .withLabel ("BPM")
            .withStringFromValueFunction ([] (float value, int) { return juce::String (value, 2); })
            .withValueFromStringFunction (parseNumber)));

    // Master output volume (header knob): applied after everything, not saved with the kicks
    NormalisableRange<float> volumeRange (ParamIds::volumeOffDb, 6.0f, 0.1f);
    volumeRange.setSkewForCentre (-12.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::volume, 1 }, "Volume",
        volumeRange, 0.0f,
        AudioParameterFloatAttributes()
            .withLabel ("dB")
            .withStringFromValueFunction ([] (float value, int)
            {
                if (value <= ParamIds::volumeOffDb + 0.05f)
                    return juce::String ("-inf");
                return formatSigned (value, "dB");
            })
            .withValueFromStringFunction ([] (const juce::String& text)
            {
                if (text.containsIgnoreCase ("inf"))
                    return ParamIds::volumeOffDb;
                return parseNumber (text);
            })));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIds::mute, 1 }, "Mute", false));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIds::keyTracking, 1 }, "Key Tracking", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIds::noteLocks, 1 }, "P-Lock", false));

    // Step sequencer (16 sixteenth-note steps)
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { ParamIds::seqLength, 1 }, "Steps", 1, 64, 16));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIds::seqShuffle, 1 }, "Shuffle",
        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f, percentAttributes()));

    return layout;
}
