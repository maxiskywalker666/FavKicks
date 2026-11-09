#include "KickLibrary.h"

#include "Dsp/KickModels.h"
#include "Parameters.h"

#include <algorithm>

namespace
{
    // Kicks are stored where the sample tabs used to be, so existing tabs load as kicks.
    constexpr const char* kInfoFileName = "tab.xml";
    constexpr const char* kInfoTag = "KickLabTab";   // Kept from the KickLab days
    const juce::Identifier kValuesType ("Values");
    const juce::Identifier kModelProperty ("model");
    const char* const kLayerPathProperties[] = { "layerA", "layerB" };
}

const char* KickParams::getParamId (int param)
{
    if (param == keyTracking)
        return ParamIds::keyTracking;
    if (param == loopSync)
        return ParamIds::loopSync;
    return NoteLocks::getParamId (param);
}

bool KickSettings::sameSoundAs (const KickSettings& other) const
{
    if (model != other.model || layers != other.layers)
        return false;

    for (size_t i = 0; i < values.size(); ++i)
        if (std::abs (values[i] - other.values[i]) > 1.0e-5f * juce::jmax (1.0f, std::abs (values[i])))
            return false;

    return true;
}

juce::ValueTree KickSettings::toValueTree (const juce::Identifier& type) const
{
    juce::ValueTree tree (type);
    tree.setProperty (kModelProperty, model, nullptr);
    for (int i = 0; i < KickParams::numParams; ++i)
        tree.setProperty (juce::Identifier (KickParams::getParamId (i)), values[static_cast<size_t> (i)], nullptr);

    for (int layer = 0; layer < kNumLayers; ++layer)
        if (layers[static_cast<size_t> (layer)] != nullptr)
            tree.setProperty (kLayerPathProperties[layer], layerFiles[static_cast<size_t> (layer)].getFullPathName(), nullptr);

    return tree;
}

void KickSettings::loadValuesFrom (const juce::ValueTree& tree)
{
    model = juce::jlimit (0, getNumKickModels() - 1, static_cast<int> (tree.getProperty (kModelProperty, model)));
    for (int i = 0; i < KickParams::numParams; ++i)
    {
        const juce::Identifier id (KickParams::getParamId (i));
        if (tree.hasProperty (id))
            values[static_cast<size_t> (i)] = static_cast<float> (tree.getProperty (id));
    }
}

KickLibrary::KickLibrary (Loader loader)
    : loadSample (std::move (loader))
{
}

juce::File KickLibrary::getAppDataFolder()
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

juce::File KickLibrary::getKicksFolder()
{
    return getAppDataFolder().getChildFile ("Tabs");
}

juce::String KickLibrary::layerPrefix (int layer)
{
    // Layer files are stored as "A__<original name>" and "B__<original name>"
    return layer == 0 ? "A__" : "B__";
}

void KickLibrary::loadFromDisk (const KickSettings& defaults)
{
    kicks.clear();

    for (const auto& entry : juce::RangedDirectoryIterator (getKicksFolder(), false, "*", juce::File::findDirectories))
    {
        const auto folder = entry.getFile();
        const auto info = juce::XmlDocument::parse (folder.getChildFile (kInfoFileName));
        if (info == nullptr || ! info->hasTagName (kInfoTag))
            continue;

        Kick kick;
        kick.id = folder.getFileName();
        kick.name = info->getStringAttribute ("name", kick.id);
        kick.createdMs = info->getStringAttribute ("created").getLargeIntValue();

        auto& settings = kick.saved;
        settings = defaults;
        settings.layers = {};
        settings.layerNames = {};
        settings.layerFiles = {};

        if (auto* valuesXml = info->getChildByName (kValuesType))
        {
            settings.loadValuesFrom (juce::ValueTree::fromXml (*valuesXml));
        }
        else
        {
            // A sample tab from before kicks: the Sample model with its A/B blend
            settings.model = static_cast<int> (KickModelId::Sample);
            settings.values[NoteLocks::sampleBlend] = static_cast<float> (info->getDoubleAttribute ("blend", 0.0));
        }

        for (int layer = 0; layer < KickSettings::kNumLayers; ++layer)
        {
            for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, layerPrefix (layer) + "*"))
            {
                if (auto sample = loadSample (file))
                {
                    const auto index = static_cast<size_t> (layer);
                    settings.layers[index] = sample;
                    settings.layerFiles[index] = file;
                    settings.layerNames[index] = file.getFileName().fromFirstOccurrenceOf ("__", false, false);
                    break;
                }
            }
        }

        kick.current = kick.saved;
        kicks.push_back (std::move (kick));
    }

    std::sort (kicks.begin(), kicks.end(), [] (const Kick& a, const Kick& b)
    {
        // Creation order; the id keeps the order stable for those made in the same millisecond
        return a.createdMs != b.createdMs ? a.createdMs < b.createdMs : a.id < b.id;
    });
}

bool KickLibrary::isValidIndex (int index) const
{
    return index >= 0 && index < getNumKicks();
}

int KickLibrary::getNumKicks() const
{
    return static_cast<int> (kicks.size());
}

juce::String KickLibrary::getName (int index) const
{
    return isValidIndex (index) ? kicks[static_cast<size_t> (index)].name : juce::String();
}

