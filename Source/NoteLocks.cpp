#include "NoteLocks.h"

#include "Parameters.h"

namespace
{
    const char* const kParamIds[] =
    {
        ParamIds::tune, ParamIds::decay, ParamIds::click, ParamIds::tone, ParamIds::level, ParamIds::drive, ParamIds::compress,
        ParamIds::ampAttack, ParamIds::ampDecay, ParamIds::ampSustain, ParamIds::ampRelease,
        ParamIds::filterType, ParamIds::filterFreq, ParamIds::filterReso, ParamIds::filterEnv,
        ParamIds::filterAttack, ParamIds::filterDecay, ParamIds::filterSustain, ParamIds::filterRelease,
        ParamIds::loopLength, ParamIds::loopDivision, ParamIds::loopRelease,
        ParamIds::kick707Mix, ParamIds::sampleBlend, ParamIds::blend808, ParamIds::blend909, ParamIds::blend606
    };

    static_assert (sizeof (kParamIds) / sizeof (kParamIds[0]) == NoteLocks::numParams, "One ID per lockable parameter");
    static_assert (NoteLocks::numParams <= 32, "The lock mask is 32 bits");

    const juce::Identifier kNoteType ("Note");
    const juce::Identifier kNoteNumber ("n");
    const juce::Identifier kSourceModel ("sourceModel");
    const juce::Identifier kSourceTab ("sourceTab");
}

const juce::Identifier NoteLocks::treeType ("NoteLocks");

const char* NoteLocks::getParamId (int param)
{
    return (param >= 0 && param < numParams) ? kParamIds[param] : "";
}

int NoteLocks::findParam (const juce::String& paramId)
{
    for (int i = 0; i < numParams; ++i)
        if (paramId == kParamIds[i])
            return i;

    return -1;
}

bool NoteLocks::isValid (int note, int param)
{
    return note >= 0 && note < kNumNotes && param >= 0 && param < numParams;
}

bool NoteLocks::has (int note, int param) const
{
    return isValid (note, param) && (notes[static_cast<size_t> (note)].mask & (1u << param)) != 0;
}

float NoteLocks::get (int note, int param) const
{
    return isValid (note, param) ? notes[static_cast<size_t> (note)].values[static_cast<size_t> (param)] : 0.0f;
}

void NoteLocks::set (int note, int param, float value)
{
    if (! isValid (note, param))
        return;

    auto& entry = notes[static_cast<size_t> (note)];
    entry.mask |= (1u << param);
    entry.values[static_cast<size_t> (param)] = value;
}

void NoteLocks::clear (int note, int param)
{
    if (isValid (note, param))
        notes[static_cast<size_t> (note)].mask &= ~(1u << param);
}

void NoteLocks::clearNote (int note)
{
    if (note >= 0 && note < kNumNotes)
    {
        notes[static_cast<size_t> (note)].mask = 0;
        clearSource (note);
    }
}

void NoteLocks::clearAll()
{
    for (int note = 0; note < kNumNotes; ++note)
        clearNote (note);
}

void NoteLocks::setSource (int note, int model, const juce::String& tabId)
{
    if (note < 0 || note >= kNumNotes || model < 0)
        return;

    auto& entry = notes[static_cast<size_t> (note)];
    entry.sourceModel = model;
    entry.sourceTabId = tabId;
}

void NoteLocks::clearSource (int note)
{
    if (note < 0 || note >= kNumNotes)
        return;

    auto& entry = notes[static_cast<size_t> (note)];
    entry.sourceModel = -1;
    entry.sourceTabId.clear();
}

bool NoteLocks::hasSource (int note) const
{
    return note >= 0 && note < kNumNotes && notes[static_cast<size_t> (note)].sourceModel >= 0;
}

int NoteLocks::getSourceModel (int note) const
{
    return (note >= 0 && note < kNumNotes) ? notes[static_cast<size_t> (note)].sourceModel : -1;
}

juce::String NoteLocks::getSourceTabId (int note) const
{
    return (note >= 0 && note < kNumNotes) ? notes[static_cast<size_t> (note)].sourceTabId : juce::String();
}

int NoteLocks::countLocks (int note) const
{
    if (note < 0 || note >= kNumNotes)
        return 0;

    int count = hasSource (note) ? 1 : 0;
    for (std::uint32_t mask = notes[static_cast<size_t> (note)].mask; mask != 0; mask &= mask - 1)
        ++count;
    return count;
}

bool NoteLocks::hasAnyLock (int note) const
{
    return note >= 0 && note < kNumNotes && (notes[static_cast<size_t> (note)].mask != 0 || hasSource (note));
}

juce::ValueTree NoteLocks::toValueTree() const
{
    juce::ValueTree tree (treeType);
    for (int note = 0; note < kNumNotes; ++note)
    {
        if (! hasAnyLock (note))
            continue;

        juce::ValueTree child (kNoteType);
        child.setProperty (kNoteNumber, note, nullptr);
        for (int param = 0; param < numParams; ++param)
            if (has (note, param))
                child.setProperty (juce::Identifier (kParamIds[param]), get (note, param), nullptr);

        if (hasSource (note))
        {
            child.setProperty (kSourceModel, getSourceModel (note), nullptr);
            child.setProperty (kSourceTab, getSourceTabId (note), nullptr);
        }

        tree.appendChild (child, nullptr);
    }
    return tree;
}

NoteLocks NoteLocks::fromValueTree (const juce::ValueTree& tree)
{
    NoteLocks locks;
    if (! tree.hasType (treeType))
        return locks;

    for (const auto& child : tree)
    {
        if (! child.hasType (kNoteType))
            continue;

        const int note = child.getProperty (kNoteNumber, -1);
        if (child.hasProperty (kSourceModel))
            locks.setSource (note, child.getProperty (kSourceModel), child.getProperty (kSourceTab).toString());
        for (int i = 0; i < child.getNumProperties(); ++i)
        {
            const auto name = child.getPropertyName (i);
            const int param = findParam (name.toString());
            if (param >= 0)
                locks.set (note, param, static_cast<float> (child.getProperty (name)));
        }
    }
    return locks;
}
