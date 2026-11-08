#include "SampleTabs.h"

#include <algorithm>

namespace
{
    constexpr const char* kInfoFileName = "tab.xml";
    constexpr const char* kInfoTag = "KickLabTab";   // Kept from the KickLab days so existing tabs load
}

SampleTabs::SampleTabs (Loader loader)
    : loadSample (std::move (loader))
{
}

juce::File SampleTabs::getAppDataFolder()
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif

    // The plugin used to be called KickLab: move its saved tabs and slots over once.
    const auto folder = base.getChildFile ("FavKicks");
    const auto oldFolder = base.getChildFile ("KickLab");
    if (! folder.exists() && oldFolder.isDirectory())
        oldFolder.moveFileTo (folder);

    return folder;
}

juce::File SampleTabs::getTabsFolder()
{
    return getAppDataFolder().getChildFile ("Tabs");
}

juce::String SampleTabs::layerPrefix (int layer)
{
    // Layer files are stored as "A__<original name>" and "B__<original name>"
    return layer == 0 ? "A__" : "B__";
}

void SampleTabs::loadSavedTabsFromDisk()
{
    saved.clear();

    for (const auto& entry : juce::RangedDirectoryIterator (getTabsFolder(), false, "*", juce::File::findDirectories))
    {
        const auto folder = entry.getFile();
        const auto info = juce::XmlDocument::parse (folder.getChildFile (kInfoFileName));
        if (info == nullptr || ! info->hasTagName (kInfoTag))
            continue;

        Tab tab;
        tab.id = folder.getFileName();
        tab.name = info->getStringAttribute ("name", tab.id);
        tab.createdMs = info->getStringAttribute ("created").getLargeIntValue();
        tab.blend = static_cast<float> (info->getDoubleAttribute ("blend", 0.0));
        if (auto* locksXml = info->getChildByName ("NoteLocks"))
            tab.locks = juce::ValueTree::fromXml (*locksXml);

        for (int layer = 0; layer < kNumLayers; ++layer)
        {
            for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, layerPrefix (layer) + "*"))
            {
                if (auto sample = loadSample (file))
                {
                    const auto index = static_cast<size_t> (layer);
                    tab.layers[index] = sample;
                    tab.layerFiles[index] = file;
                    tab.layerNames[index] = file.getFileName().fromFirstOccurrenceOf ("__", false, false);
                    break;
                }
            }
        }

        if (tab.layers[0] != nullptr)
            saved.push_back (std::move (tab));
    }

    std::sort (saved.begin(), saved.end(), [] (const Tab& a, const Tab& b) { return a.createdMs < b.createdMs; });
    active = kScratch;
}

int SampleTabs::getActive() const
{
    return active;
}

void SampleTabs::setActive (int tabIndex)
{
    active = (tabIndex >= 0 && tabIndex < getNumSaved()) ? tabIndex : kScratch;
}

int SampleTabs::getNumSaved() const
{
    return static_cast<int> (saved.size());
}

juce::String SampleTabs::getSavedName (int tabIndex) const
{
    return (tabIndex >= 0 && tabIndex < getNumSaved()) ? saved[static_cast<size_t> (tabIndex)].name : juce::String();
}

juce::String SampleTabs::getSavedId (int tabIndex) const
{
    return (tabIndex >= 0 && tabIndex < getNumSaved()) ? saved[static_cast<size_t> (tabIndex)].id : juce::String();
}

int SampleTabs::findSavedById (const juce::String& id) const
{
    for (int i = 0; i < getNumSaved(); ++i)
        if (saved[static_cast<size_t> (i)].id == id)
            return i;

    return kScratch;
}

SampleTabs::Tab& SampleTabs::activeTab()
{
    return active == kScratch ? scratch : saved[static_cast<size_t> (active)];
}

const SampleTabs::Tab& SampleTabs::activeTab() const
{
    return active == kScratch ? scratch : saved[static_cast<size_t> (active)];
}

bool SampleTabs::loadLayer (int layer, const juce::File& file)
{
    if (layer < 0 || layer >= kNumLayers)
        return false;

    auto sample = loadSample (file);
    if (sample == nullptr)
        return false;

    auto& tab = activeTab();
    const auto index = static_cast<size_t> (layer);

    if (active == kScratch)
        tab.layerFiles[index] = file;
    else if (! storeLayer (tab, layer, *sample, file.getFileName()))
        return false;

    tab.layers[index] = sample;
    tab.layerNames[index] = file.getFileName();
    return true;
}

std::shared_ptr<const KickSample> SampleTabs::getLayer (int layer) const
{
    return (layer >= 0 && layer < kNumLayers) ? activeTab().layers[static_cast<size_t> (layer)] : nullptr;
}

juce::String SampleTabs::getLayerName (int layer) const
{
    return (layer >= 0 && layer < kNumLayers) ? activeTab().layerNames[static_cast<size_t> (layer)] : juce::String();
}

const SampleTabs::Tab* SampleTabs::findTab (int tabIndex) const
{
    if (tabIndex == kScratch)
        return &scratch;
    return (tabIndex >= 0 && tabIndex < getNumSaved()) ? &saved[static_cast<size_t> (tabIndex)] : nullptr;
}

std::shared_ptr<const KickSample> SampleTabs::getLayerOf (int tabIndex, int layer) const
{
    const auto* tab = findTab (tabIndex);
    return (tab != nullptr && layer >= 0 && layer < kNumLayers) ? tab->layers[static_cast<size_t> (layer)] : nullptr;
}