juce::String KickLibrary::getId (int index) const
{
    return isValidIndex (index) ? kicks[static_cast<size_t> (index)].id : juce::String();
}

int KickLibrary::findById (const juce::String& id) const
{
    if (id.isEmpty())
        return -1;

    for (int i = 0; i < getNumKicks(); ++i)
        if (kicks[static_cast<size_t> (i)].id == id)
            return i;

    return -1;
}

const KickSettings* KickLibrary::getSaved (int index) const
{
    return isValidIndex (index) ? &kicks[static_cast<size_t> (index)].saved : nullptr;
}

KickSettings* KickLibrary::getCurrent (int index)
{
    return isValidIndex (index) ? &kicks[static_cast<size_t> (index)].current : nullptr;
}

const KickSettings* KickLibrary::getCurrent (int index) const
{
    return isValidIndex (index) ? &kicks[static_cast<size_t> (index)].current : nullptr;
}

bool KickLibrary::isModified (int index) const
{
    if (! isValidIndex (index))
        return false;

    const auto& kick = kicks[static_cast<size_t> (index)];
    return ! kick.current.sameSoundAs (kick.saved);
}

bool KickLibrary::writeLayer (const Kick& kick, int layer, const KickSample& sample,
                              const juce::String& originalName, juce::File& written) const
{
    // The decoded sample is written into the kick's folder (mono 24-bit WAV), so it does
    // not depend on the original file staying where it was.
    const auto folder = getKicksFolder().getChildFile (kick.id);
    if (! folder.createDirectory())
        return false;

    const auto target = folder.getChildFile (layerPrefix (layer) + juce::File::createLegalFileName (originalName))
                              .withFileExtension ("wav");
    const auto temp = target.getSiblingFile ("writing.tmp");

    {
        std::unique_ptr<juce::OutputStream> stream (temp.createOutputStream().release());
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
    }

    // Replace the previous file of this layer only once the new one is written.
    for (const auto& old : folder.findChildFiles (juce::File::findFiles, false, layerPrefix (layer) + "*"))
        old.deleteFile();

    if (! temp.moveFileTo (target))
        return false;

    written = target;
    return true;
}

bool KickLibrary::writeInfo (const Kick& kick) const
{
    juce::XmlElement info (kInfoTag);
    info.setAttribute ("name", kick.name);
    info.setAttribute ("created", juce::String (kick.createdMs));
    if (auto valuesXml = kick.saved.toValueTree (kValuesType).createXml())
    {
        // Layer paths are only for the session: the layers are the files of the folder.
        for (const auto* property : kLayerPathProperties)
            valuesXml->removeAttribute (property);
        info.addChildElement (valuesXml.release());
    }

    const auto folder = getKicksFolder().getChildFile (kick.id);
    return folder.createDirectory() && info.writeTo (folder.getChildFile (kInfoFileName));
}

bool KickLibrary::writeKick (Kick& kick)
{
    auto settings = kick.current;
    const auto folder = getKicksFolder().getChildFile (kick.id);

    for (int layer = 0; layer < KickSettings::kNumLayers; ++layer)
    {
        const auto index = static_cast<size_t> (layer);
        const auto& sample = settings.layers[index];

        if (sample == nullptr)
        {
            for (const auto& old : folder.findChildFiles (juce::File::findFiles, false, layerPrefix (layer) + "*"))
                old.deleteFile();
            settings.layerFiles[index] = juce::File();
            settings.layerNames[index].clear();
            continue;
        }

        // Only layers that changed since the last save are written again.
        if (sample == kick.saved.layers[index] && settings.layerFiles[index].existsAsFile())
            continue;

        juce::File written;
        if (! writeLayer (kick, layer, *sample, settings.layerNames[index], written))
            return false;
        settings.layerFiles[index] = written;
    }

    kick.saved = settings;
    kick.current = settings;
    return writeInfo (kick);
}

int KickLibrary::add (const juce::String& name, const KickSettings& settings)
{
    Kick kick;
    kick.id = juce::Uuid().toString();
    kick.name = name.trim().isNotEmpty() ? name.trim() : juce::String ("Kick");
    kick.createdMs = juce::Time::currentTimeMillis();
    kick.current = settings;

    if (! writeKick (kick))
    {
        getKicksFolder().getChildFile (kick.id).deleteRecursively();
        return -1;
    }

    kicks.push_back (std::move (kick));
    return getNumKicks() - 1;
}

bool KickLibrary::save (int index)
{
    return isValidIndex (index) && writeKick (kicks[static_cast<size_t> (index)]);
}

void KickLibrary::revert (int index)
{
    if (isValidIndex (index))
        kicks[static_cast<size_t> (index)].current = kicks[static_cast<size_t> (index)].saved;
}

void KickLibrary::remove (int index)
{
    if (! isValidIndex (index))
        return;

    getKicksFolder().getChildFile (kicks[static_cast<size_t> (index)].id).deleteRecursively();
    kicks.erase (kicks.begin() + index);
}

void KickLibrary::rename (int index, const juce::String& newName)
{
    if (! isValidIndex (index) || newName.trim().isEmpty())
        return;

    auto& kick = kicks[static_cast<size_t> (index)];
    kick.name = newName.trim();
    writeInfo (kick);
}
