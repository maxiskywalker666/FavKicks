#include "AudioSettingsWindow.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include "../UI/FavKicksLookAndFeel.h"
#include "../UI/Theme.h"

namespace
{
    // The FavKicks look on a dark panel: light text, display-style fields, red ticks.
    class SettingsLookAndFeel : public FavKicksLookAndFeel
    {
    public:
        SettingsLookAndFeel()
        {
            setColour (juce::ResizableWindow::backgroundColourId, Theme::header);
            setColour (juce::Label::textColourId, Theme::headerSubText);
            setColour (juce::ComboBox::backgroundColourId, Theme::display);
            setColour (juce::ComboBox::textColourId, Theme::headerText);
            setColour (juce::ComboBox::outlineColourId, Theme::headerSubText.withAlpha (0.5f));
            setColour (juce::ComboBox::arrowColourId, Theme::headerSubText);
            setColour (juce::ListBox::backgroundColourId, Theme::display);
            setColour (juce::ListBox::outlineColourId, Theme::headerSubText.withAlpha (0.5f));
            setColour (juce::ListBox::textColourId, Theme::headerText);
            setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
            setColour (juce::TextButton::textColourOffId, Theme::headerText);
            setColour (juce::TextButton::textColourOnId, Theme::headerText);
            setColour (juce::ToggleButton::textColourId, Theme::headerText);
            setColour (juce::Slider::textBoxTextColourId, Theme::headerText);
        }

        void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
        {
            const auto bounds = juce::Rectangle<int> (width, height).toFloat().reduced (0.5f);
            g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
            g.fillRoundedRectangle (bounds, 4.0f);
            g.setColour (box.findColour (juce::ComboBox::outlineColourId).withMultipliedAlpha (box.isMouseOver (true) ? 1.6f : 1.0f));
            g.drawRoundedRectangle (bounds, 4.0f, 1.0f);

            // Small chevron on the right
            const auto arrow = juce::Rectangle<float> (static_cast<float> (width - 22), 0.0f, 12.0f, static_cast<float> (height))
                                   .withSizeKeepingCentre (8.0f, 5.0f);
            juce::Path path;
            path.startNewSubPath (arrow.getX(), arrow.getY());
            path.lineTo (arrow.getCentreX(), arrow.getBottom());
            path.lineTo (arrow.getRight(), arrow.getY());
            g.setColour (box.findColour (juce::ComboBox::arrowColourId).withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.4f));
            g.strokePath (path, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        void drawTickBox (juce::Graphics& g, juce::Component&, float x, float y, float w, float h,
                          bool ticked, bool isEnabled, bool isMouseOverButton, bool) override
        {
            const auto box = juce::Rectangle<float> (x, y, w, h).reduced (1.0f);
            const float alpha = isEnabled ? 1.0f : 0.4f;
            g.setColour (Theme::headerSubText.withAlpha (alpha * (isMouseOverButton ? 1.0f : 0.7f)));
            g.drawRoundedRectangle (box, 3.0f, 1.5f);

            if (ticked)
            {
                g.setColour (Theme::accent.withMultipliedAlpha (alpha));
                g.fillRoundedRectangle (box.reduced (3.5f), 2.0f);
            }
        }

        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool isMouseOverButton, bool isButtonDown) override
        {
            // Tick box and text, light on the dark panel
            const float boxSize = juce::jmin (18.0f, static_cast<float> (button.getHeight()) - 4.0f);
            drawTickBox (g, button, 2.0f, (static_cast<float> (button.getHeight()) - boxSize) * 0.5f, boxSize, boxSize,
                         button.getToggleState(), button.isEnabled(), isMouseOverButton, isButtonDown);

            g.setFont (Theme::labelFont (16.0f));
            g.setColour (Theme::headerText.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
            g.drawText (button.getButtonText(), button.getLocalBounds().withTrimmedLeft (juce::roundToInt (boxSize) + 10),
                        juce::Justification::centredLeft);
        }

        juce::Font getLabelFont (juce::Label&) override
        {
            return Theme::labelFont (16.0f);
        }
    };

    // The device selector with the dark look, sized to what it shows.
    class SettingsContent : public juce::Component
    {
    public:
        SettingsContent (juce::AudioDeviceManager& deviceManager, int numOutputChannels)
            : selector (deviceManager, 0, 0, 1, juce::jmax (1, numOutputChannels), true, false, true, false)
        {
            setLookAndFeel (&lookAndFeel);
            addAndMakeVisible (selector);
            setSize (500, 400);
        }

        ~SettingsContent() override
        {
            setLookAndFeel (nullptr);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (Theme::header);
            g.setColour (Theme::accent);
            g.fillRect (getLocalBounds().removeFromTop (3));
        }

        void resized() override
        {
            selector.setBounds (getLocalBounds().withTrimmedTop (12).reduced (8, 0));
        }

        void childBoundsChanged (juce::Component* child) override
        {
            // The selector grows with the options it shows (advanced settings, channel lists).
            if (child == &selector && selector.getHeight() + 12 != getHeight())
                setSize (getWidth(), selector.getHeight() + 12);
        }

    private:
        SettingsLookAndFeel lookAndFeel;   // Declared first: outlives the selector
        juce::AudioDeviceSelectorComponent selector;
    };
}

void AudioSettingsWindow::show (juce::AudioDeviceManager& deviceManager, int numOutputChannels)
{
    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (new SettingsContent (deviceManager, numOutputChannels));
    options.dialogTitle = "Audio/MIDI Settings";
    options.dialogBackgroundColour = Theme::header;
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.launchAsync();
}
