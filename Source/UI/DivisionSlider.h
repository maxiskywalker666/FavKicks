#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

// Slider in milliseconds that knows the tempo: it marks the note divisions
// (1/1, 1/2, 1/4 ... 1/64) on its scale, names them in its value text, and snaps
// to them while Shift is held. Without a tempo source it is a plain slider.
class DivisionSlider : public juce::Slider
{
public:
    // Returns the tempo in BPM (0 or less: no divisions).
    void setTempoSource (std::function<double()> source);

    // Call regularly: redraws the marks when the tempo has changed.
    void refreshForTempo();

    double snapValue (double attemptedValue, DragMode dragMode) override;
    juce::String getTextFromValue (double value) override;
    void paint (juce::Graphics& g) override;

private:
    struct Division
    {
        juce::String name;
        double valueMs;
    };

    // Divisions that fall strictly inside the slider range (the top is kept for "off").
    std::vector<Division> getDivisions() const;

    std::function<double()> tempoSource;
    double lastTempo = 0.0;
};
