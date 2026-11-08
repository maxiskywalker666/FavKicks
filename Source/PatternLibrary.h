#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include "NoteLocks.h"

#include <cstdint>
#include <vector>

// A kick change recorded in a pattern: from this step on, the notes play another kick
// (a model key, or a saved kick by id), or go back to the default kick.
struct KickChange
{
    int step = 0;
    bool isDefault = false;
    int model = 0;
    juce::String kickId;   // Empty: the model key's kick
};

namespace KickChanges
{
    juce::ValueTree toValueTree (const std::vector<KickChange>& changes);
    std::vector<KickChange> fromValueTree (const juce::ValueTree& tree);
    extern const juce::Identifier treeType;
}

// Everything a sequencer pattern holds: steps, length, shuffle, the P-LOCK mode with the
// note locks, the step locks, the recorded automation (kept as its value tree) and the
// recorded kick changes.
struct PatternData
{
    std::uint64_t steps = 0x1111u;   // Kick on every beat
    int length = 16;
    float shuffle = 0.0f;
    bool noteLockMode = false;
    NoteLocks noteLocks;
    NoteLocks stepLocks;
    juce::ValueTree automation;
    std::vector<KickChange> kickChanges;

    juce::ValueTree toValueTree (const juce::Identifier& type) const;
    static PatternData fromValueTree (const juce::ValueTree& tree);
};

// The user's saved patterns (message thread only), one file per pattern in the application
// data folder, shared by every FavKicks instance. Like kicks, each pattern keeps what is on
// disk (saved) and the edits made since (current), with a modified flag set by the caller.
class PatternLibrary
{
public:
    PatternLibrary() = default;

    void loadFromDisk();

    int getNumPatterns() const;
    juce::String getName (int index) const;
    juce::String getId (int index) const;
    int findById (const juce::String& id) const;   // -1 if unknown

    const PatternData* getSaved (int index) const;
    const PatternData* getCurrent (int index) const;
    void setCurrent (int index, const PatternData& data, bool isModified);
    bool isModified (int index) const;

    // Adds a pattern and writes it to disk. Returns its index, or -1 on failure.
    int add (const juce::String& name, const PatternData& data);
    bool save (int index, const PatternData& data);
    void revert (int index);
    void remove (int index);
    void rename (int index, const juce::String& newName);

private:
    struct Pattern
    {
        juce::String id;
        juce::String name;
        juce::int64 createdMs = 0;
        PatternData saved;
        PatternData current;
        bool modified = false;
    };

    static juce::File getFolder();
    bool isValidIndex (int index) const;
    bool write (const Pattern& pattern) const;

    std::vector<Pattern> patterns;
};
