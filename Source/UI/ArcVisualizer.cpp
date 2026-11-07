#include "ArcVisualizer.h"

#include "Theme.h"

#include <cmath>
#include <vector>

namespace
{
    constexpr int kFrameRate = 60;
    constexpr float kReleasePerFrame = 0.88f;    // About 130 ms to fall by 20 dB at 60 fps
    constexpr float kFlashDecayPerFrame = 0.80f;
    constexpr float kShapeCurve = 2.0f;          // > 1: quiet bands stay small, loud ones stand out
    constexpr float kFloorDb = -54.0f;           // Band level shown as 0
    constexpr float kTiltDbPerOctave = 3.0f;     // Lifts the highs: a click carries less energy than a body
    constexpr float kBezelWidth = 4.0f;
    constexpr float kBezelRadius = 6.0f;
    constexpr float kScreenRadius = 7.0f;        // Rounder than the bezel, like a CRT tube
    constexpr int kBoltPoints = 48;

    const juce::Colour kArcOuter (0xffec8a2a);   // Same amber as the BPM digits
    const juce::Colour kArcCore (0xfffff1d6);    // Hot, almost white core
    const juce::Colour kGrid (0x0ae8c9a0);
    const juce::Colour kBezel (0xff4a4843);
    const juce::Colour kScreenCentre (0xff1e150c);  // Warm black, lit by the phosphor
    const juce::Colour kScreenEdge (0xff060504);
}

ArcVisualizer::ArcVisualizer (VisualizerFeed& feedToUse)
    : feed (feedToUse)
{
    setOpaque (true);
    setInterceptsMouseClicks (false, false);
    lastHits = feed.hits.load();
    startTimerHz (kFrameRate);
}

ArcVisualizer::~ArcVisualizer()
{
    stopTimer();
}

void ArcVisualizer::timerCallback()
{
    // Each band: level in dB, tilted so the highs are not dwarfed by the body, mapped to
    // 0..1 and curved for contrast. Jumps up instantly, falls back smoothly.
    float total = 0.0f;
    float biggestRise = 0.0f;

    for (int b = 0; b < kNumBands; ++b)
    {
        const auto index = static_cast<size_t> (b);
        const float rms = feed.bandRms[index].load();
        const float db = rms > 1.0e-6f ? 20.0f * std::log10 (rms) : -120.0f;
        const float tilted = db + kTiltDbPerOctave * static_cast<float> (b);
        const float target = std::pow (juce::jlimit (0.0f, 1.0f, (tilted - kFloorDb) / -kFloorDb), kShapeCurve);

        const float previous = bandShape[index];
        bandShape[index] = target > previous ? target : previous * kReleasePerFrame + target * (1.0f - kReleasePerFrame);
        bandRise[index] = std::max (0.0f, bandShape[index] - previous);

        total = std::max (total, bandShape[index]);
        if (bandRise[index] > biggestRise)
        {
            biggestRise = bandRise[index];
            flashBand = b;
        }
    }

    energy = total;

    const uint32_t hits = feed.hits.load();
    if (hits != lastHits)
    {
        lastHits = hits;
        flash = 1.0f;
    }
    else
    {
        flash *= kFlashDecayPerFrame;
    }

    repaint();
}

float ArcVisualizer::bandShapeAt (float position) const
{
    // Linear interpolation between band centres placed evenly across the screen
    const float x = juce::jlimit (0.0f, 1.0f, position) * static_cast<float> (kNumBands) - 0.5f;
    const int left = juce::jlimit (0, kNumBands - 1, static_cast<int> (std::floor (x)));
    const int right = juce::jmin (kNumBands - 1, left + 1);
    const float t = juce::jlimit (0.0f, 1.0f, x - static_cast<float> (left));
    return bandShape[static_cast<size_t> (left)] * (1.0f - t) + bandShape[static_cast<size_t> (right)] * t;
}

