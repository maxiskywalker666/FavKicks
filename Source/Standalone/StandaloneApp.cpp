#include "StandaloneApp.h"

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
    // Same settings as JUCE's own standalone app, so audio/MIDI choices carry over.
    pluginHolder = std::make_unique<juce::StandalonePluginHolder> (appProperties.getUserSettings(), false);

    if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
        return;

    mainWindow = std::make_unique<StandaloneWindow> (getApplicationName(), *pluginHolder);
}

void FavKicksStandaloneApp::shutdown()
{
    mainWindow = nullptr;
    pluginHolder = nullptr;
    appProperties.saveIfNeeded();
}

void FavKicksStandaloneApp::systemRequestedQuit()
{
    if (pluginHolder != nullptr)
        pluginHolder->savePluginState();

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

// The standalone wrapper asks for the application here (JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP).
juce::JUCEApplicationBase* juce_CreateApplication();
juce::JUCEApplicationBase* juce_CreateApplication()
{
    return new FavKicksStandaloneApp();
}
