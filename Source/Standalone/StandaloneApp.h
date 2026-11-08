#pragma once

#include "StandaloneWindow.h"

#include <memory>

// FavKicks standalone application (JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP): JUCE's plug-in
// holder for audio and MIDI, in a window styled like LePlayer.
class FavKicksStandaloneApp : public juce::JUCEApplication
{
public:
    FavKicksStandaloneApp();

    const juce::String getApplicationName() override;
    const juce::String getApplicationVersion() override;
    bool moreThanOneInstanceAllowed() override;
    void anotherInstanceStarted (const juce::String& commandLine) override;

    void initialise (const juce::String& commandLine) override;
    void shutdown() override;
    void systemRequestedQuit() override;

private:
    juce::ApplicationProperties appProperties;
    std::unique_ptr<juce::StandalonePluginHolder> pluginHolder;
    std::unique_ptr<StandaloneWindow> mainWindow;
};
