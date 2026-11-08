#include "PluginInstance.h"

#include <juce_audio_plugin_client/detail/juce_CreatePluginFilter.h>

namespace
{
    const char* const kStateFilePattern = "*.favkicks";
}

PluginInstance::PluginInstance (const juce::XmlElement* audioSetup, const juce::MemoryBlock* state)
{
    createPlugin();

    deviceManager.initialise (0, getNumOutputChannels(), audioSetup, true);
    deviceManager.addAudioCallback (&player);
    deviceManager.addMidiInputDeviceCallback ({}, &player);   // Every enabled MIDI input

    if (state != nullptr && state->getSize() > 0)
        processor->setStateInformation (state->getData(), static_cast<int> (state->getSize()));

    player.setProcessor (processor.get());
}

PluginInstance::~PluginInstance()
{
    player.setProcessor (nullptr);
    deviceManager.removeMidiInputDeviceCallback ({}, &player);
    deviceManager.removeAudioCallback (&player);
    deviceManager.closeAudioDevice();
    processor = nullptr;
}

void PluginInstance::createPlugin()
{
    processor = juce::createPluginFilterOfType (juce::AudioProcessor::wrapperType_Standalone);
    processor->disableNonMainBuses();
    processor->setRateAndBufferSizeDetails (44100, 512);
}

juce::AudioProcessor* PluginInstance::getProcessor() const
{
    return processor.get();
}

juce::AudioDeviceManager& PluginInstance::getDeviceManager()
{
    return deviceManager;
}

int PluginInstance::getNumOutputChannels() const
{
    return processor != nullptr ? processor->getMainBusNumOutputChannels() : 2;
}

juce::MemoryBlock PluginInstance::getState() const
{
    juce::MemoryBlock data;
    if (processor != nullptr)
        processor->getStateInformation (data);
    return data;
}

std::unique_ptr<juce::XmlElement> PluginInstance::getAudioSetup() const
{
    return deviceManager.createStateXml();
}

void PluginInstance::resetPlugin()
{
    player.setProcessor (nullptr);
    processor = nullptr;
    createPlugin();
    player.setProcessor (processor.get());
}

void PluginInstance::askToSaveState()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Save current state", juce::File(), kStateFilePattern);
    const auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                     | juce::FileBrowserComponent::warnAboutOverwriting;

    fileChooser->launchAsync (flags, [this] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (file == juce::File())
            return;

        const auto data = getState();
        if (! file.replaceWithData (data.getData(), data.getSize()))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Error whilst saving",
                                                    "Couldn't write to the specified file!");
    });
}

void PluginInstance::askToLoadState()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Load a saved state", juce::File(), kStateFilePattern);
    const auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;

    fileChooser->launchAsync (flags, [this] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (file == juce::File())
            return;

        juce::MemoryBlock data;
        if (file.loadFileAsData (data) && processor != nullptr)
            processor->setStateInformation (data.getData(), static_cast<int> (data.getSize()));
        else
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Error whilst loading",
                                                    "Couldn't read from the specified file!");
    });
}