std::vector<juce::Point<float>> ArcVisualizer::makeSpectralBolt (juce::Rectangle<float> screen, float heightScale)
{
    // A random walk across the tube whose local height follows the spectrum. Towards
    // the right (highs) the walk changes direction faster: a finer, more jagged arc.
    std::vector<juce::Point<float>> points;
    points.reserve (kBoltPoints + 1);

    const float midY = screen.getCentreY();
    const float maxHeight = screen.getHeight() * 0.42f * heightScale;
    float drift = 0.0f;

    for (int i = 0; i <= kBoltPoints; ++i)
    {
        const float t = static_cast<float> (i) / static_cast<float> (kBoltPoints);
        // Ends stay on the axis. sin(pi) is a tiny negative number in float: clamp before sqrt.
        const float pin = std::sqrt (std::max (0.0f, std::sin (juce::MathConstants<float>::pi * t)));
        const float roughness = 0.12f + 0.78f * std::pow (t, 1.3f);   // Smooth bends on the left, fine crackle on the right

        drift = drift * (1.0f - roughness) + (random.nextFloat() * 2.0f - 1.0f) * roughness * 1.6f;
        const float height = maxHeight * (0.03f + 0.97f * bandShapeAt (t)) * pin;
        points.emplace_back (screen.getX() - 2.0f + t * (screen.getWidth() + 4.0f), midY + drift * height);
    }

    return points;
}

void ArcVisualizer::strokeSpectralBolt (juce::Graphics& g, const std::vector<juce::Point<float>>& points,
                                        juce::Rectangle<float> screen, float intensityScale)
{
    // Stroke in short pieces so thickness and glow can follow the spectrum along the arc
    constexpr int kPointsPerPiece = 4;
    for (size_t start = 0; start + 1 < points.size(); start += kPointsPerPiece)
    {
        juce::Path piece;
        piece.startNewSubPath (points[start]);
        const size_t end = std::min (points.size() - 1, start + kPointsPerPiece);
        for (size_t i = start + 1; i <= end; ++i)
            piece.lineTo (points[i]);

        const float t = (points[start].x + points[end].x) * 0.5f;
        const float local = bandShapeAt ((t - screen.getX()) / screen.getWidth());
        const float intensity = juce::jlimit (0.0f, 1.0f, local * intensityScale * (1.0f + 0.35f * flash));
        strokeGlow (g, piece, intensity, 0.4f + 1.3f * intensity);
    }
}

juce::Path ArcVisualizer::makeBolt (juce::Point<float> start, juce::Point<float> end, int detail,
                                    float amplitude, juce::Random& rng) const
{
    // Midpoint displacement: each pass splits every segment and pushes its middle
    // sideways by a random amount that halves at each level. This gives the
    // natural, self-similar shape of a spark rather than a regular zigzag.
    std::vector<juce::Point<float>> points { start, end };
    const auto delta = end - start;
    const auto normal = juce::Point<float> (-delta.y, delta.x) / std::max (1.0f, delta.getDistanceFromOrigin());

    float offset = amplitude;
    for (int pass = 0; pass < detail; ++pass)
    {
        std::vector<juce::Point<float>> refined;
        refined.reserve (points.size() * 2);

        for (size_t i = 0; i + 1 < points.size(); ++i)
        {
            const auto mid = (points[i] + points[i + 1]) * 0.5f + normal * ((rng.nextFloat() * 2.0f - 1.0f) * offset);
            refined.push_back (points[i]);
            refined.push_back (mid);
        }

        refined.push_back (points.back());
        points = std::move (refined);
        offset *= 0.55f;
    }

    juce::Path path;
    path.startNewSubPath (points.front());
    for (size_t i = 1; i < points.size(); ++i)
        path.lineTo (points[i]);

    return path;
}

void ArcVisualizer::strokeGlow (juce::Graphics& g, const juce::Path& path, float intensity, float thickness) const
{
    // Wide faint strokes for the glow, then a thin hot core.
    const juce::PathStrokeType::JointStyle joint = juce::PathStrokeType::mitered;
    g.setColour (kArcOuter.withAlpha (0.07f * intensity));
    g.strokePath (path, juce::PathStrokeType (thickness * 6.0f, joint, juce::PathStrokeType::rounded));
    g.setColour (kArcOuter.withAlpha (0.22f * intensity));
    g.strokePath (path, juce::PathStrokeType (thickness * 2.6f, joint, juce::PathStrokeType::rounded));
    g.setColour (kArcCore.withAlpha (juce::jlimit (0.0f, 1.0f, 0.3f + 0.7f * intensity)));
    g.strokePath (path, juce::PathStrokeType (thickness, joint, juce::PathStrokeType::rounded));
}

void ArcVisualizer::drawBezel (juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    // Moulded plastic frame, evenly lit, with a dark lip around the tube
    g.setColour (kBezel);
    g.fillRoundedRectangle (bounds, kBezelRadius);

    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawHorizontalLine (juce::roundToInt (bounds.getY()) + 1, bounds.getX() + kBezelRadius, bounds.getRight() - kBezelRadius);

    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (bounds.reduced (kBezelWidth - 1.0f), kScreenRadius + 1.0f, 1.5f);
}

