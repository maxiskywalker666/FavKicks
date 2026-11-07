#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// "Silver" vintage drum machine theme: colours and embedded fonts.
namespace Theme
{
    // Panel
    extern const juce::Colour panel;
    extern const juce::Colour header;
    extern const juce::Colour headerText;
    extern const juce::Colour headerSubText;
    extern const juce::Colour accent;          // Red stripe, HIT button, selected LED
    extern const juce::Colour accentText;
    extern const juce::Colour label;
    extern const juce::Colour value;
    extern const juce::Colour section;
    extern const juce::Colour rule;

    // Knobs
    extern const juce::Colour knobSkirt;
    extern const juce::Colour knobCap;
    extern const juce::Colour knobPointer;
    extern const juce::Colour knobTick;

    // Model keys
    extern const juce::Colour keyRed;
    extern const juce::Colour keyOrange;
    extern const juce::Colour keyYellow;
    extern const juce::Colour keyCream;
    extern const juce::Colour keyEdge;
    extern const juce::Colour keyText;
    extern const juce::Colour ledOn;
    extern const juce::Colour ledOff;

    // Tempo display
    extern const juce::Colour display;
    extern const juce::Colour displayText;

    // Sample well
    extern const juce::Colour well;
    extern const juce::Colour wellEdge;
    extern const juce::Colour wellText;

    // Fonts (Barlow Condensed for silkscreen, IBM Plex Mono for values)
    juce::Font labelFont (float height);
    juce::Font boldFont (float height);
    juce::Font monoFont (float height);
}
