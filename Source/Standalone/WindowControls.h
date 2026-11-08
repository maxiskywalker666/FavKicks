#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

// The three window buttons (close, minimise, zoom), drawn by us in the title strip
// since the system ones are hidden (same as LePlayer).
class WindowControls : public juce::Component
{
public:
    WindowControls();

    std::function<void()> onClose;
    std::function<void()> onMinimise;
    std::function<void()> onZoom;

    static int idealWidth();
    static int idealHeight();

    void paint (juce::Graphics& g) override;
    void mouseEnter (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;

private:
    juce::Rectangle<float> dotBounds (int index) const;
    int indexAt (juce::Point<float> position) const;

    bool hovered = false;
    int pressedIndex = -1;
};