juce::String SampleTabs::getLayerNameOf (int tabIndex, int layer) const
{
    const auto* tab = findTab (tabIndex);
    return (tab != nullptr && layer >= 0 && layer < kNumLayers) ? tab->layerNames[static_cast<size_t> (layer)] : juce::String();
}

float SampleTabs::getBlendOf (int tabIndex) const
{
    const auto* tab = findTab (tabIndex);
    return tab != nullptr ? tab->blend : 0.0f;
}

juce::File SampleTabs::getScratchFile (int layer) const
{
    return (layer >= 0 && layer < kNumLayers) ? scratch.layerFiles[static_cast<size_t> (layer)] : juce::File();
}

float SampleTabs::getBlend() const
{
    return activeTab().blend;
}

void SampleTabs::setBlend (float newBlend)
{
    auto& tab = activeTab();
    if (juce::approximatelyEqual (tab.blend, newBlend))
        return;

    tab.blend = newBlend;
    if (active != kScratch)
        writeTabInfo (tab);
}

bool SampleTabs::storeLayer (Tab& tab, int layer, const KickSample& sample, const juce::String& originalName)
{
    // Write the decoded sample into the tab's folder (mono 24-bit WAV), replacing the
    // previous file of this layer. Writing from memory works even if the original moved.
    const auto folder = getTabsFolder().getChildFile (tab.id);
    if (! folder.createDirectory())
        return false;

    for (const auto& old : folder.findChildFiles (juce::File::findFiles, false, layerPrefix (layer) + "*"))
        old.deleteFile();

    const auto target = folder.getChildFile (layerPrefix (layer) + juce::File::createLegalFileName (originalName))
                              .withFileExtension ("wav");

    std::unique_ptr<juce::OutputStream> stream (target.createOutputStream().release());
    if (stream == nullptr)
        return false;

    juce::WavAudioFormat wav;
    const auto options = juce::AudioFormatWriterOptions().withSampleRate (sample.sampleRate)
                                                         .withNumChannels (1)
                                                         .withBitsPerSample (24);
    auto writer = wav.createWriterFor (stream, options);   // Takes ownership of the stream
    if (writer == nullptr)
        return false;

    const float* channels[] = { sample.data.data() };
    if (! writer->writeFromFloatArrays (channels, 1, static_cast<int> (sample.data.size())))
        return false;

    tab.layerFiles[static_cast<size_t> (layer)] = target;
    return true;
}

void SampleTabs::writeTabInfo (const Tab& tab) const
{
    juce::XmlElement info (kInfoTag);
    info.setAttribute ("name", tab.name);
    info.setAttribute ("created", juce::String (tab.createdMs));
    info.setAttribute ("blend", static_cast<double> (tab.blend));
    if (tab.locks.isValid() && tab.locks.getNumChildren() > 0)
        if (auto locksXml = tab.locks.createXml())
            info.addChildElement (locksXml.release());

    const auto folder = getTabsFolder().getChildFile (tab.id);
    if (folder.createDirectory())
        info.writeTo (folder.getChildFile (kInfoFileName));
}

juce::ValueTree SampleTabs::getLocks() const
{
    return active == kScratch ? juce::ValueTree() : activeTab().locks;
}

void SampleTabs::setLocks (const juce::ValueTree& newLocks)
{
    if (active == kScratch)
        return;

    auto& tab = activeTab();
    tab.locks = newLocks.createCopy();
    writeTabInfo (tab);
}

int SampleTabs::saveActiveAs (const juce::String& name, const juce::ValueTree& locks)
{
    const Tab source = activeTab();   // Copy: saved may grow below
    if (source.layers[0] == nullptr)
        return -1;

    Tab tab;
    tab.id = juce::Uuid().toString();
    tab.name = name.trim().isNotEmpty() ? name.trim() : juce::String ("Kick");
    tab.createdMs = juce::Time::currentTimeMillis();
    tab.blend = source.blend;
    tab.locks = locks.createCopy();

    for (int layer = 0; layer < kNumLayers; ++layer)
    {
        const auto index = static_cast<size_t> (layer);
        if (source.layers[index] == nullptr)
            continue;

        if (! storeLayer (tab, layer, *source.layers[index], source.layerNames[index]))
        {
            getTabsFolder().getChildFile (tab.id).deleteRecursively();
            return -1;
        }

        tab.layers[index] = source.layers[index];
        tab.layerNames[index] = source.layerNames[index];
    }

    writeTabInfo (tab);
    saved.push_back (std::move (tab));
    return getNumSaved() - 1;
}

void SampleTabs::deleteSaved (int tabIndex)
{
    if (tabIndex < 0 || tabIndex >= getNumSaved())
        return;

    getTabsFolder().getChildFile (saved[static_cast<size_t> (tabIndex)].id).deleteRecursively();
    saved.erase (saved.begin() + tabIndex);

    if (active == tabIndex)
        active = kScratch;
    else if (active > tabIndex)
        --active;
}

void SampleTabs::renameSaved (int tabIndex, const juce::String& newName)
{
    if (tabIndex < 0 || tabIndex >= getNumSaved() || newName.trim().isEmpty())
        return;

    auto& tab = saved[static_cast<size_t> (tabIndex)];
    tab.name = newName.trim();
    writeTabInfo (tab);
}
