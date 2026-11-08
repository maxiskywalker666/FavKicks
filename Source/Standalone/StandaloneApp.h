#pragma once

#include "StandaloneWindow.h"

#include <memory>

// FavKicks standalone application (JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP), in windows
// styled like LePlayer. Like LePlayer, Cmd+N opens another window: a separate FavKicks
// with its own audio device, playing alongside the others. The oldest open window's
// state is the one kept for the next launch.
class FavKicksStandaloneApp : public juce::JUCEApplication,
                              public juce::MenuBarModel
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

    // Commands: New Window (Cmd+N) and Close Window (Cmd+W)
    juce::ApplicationCommandTarget* getNextCommandTarget() override;
    void getAllCommands (juce::Array<juce::CommandID>& commands) override;
    void getCommandInfo (juce::CommandID commandID, juce::ApplicationCommandInfo& result) override;
    bool perform (const InvocationInfo& info) override;

    // Native menu bar (macOS), so the shortcuts work from any window
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int topLevelMenuIndex, const juce::String& menuName) override;
    void menuItemSelected (int menuItemID, int topLevelMenuIndex) override;

private:
    enum CommandIds
    {
        newWindow = 0x2001,
        closeWindow
    };

    StandaloneWindow* createWindow (bool restoreSavedState);
    void closeWindowLater (StandaloneWindow* window);
    StandaloneWindow* getActiveWindow();
    void saveSettings();   // State, audio setup and position of the oldest window

    juce::ApplicationProperties appProperties;
    juce::ApplicationCommandManager commandManager;
    juce::OwnedArray<StandaloneWindow> windows;
    juce::Component::SafePointer<StandaloneWindow> lastActiveWindow;
};
