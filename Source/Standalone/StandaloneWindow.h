#pragma once

#include "OptionsButton.h"
#include "PluginInstance.h"
#include "WindowControls.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <memory>

// Content of the standalone window: a dark title strip (our window buttons on the
// left, Options on the right, drag to move the window) above the plug-in editor.
class StandaloneContent : public juce::Component,
                          private juce::ComponentListener,
                          private juce::Timer
{
public:
    static constexpr int kTitleHeight = 22;

    explicit StandaloneContent (PluginInstance& pluginInstance);
    ~StandaloneContent() override;

    std::function<void()> onCloseRequested;

    // Sizes this component and the window around the editor.
    void fitToEditor();

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;

private:
    void componentMovedOrResized (juce::Component& component, bool wasMoved, bool wasResized) override;
    void timerCallback() override;

    void createEditor();
    void deleteEditor();
    void showOptionsMenu();
    void resetToDefaultState();

    PluginInstance& instance;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    WindowControls windowControls;
    OptionsButton optionsButton;
    juce::ComponentDragger windowDragger;
    bool usingFallbackDrag = false;
};

// Native window whose title bar is hidden (LePlayer style): the title strip of
// StandaloneContent replaces it. Each window owns its FavKicks (plug-in and audio).
class StandaloneWindow : public juce::DocumentWindow
{
public:
    StandaloneWindow (const juce::String& title, std::unique_ptr<PluginInstance> pluginInstance);
    ~StandaloneWindow() override;

    // Called by the close button and the window's own close control
    std::function<void()> onCloseRequested;
    void closeButtonPressed() override;

    PluginInstance& getPluginInstance();

private:
    std::unique_ptr<PluginInstance> instance;   // Outlives the content (the editor)
};
