#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <memory>

// One FavKicks of the standalone app: the plug-in with its own audio device and MIDI
// inputs. Each window has one, so several FavKicks can play side by side.
class PluginInstance
{
public:
    // audioSetup: device settings to start from (null: the default device).
    // state: plug-in state to restore (null: a new FavKicks).
    PluginInstance (const juce::XmlElement* audioSetup, const juce::MemoryBlock* state);
    ~PluginInstance();

    juce::AudioProcessor* getProcessor() const;
    juce::AudioDeviceManager& getDeviceManager();
    int getNumOutputChannels() const;

    juce::MemoryBlock getState() const;
    std::unique_ptr<juce::XmlElement> getAudioSetup() const;

    // Replaces the plug-in with a new one in its default state. Close its editor first.
    void resetPlugin();

    // Save or load the plug-in state as a file, through a file chooser
    void askToSaveState();
    void askToLoadState();

private:
    void createPlugin();

    juce::AudioDeviceManager deviceManager;
    juce::AudioProcessorPlayer player;
    std::unique_ptr<juce::AudioProcessor> processor;
    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginInstance)
};
