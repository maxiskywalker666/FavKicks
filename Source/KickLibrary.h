#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>

#include "Dsp/KickSample.h"
#include "NoteLocks.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

// Sound settings of a kick: every lockable sound control, plus key tracking and loop sync.
namespace KickParams
{
    inline constexpr int keyTracking = NoteLocks::numParams;
    inline constexpr int loopSync = NoteLocks::numParams + 1;
    inline constexpr int numParams = NoteLocks::numParams + 2;

    const char* getParamId (int param);
}

// A complete kick: model, sound settings and samples. Layer A is the Sample model's first
// layer, or the sample layered with a synth model; layer B is the Sample model's second layer.
struct KickSettings
{
    static constexpr int kNumLayers = 2;

    int model = 0;
    std::array<float, KickParams::numParams> values {};
    std::array<std::shared_ptr<const KickSample>, kNumLayers> layers;
    std::array<juce::String, kNumLayers> layerNames;   // Original file names
    std::array<juce::File, kNumLayers> layerFiles;     // Where the layer was loaded from

    bool sameSoundAs (const KickSettings& other) const;

    // Model, values and layer file paths (for the session)
    juce::ValueTree toValueTree (const juce::Identifier& type) const;
    void loadValuesFrom (const juce::ValueTree& tree);   // Model and values only; missing values are kept
};

// The user's saved kicks (message thread only), stored in the application data folder and
// shared by every FavKicks instance. Each kick keeps what is on disk (saved) and what is being
// edited (current); "save" writes the current one, "revert" goes back to the saved one.
class KickLibrary
{
public:
    using Loader = std::function<std::shared_ptr<const KickSample> (const juce::File&)>;

    // User data folder of the plugin (kicks, patterns and model slots live in it)
    static juce::File getAppDataFolder();

    explicit KickLibrary (Loader loader);

    // defaults: settings of a new kick, for values an older file does not have
    void loadFromDisk (const KickSettings& defaults);

    int getNumKicks() const;
    juce::String getName (int index) const;
    juce::String getId (int index) const;
    int findById (const juce::String& id) const;   // -1 if unknown

    const KickSettings* getSaved (int index) const;
    KickSettings* getCurrent (int index);
    const KickSettings* getCurrent (int index) const;
    bool isModified (int index) const;   // Current differs from saved

    // Adds a kick and writes it to disk. Returns its index, or -1 on failure.
    int add (const juce::String& name, const KickSettings& settings);
    bool save (int index);
    void revert (int index);
    void remove (int index);
    void rename (int index, const juce::String& newName);

private:
    struct Kick
    {
        juce::String id;
        juce::String name;
        juce::int64 createdMs = 0;
        KickSettings saved;
        KickSettings current;
    };

    static juce::File getKicksFolder();
    static juce::String layerPrefix (int layer);
    bool isValidIndex (int index) const;
    bool writeLayer (const Kick& kick, int layer, const KickSample& sample, const juce::String& originalName, juce::File& written) const;
    bool writeInfo (const Kick& kick) const;
    bool writeKick (Kick& kick);   // Info and layers of kick.current, which becomes kick.saved

    Loader loadSample;
    std::vector<Kick> kicks;
};
