cmake_minimum_required(VERSION 3.22)
project(FavKicks VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE lives in the project folder (will become a git submodule, like in LePlayer)
add_subdirectory(JUCE)

set(PLUGIN_PRODUCT_NAME "FavKicks")

# AU only exists on macOS
if (APPLE)
    set(FAVKICKS_FORMATS AU VST3 Standalone)
else()
    set(FAVKICKS_FORMATS VST3 Standalone)
endif()

juce_add_plugin(FavKicks
        PRODUCT_NAME "${PLUGIN_PRODUCT_NAME}"
        VERSION "${PROJECT_VERSION}"
        COMPANY_NAME "Maxime"
        COMPANY_COPYRIGHT "Copyright © 2026 Software de Boiron"
        BUNDLE_ID "com.maxime.favkicks"
        PLUGIN_MANUFACTURER_CODE Mxbr
        PLUGIN_CODE Kklb
        FORMATS ${FAVKICKS_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        VST3_CATEGORIES Instrument Drum
        # Copies the AU/VST3 into ~/Library/Audio/Plug-Ins after each build
        COPY_PLUGIN_AFTER_BUILD TRUE
)

target_sources(FavKicks PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/KickLibrary.cpp
    Source/PatternLibrary.cpp
    Source/NoteLocks.cpp
    Source/Automation.cpp
    Source/Dsp/DspUtils.cpp
    Source/Dsp/KickModels.cpp
    Source/Dsp/Envelope.cpp
    Source/Dsp/MultiFilter.cpp
    Source/Dsp/KickVoice.cpp
    Source/Dsp/KickEngine.cpp
    Source/Dsp/StepSequencer.cpp
    Source/Dsp/KickCompressor.cpp
    Source/Dsp/SampleAlign.cpp
    Source/Dsp/BandAnalyzer.cpp
    Source/UI/Theme.cpp
    Source/UI/FavKicksLookAndFeel.cpp
    Source/UI/ModelKeyButton.cpp
    Source/UI/StepButton.cpp
    Source/UI/RecordButton.cpp
    Source/UI/BendKeys.cpp
    Source/UI/TempoSlider.cpp
    Source/UI/DisplaySlider.cpp
    Source/UI/ArcVisualizer.cpp
)

# Embedded resources: fonts (SIL Open Font License, see Resources/Fonts/OFL-*.txt)
# and the 707 kick sample
juce_add_binary_data(FavKicksBinaryData
        SOURCES
        Resources/Fonts/BarlowCondensed-SemiBold.ttf
        Resources/Fonts/BarlowCondensed-Bold.ttf
        Resources/Fonts/IBMPlexMono-Regular.ttf
        Resources/Samples/TR707-Kick.wav
        Resources/Samples/TR707-Kick2.wav
        Resources/Samples/LinnDrum-Kick.wav)

target_include_directories(FavKicks PRIVATE
    Source
)

target_compile_definitions(FavKicks PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(FavKicks
    PRIVATE
        FavKicksBinaryData
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Offline render tool (no JUCE): writes one WAV per model for quick listening tests.
add_executable(RenderKicks
    Tools/RenderKicks.cpp
    Tools/WavWriter.cpp
    Source/Dsp/DspUtils.cpp
    Source/Dsp/KickCompressor.cpp
    Source/Dsp/KickModels.cpp
    Source/Dsp/Envelope.cpp
    Source/Dsp/MultiFilter.cpp
    Source/Dsp/KickVoice.cpp
    Source/Dsp/KickEngine.cpp
)

# Standalone app: our own window, styled like LePlayer (hidden title bar, own buttons,
# Options at the top right). Only the standalone target builds these files.
if(TARGET FavKicks_Standalone)
    target_compile_definitions(FavKicks_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
    target_sources(FavKicks_Standalone PRIVATE
        Source/Standalone/StandaloneApp.cpp
        Source/Standalone/StandaloneWindow.cpp
        Source/Standalone/WindowControls.cpp
        Source/Standalone/OptionsButton.cpp
        Source/Standalone/PluginInstance.cpp
        Source/Standalone/AudioSettingsWindow.cpp)

    if(APPLE)
        target_sources(FavKicks_Standalone PRIVATE Source/Standalone/NativeWindow.mm)
    else()
        target_sources(FavKicks_Standalone PRIVATE Source/Standalone/NativeWindow.cpp)
    endif()
endif()
