#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include <array>
#include <cstdint>

// Per-note parameter locks ("p-locks"): each MIDI note can override some of the
// sound parameters. A note without locks plays the base sound; a locked parameter
// replaces the base value for that note only.
class NoteLocks
{
public:
    // Lockable parameters (sound controls). Order is internal; files store parameter IDs.
    enum Param : int
    {
        tune = 0, decay, click, tone, level, drive, compress,
        ampAttack, ampDecay, ampSustain, ampRelease,
        filterType, filterFreq, filterReso, filterEnv,
        filterAttack, filterDecay, filterSustain, filterRelease,
        loopLength, loopDivision, loopRelease,
        kick707Mix, sampleBlend, blend808, blend909, blend606,
        numParams
    };

    static constexpr int kNumNotes = 128;
    static const juce::Identifier treeType;

    static const char* getParamId (int param);
    static int findParam (const juce::String& paramId);   // -1 if the parameter cannot be locked

    bool has (int note, int param) const;
    float get (int note, int param) const;               // Only meaningful if has() is true
    void set (int note, int param, float value);
    void clear (int note, int param);
    void clearNote (int note);
    void clearAll();
    int countLocks (int note) const;     // Parameter locks plus the source lock
    bool hasAnyLock (int note) const;

    // Source lock: the note plays another model, or (Sample model) another tab.
    // tabId is a saved tab's ID, or empty for the SAMPLE tab.
    void setSource (int note, int model, const juce::String& tabId);
    void clearSource (int note);
    bool hasSource (int note) const;
    int getSourceModel (int note) const;          // -1 without a source lock
    juce::String getSourceTabId (int note) const;

    // Stored with the session and with saved tabs: <NoteLocks><Note n="38" tune="2"/></NoteLocks>
    juce::ValueTree toValueTree() const;
    static NoteLocks fromValueTree (const juce::ValueTree& tree);

private:
    static bool isValid (int note, int param);

    struct Note
    {
        std::uint32_t mask = 0;
        std::array<float, numParams> values {};
        int sourceModel = -1;
        juce::String sourceTabId;
    };

    std::array<Note, kNumNotes> notes;
};
