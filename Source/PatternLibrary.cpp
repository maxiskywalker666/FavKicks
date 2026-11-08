#include "PatternLibrary.h"

#include "KickLibrary.h"

#include <algorithm>

namespace
{
    constexpr const char* kFileTag = "FavKicksPattern";
    const juce::Identifier kStepsProperty ("steps");
    const juce::Identifier kLengthProperty ("length");
    const juce::Identifier kShuffleProperty ("shuffle");
    const juce::Identifier kNoteLockModeProperty ("pLock");
    const juce::Identifier kNoteLocksType ("NoteLockTable");
    const juce::Identifier kStepLocksType ("StepLockTable");
    const juce::Identifier kAutomationType ("Automation");
}

juce::ValueTree PatternData::toValueTree (const juce::Identifier& type) const
{
    juce::ValueTree tree (type);
    tree.setProperty (kStepsProperty, static_cast<juce::int64> (steps), nullptr);
    tree.setProperty (kLengthProperty, length, nullptr);
    tree.setProperty (kShuffleProperty, shuffle, nullptr);
    tree.setProperty (kNoteLockModeProperty, noteLockMode, nullptr);

    // Both lock tables have the same type, so each sits in its own wrapper.
    juce::ValueTree noteTable (kNoteLocksType);
    noteTable.appendChild (noteLocks.toValueTree(), nullptr);
    tree.appendChild (noteTable, nullptr);

    juce::ValueTree stepTable (kStepLocksType);
    stepTable.appendChild (stepLocks.toValueTree(), nullptr);
    tree.appendChild (stepTable, nullptr);

    if (automation.isValid())
        tree.appendChild (automation.createCopy(), nullptr);

    return tree;
}

PatternData PatternData::fromValueTree (const juce::ValueTree& tree)
{
    PatternData data;
    data.steps = static_cast<std::uint64_t> (static_cast<juce::int64> (tree.getProperty (kStepsProperty, static_cast<juce::int64> (data.steps))));
    data.length = juce::jlimit (1, 64, static_cast<int> (tree.getProperty (kLengthProperty, data.length)));
    data.shuffle = juce::jlimit (0.0f, 1.0f, static_cast<float> (tree.getProperty (kShuffleProperty, data.shuffle)));
    data.noteLockMode = static_cast<bool> (tree.getProperty (kNoteLockModeProperty, false));
    data.noteLocks = NoteLocks::fromValueTree (tree.getChildWithName (kNoteLocksType).getChildWithName (NoteLocks::treeType));
    data.stepLocks = NoteLocks::fromValueTree (tree.getChildWithName (kStepLocksType).getChildWithName (NoteLocks::treeType));

    const auto automation = tree.getChildWithName (kAutomationType);
    if (automation.isValid())
        data.automation = automation.createCopy();

    return data;
}

juce::File PatternLibrary::getFolder()
{
    return KickLibrary::getAppDataFolder().getChildFile ("Patterns");
}

void PatternLibrary::loadFromDisk()
{
    patterns.clear();

    for (const auto& entry : juce::RangedDirectoryIterator (getFolder(), false, "*.xml", juce::File::findFiles))
    {
        const auto file = entry.getFile();
        const auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName (kFileTag))
            continue;

        const auto tree = juce::ValueTree::fromXml (*xml);
        Pattern pattern;
        pattern.id = file.getFileNameWithoutExtension();
        pattern.name = tree.getProperty ("name", pattern.id).toString();
        pattern.createdMs = tree.getProperty ("created").toString().getLargeIntValue();
        pattern.saved = PatternData::fromValueTree (tree);
        pattern.current = pattern.saved;
        patterns.push_back (std::move (pattern));
    }

    std::sort (patterns.begin(), patterns.end(), [] (const Pattern& a, const Pattern& b) { return a.createdMs < b.createdMs; });
}

bool PatternLibrary::isValidIndex (int index) const
{
    return index >= 0 && index < getNumPatterns();
}

int PatternLibrary::getNumPatterns() const
{
    return static_cast<int> (patterns.size());
}

juce::String PatternLibrary::getName (int index) const
{
    return isValidIndex (index) ? patterns[static_cast<size_t> (index)].name : juce::String();
}

juce::String PatternLibrary::getId (int index) const
{
    return isValidIndex (index) ? patterns[static_cast<size_t> (index)].id : juce::String();
}

int PatternLibrary::findById (const juce::String& id) const
{
    if (id.isEmpty())
        return -1;

    for (int i = 0; i < getNumPatterns(); ++i)
        if (patterns[static_cast<size_t> (i)].id == id)
            return i;

    return -1;
}

const PatternData* PatternLibrary::getSaved (int index) const
{
    return isValidIndex (index) ? &patterns[static_cast<size_t> (index)].saved : nullptr;
}

const PatternData* PatternLibrary::getCurrent (int index) const
{
    return isValidIndex (index) ? &patterns[static_cast<size_t> (index)].current : nullptr;
}

void PatternLibrary::setCurrent (int index, const PatternData& data, bool isModified)
{
    if (! isValidIndex (index))
        return;

    auto& pattern = patterns[static_cast<size_t> (index)];
    pattern.current = data;
    pattern.modified = isModified;
}

bool PatternLibrary::isModified (int index) const
{
    return isValidIndex (index) && patterns[static_cast<size_t> (index)].modified;
}

bool PatternLibrary::write (const Pattern& pattern) const
{
    auto tree = pattern.saved.toValueTree (kFileTag);
    tree.setProperty ("name", pattern.name, nullptr);
    tree.setProperty ("created", juce::String (pattern.createdMs), nullptr);

    const auto folder = getFolder();
    if (! folder.createDirectory())
        return false;

    const auto xml = tree.createXml();
    return xml != nullptr && xml->writeTo (folder.getChildFile (pattern.id + ".xml"));
}

int PatternLibrary::add (const juce::String& name, const PatternData& data)
{
    Pattern pattern;
    pattern.id = juce::Uuid().toString();
    pattern.name = name.trim().isNotEmpty() ? name.trim() : juce::String ("Pattern");
    pattern.createdMs = juce::Time::currentTimeMillis();
    pattern.saved = data;
    pattern.current = data;

    if (! write (pattern))
        return -1;

    patterns.push_back (std::move (pattern));
    return getNumPatterns() - 1;
}

bool PatternLibrary::save (int index, const PatternData& data)
{
    if (! isValidIndex (index))
        return false;

    auto& pattern = patterns[static_cast<size_t> (index)];
    pattern.saved = data;
    pattern.current = data;
    pattern.modified = false;
    return write (pattern);
}

void PatternLibrary::revert (int index)
{
    if (! isValidIndex (index))
        return;

    auto& pattern = patterns[static_cast<size_t> (index)];
    pattern.current = pattern.saved;
    pattern.modified = false;
}

void PatternLibrary::remove (int index)
{
    if (! isValidIndex (index))
        return;

    getFolder().getChildFile (patterns[static_cast<size_t> (index)].id + ".xml").deleteFile();
    patterns.erase (patterns.begin() + index);
}

void PatternLibrary::rename (int index, const juce::String& newName)
{
    if (! isValidIndex (index) || newName.trim().isEmpty())
        return;

    auto& pattern = patterns[static_cast<size_t> (index)];
    pattern.name = newName.trim();
    write (pattern);
}
