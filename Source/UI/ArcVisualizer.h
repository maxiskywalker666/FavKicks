#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../VisualizerFeed.h"

#include <array>
#include <cstdint>
#include <vector>

// Small vintage CRT screen showing an electric arc running across the tube.
//
// The arc is laid out like a spectrum: lows on the left, highs on the right. Along the
// arc, height, thickness and glow follow the level of the matching octave band, so a
// clean kick body lights up the left side and a click flares up on the right. The arc
// also gets finer and more jagged towards the right, like higher frequencies.
// Each new hit throws a few side branches from the band that rose the most.
class ArcVisualizer : public juce::Component,
                      private juce::Timer
{
public:
    explicit ArcVisualizer (VisualizerFeed& feed);
    ~ArcVisualizer() override;

    void paint (juce::Graphics& g) override;

private:
    static constexpr int kNumBands = BandAnalyzer::kNumBands;

    void timerCallback() override;
    float bandShapeAt (float position) const;   // position 0..1 from left to right
    std::vector<juce::Point<float>> makeSpectralBolt (juce::Rectangle<float> screen, float heightScale);
    juce::Path makeBolt (juce::Point<float> start, juce::Point<float> end, int detail,
                         float amplitude, juce::Random& random) const;
    void strokeGlow (juce::Graphics& g, const juce::Path& path, float intensity, float thickness) const;
    void strokeSpectralBolt (juce::Graphics& g, const std::vector<juce::Point<float>>& points,
                             juce::Rectangle<float> screen, float intensityScale);
    void drawBezel (juce::Graphics& g, juce::Rectangle<float> bounds) const;
    void drawGlass (juce::Graphics& g, juce::Rectangle<float> screen, float glow) const;

    VisualizerFeed& feed;
    juce::Random random;

    std::array<float, kNumBands> bandShape {};   // Smoothed 0..1 per band
    std::array<float, kNumBands> bandRise {};    // How much each band jumped this frame
    float energy = 0.0f;                         // Overall intensity 0..1
    float flash = 0.0f;                          // Decays after each hit
    int flashBand = 0;                           // Band where the last hit's branches start
    uint32_t lastHits = 0;
};