void ArcVisualizer::drawGlass (juce::Graphics& g, juce::Rectangle<float> screen, float glow) const
{
    // Scanlines
    g.setColour (juce::Colours::black.withAlpha (0.15f));
    for (float y = screen.getY() + 1.0f; y < screen.getBottom(); y += 2.0f)
        g.drawHorizontalLine (juce::roundToInt (y), screen.getX(), screen.getRight());

    // Vignette towards the curved edges of the tube
    juce::ColourGradient vignette (juce::Colours::transparentBlack, screen.getCentreX(), screen.getCentreY(),
                                   juce::Colours::black.withAlpha (0.45f), screen.getX(), screen.getY(), true);
    g.setGradientFill (vignette);
    g.fillRoundedRectangle (screen, kScreenRadius);

    // Reflection of the room on the glass, top left
    juce::ColourGradient reflection (juce::Colours::white.withAlpha (0.09f), screen.getX(), screen.getY(),
                                     juce::Colours::transparentWhite, screen.getX() + screen.getWidth() * 0.45f,
                                     screen.getY() + screen.getHeight() * 0.7f, false);
    g.setGradientFill (reflection);
    g.fillRoundedRectangle (screen.withHeight (screen.getHeight() * 0.55f), kScreenRadius);

    // Phosphor bloom: the whole tube warms up on loud hits
    if (glow > 0.0f)
    {
        g.setColour (kArcOuter.withAlpha (0.06f * glow));
        g.fillRoundedRectangle (screen, kScreenRadius);
    }
}

void ArcVisualizer::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto screen = bounds.reduced (kBezelWidth);

    // The editor header shows around the rounded corners
    g.fillAll (Theme::header);
    drawBezel (g, bounds);

    // Tube background: warm centre fading to black
    g.setGradientFill (juce::ColourGradient (kScreenCentre, screen.getCentreX(), screen.getCentreY(),
                                             kScreenEdge, screen.getX(), screen.getY(), true));
    g.fillRoundedRectangle (screen, kScreenRadius);

    g.saveState();
    juce::Path tube;
    tube.addRoundedRectangle (screen, kScreenRadius);
    g.reduceClipRegion (tube);

    // Faint graticule with a centre line
    g.setColour (kGrid);
    for (float x = screen.getX() + 8.0f; x < screen.getRight(); x += 8.0f)
        g.drawVerticalLine (juce::roundToInt (x), screen.getY(), screen.getBottom());
    g.drawHorizontalLine (juce::roundToInt (screen.getCentreY()), screen.getX(), screen.getRight());

    if (energy < 0.01f)
    {
        // Idle: a faint, slightly trembling trace
        auto idle = makeBolt ({ screen.getX() - 2.0f, screen.getCentreY() },
                              { screen.getRight() + 2.0f, screen.getCentreY() }, 4, 0.8f, random);
        g.setColour (kArcOuter.withAlpha (0.3f));
        g.strokePath (idle, juce::PathStrokeType (1.0f));
    }
    else
    {
        // A faint second strand behind the main one, as in a real discharge
        strokeSpectralBolt (g, makeSpectralBolt (screen, 0.7f), screen, 0.45f);
        const auto main = makeSpectralBolt (screen, 1.0f);
        strokeSpectralBolt (g, main, screen, 1.0f);

        // On a fresh hit: branches from the frequency region that just rose the most
        if (flash > 0.25f && bandShape[static_cast<size_t> (flashBand)] > 0.3f)
        {
            const float position = (static_cast<float> (flashBand) + 0.5f) / static_cast<float> (kNumBands);
            const auto index = juce::jlimit<size_t> (1, main.size() - 2, static_cast<size_t> (position * static_cast<float> (main.size() - 1)));
            const float strength = bandShape[static_cast<size_t> (flashBand)];
            const int numForks = 1 + random.nextInt (3);

            for (int i = 0; i < numForks; ++i)
            {
                const auto from = main[juce::jlimit<size_t> (1, main.size() - 2, index + static_cast<size_t> (random.nextInt (5))) - 1];
                const auto to = from + juce::Point<float> ((random.nextFloat() - 0.5f) * 20.0f,
                                                           (random.nextBool() ? 1.0f : -1.0f) * screen.getHeight() * 0.4f * (0.5f + 0.5f * random.nextFloat()));
                strokeGlow (g, makeBolt (from, to, 3, 4.0f, random), flash * strength, 0.6f);
            }
        }
    }

    drawGlass (g, screen, energy);
    g.restoreState();
}
