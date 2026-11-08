#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>

#include "Dsp/KickSample.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

// The SAMPLE tab and the user's saved tabs (message thread only).
//
// Each tab holds two layers, A and B, blended by a fader. The SAMPLE tab is a scratch
// area kept with the session; "save as tab" turns it into a named tab stored in the
// user's application data folder, reloaded by every FavKicks instance until deleted.
// Layers of a saved tab can be replaced at any time (for example to add layer B later).
class SampleTabs
{
public:
    using Loader = std::function<std::shared_ptr<const KickSample> (const juce::File&)>;

    static constexpr int kScratch = -1;   // Index of the SAMPLE tab
    static constexpr int kNumLayers = 2;  // A and B

    // User data folder of the plugin (tabs and model slots live in it)
    static juce::File getAppDataFolder();

    explicit SampleTabs (Loader loader);

    void loadSavedTabsFromDisk();

    // Active tab: kScratch or the index of a saved tab
    int getActive() const;
    void setActive (int tabIndex);

    int getNumSaved() const;
    juce::String getSavedName (int tabIndex) const;
    juce::String getSavedId (int tabIndex) const;
    int findSavedById (const juce::String& id) const;

    // Layers of the active tab. Loading into a saved tab updates its copy on disk.
    bool loadLayer (int layer, const juce::File& file);
    std::shared_ptr<const KickSample> getLayer (int layer) const;
    juce::String getLayerName (int layer) const;

    // Same, for any tab (kScratch or a saved index); null / empty for an unknown index
    std::shared_ptr<const KickSample> getLayerOf (int tabIndex, int layer) const;
    juce::String getLayerNameOf (int tabIndex, int layer) const;
    float getBlendOf (int tabIndex) const;

    // Original files of the SAMPLE tab, stored with the session
    juce::File getScratchFile (int layer) const;

    // Blend between A (0) and B (1) of the active tab. Saved tabs remember theirs.
    float getBlend() const;
    void setBlend (float newBlend);

    // Note locks of the active saved tab (an invalid tree for the SAMPLE tab, whose locks
    // live in the session). Setting them on a saved tab writes them to disk.
    juce::ValueTree getLocks() const;
    void setLocks (const juce::ValueTree& newLocks);

    // Saves the active tab (the SAMPLE tab, or a copy of a saved tab) as a new tab, with the
    // given note locks. Returns its index, or -1 on failure.
    int saveActiveAs (const juce::String& name, const juce::ValueTree& locks);
    void deleteSaved (int tabIndex);
    void renameSaved (int tabIndex, const juce::String& newName);

private:
    struct Tab
    {
        juce::String id;
        juce::String name;
        juce::int64 createdMs = 0;
        std::array<std::shared_ptr<const KickSample>, kNumLayers> layers;
        std::array<juce::String, kNumLayers> layerNames;   // Original file names
        std::array<juce::File, kNumLayers> layerFiles;     // Scratch: original files; saved: copies
        float blend = 0.0f;
        juce::ValueTree locks;   // Note locks (saved tabs only)
    };

    static juce::File getTabsFolder();
    static juce::String layerPrefix (int layer);
    Tab& activeTab();
    const Tab& activeTab() const;
    const Tab* findTab (int tabIndex) const;
    bool storeLayer (Tab& tab, int layer, const KickSample& sample, const juce::String& originalName);
    void writeTabInfo (const Tab& tab) const;

    Loader loadSample;
    Tab scratch;
    std::vector<Tab> saved;
    int active = kScratch;
};
