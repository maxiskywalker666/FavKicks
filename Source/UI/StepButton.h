#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

// One step of the sequencer: a TR-style key with an LED above it.
// The LED is lit when the step plays; the playhead brightens the key.
class StepButton : public juce::Component,
                   public juce::SettableTooltipClient
{
public:
    StepButton (int stepNumber, juce::Colour keyColour);

    struct State
    {
        bool on = false;         // The step plays a kick
        bool playing = false;    // Under the playhead
        bool selected = false;   // Being edited (its locks are on the knobs)
        bool locked = false;     // Has locks
        bool inPattern = true;   // Inside the sequence length

        bool operator!= (const State& other) const;
    };

    void setState (const State& newState);

    std::function<void()> onToggle;   // Click
    std::function<void()> onSelect;   // Right-click or Alt+click: edit the step's locks

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseEnter (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;

private:
    int number;
    juce::Colour colour;
    State state;
    bool hovered = false;
};
