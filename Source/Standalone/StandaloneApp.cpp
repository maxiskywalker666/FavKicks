#include "StandaloneApp.h"

namespace
{
    // Keys of JUCE's own standalone app, so earlier settings carry over
    constexpr const char* kStateKey = "filterState";
    constexpr const char* kAudioSetupKey = "audioSetup";
    constexpr const char* kWindowXKey = "windowX";
    constexpr const char* kWindowYKey = "windowY";
    constexpr int kCascadeStep = 24;   // New windows are offset from the active one
}

FavKicksStandaloneApp::FavKicksStandaloneApp()
{
    juce::PropertiesFile::Options options;
    options.applicationName = juce::CharPointer_UTF8 (JucePlugin_Name);
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
   #if JUCE_LINUX || JUCE_BSD
    options.folderName = "~/.config";
   #else
    options.folderName = "";
   #endif

    appProperties.setStorageParameters (options);
}

const juce::String FavKicksStandaloneApp::getApplicationName()
{
    return juce::CharPointer_UTF8 (JucePlugin_Name);
}

const juce::String FavKicksStandaloneApp::getApplicationVersion()
{
    return JucePlugin_VersionString;
}

bool FavKicksStandaloneApp::moreThanOneInstanceAllowed()
{
    return true;
}

void FavKicksStandaloneApp::anotherInstanceStarted (const juce::String&)
{
}

void FavKicksStandaloneApp::initialise (const juce::String&)
{
    commandManager.registerAllCommandsForTarget (this);
    setApplicationCommandManagerToWatch (&commandManager);
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (this);
   #endif

    if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
        return;

    createWindow (true);
}

void FavKicksStandaloneApp::shutdown()
{
    setApplicationCommandManagerToWatch (nullptr);
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif

    windows.clear();
    appProperties.saveIfNeeded();
}

void FavKicksStandaloneApp::systemRequestedQuit()
{
    saveSettings();

    if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())
    {
        juce::Timer::callAfterDelay (100, []
        {
            if (auto* app = juce::JUCEApplicationBase::getInstance())
                app->systemRequestedQuit();
        });
    }
    else
    {
        quit();
    }
}

StandaloneWindow* FavKicksStandaloneApp::createWindow (bool restoreSavedState)
{
    auto* settings = appProperties.getUserSettings();

    // A new window starts on the same audio device as the active one.
    std::unique_ptr<juce::XmlElement> audioSetup;
    auto* active = getActiveWindow();
    if (active != nullptr)
        audioSetup = active->getPluginInstance().getAudioSetup();
    else if (settings != nullptr)
        audioSetup = settings->getXmlValue (kAudioSetupKey);

    // The first window comes back as it was; the others start as a new FavKicks.
    juce::MemoryBlock state;
    const bool hasState = restoreSavedState && settings != nullptr
                       && state.fromBase64Encoding (settings->getValue (kStateKey)) && state.getSize() > 0;

    auto instance = std::make_unique<PluginInstance> (audioSetup.get(), hasState ? &state : nullptr);
    auto* window = new StandaloneWindow (getApplicationName(), std::move (instance));
    window->onCloseRequested = [this, window] { closeWindowLater (window); };
    window->addKeyListener (commandManager.getKeyMappings());   // Shortcuts without a menu bar (Windows, Linux)

    if (active != nullptr)
    {
        window->setTopLeftPosition (active->getX() + kCascadeStep, active->getY() + kCascadeStep);
    }
    else if (settings != nullptr && settings->containsKey (kWindowXKey))
    {
        window->setTopLeftPosition (settings->getIntValue (kWindowXKey), settings->getIntValue (kWindowYKey));
    }

    windows.add (window);
    lastActiveWindow = window;
    commandManager.commandStatusChanged();
    return window;
}

void FavKicksStandaloneApp::closeWindowLater (StandaloneWindow* window)
{
    // The last window: the app quits with it, keeping its state.
    if (windows.size() <= 1)
    {
        systemRequestedQuit();
        return;
    }

    // A window cannot be deleted from inside its own callback.
    juce::MessageManager::callAsync ([this, safeWindow = juce::Component::SafePointer<StandaloneWindow> (window)]
    {
        if (auto* w = safeWindow.getComponent())
        {
            windows.removeObject (w);
            commandManager.commandStatusChanged();
        }
    });
}

StandaloneWindow* FavKicksStandaloneApp::getActiveWindow()
{
    for (auto* window : windows)
    {
        if (window->isActiveWindow())
        {
            lastActiveWindow = window;
            return window;
        }
    }

    // A dialog may be in front: the last active window keeps the commands.
    if (auto* window = lastActiveWindow.getComponent())
        return window;

    return windows.getLast();
}

void FavKicksStandaloneApp::saveSettings()
{
    auto* settings = appProperties.getUserSettings();
    auto* window = windows.getFirst();
    if (settings == nullptr || window == nullptr)
        return;

    auto& instance = window->getPluginInstance();
    settings->setValue (kStateKey, instance.getState().toBase64Encoding());
    if (auto audioSetup = instance.getAudioSetup())
        settings->setValue (kAudioSetupKey, audioSetup.get());
    settings->setValue (kWindowXKey, window->getX());
    settings->setValue (kWindowYKey, window->getY());
    settings->saveIfNeeded();
}

juce::ApplicationCommandTarget* FavKicksStandaloneApp::getNextCommandTarget()
{
    return nullptr;
}

void FavKicksStandaloneApp::getAllCommands (juce::Array<juce::CommandID>& commands)
{
    juce::JUCEApplication::getAllCommands (commands);   // Keeps the standard quit command
    commands.addArray ({ newWindow, closeWindow });
}

void FavKicksStandaloneApp::getCommandInfo (juce::CommandID commandID, juce::ApplicationCommandInfo& result)
{
    switch (commandID)
    {
        case newWindow:
            result.setInfo ("New Window", "Open another FavKicks", "File", 0);
            result.addDefaultKeypress ('n', juce::ModifierKeys::commandModifier);
            break;

        case closeWindow:
            result.setInfo ("Close Window", "Close the active FavKicks", "File", 0);
            result.addDefaultKeypress ('w', juce::ModifierKeys::commandModifier);
            result.setActive (! windows.isEmpty());
            break;

        default:
            juce::JUCEApplication::getCommandInfo (commandID, result);
            break;
    }
}

bool FavKicksStandaloneApp::perform (const InvocationInfo& info)
{
    switch (info.commandID)
    {
        case newWindow:
            createWindow (false);
            return true;

        case closeWindow:
            if (auto* window = getActiveWindow())
                closeWindowLater (window);
            return true;

        default:
            return juce::JUCEApplication::perform (info);
    }
}

juce::StringArray FavKicksStandaloneApp::getMenuBarNames()
{
    return { "File" };
}

juce::PopupMenu FavKicksStandaloneApp::getMenuForIndex (int topLevelMenuIndex, const juce::String&)
{
    juce::PopupMenu menu;
    if (topLevelMenuIndex == 0)
    {
        // Command items carry their key equivalents into the macOS menu bar.
        menu.addCommandItem (&commandManager, newWindow);
        menu.addSeparator();
        menu.addCommandItem (&commandManager, closeWindow);
    }
    return menu;
}

void FavKicksStandaloneApp::menuItemSelected (int, int)
{
    // Command items are dispatched by the command manager.
}

// The standalone wrapper asks for the application here (JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP).
juce::JUCEApplicationBase* juce_CreateApplication();
juce::JUCEApplicationBase* juce_CreateApplication()
{
    return new FavKicksStandaloneApp();
}
