#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

// Audio/MIDI settings of one standalone window, in the dark FavKicks style
// (JUCE's device selector, restyled). Opens a dialog window; returns at once.
namespace AudioSettingsWindow
{
    void show (juce::AudioDeviceManager& deviceManager, int numOutputChannels);
}
