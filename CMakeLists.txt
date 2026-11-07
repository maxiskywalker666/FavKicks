cmake_minimum_required(VERSION 3.22)
project(KickLab VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE lives in the project folder (will become a git submodule, like in LePlayer)
add_subdirectory(JUCE)

set(PLUGIN_PRODUCT_NAME "KickLab")

# AU only exists on macOS
if (APPLE)
    set(KICKLAB_FORMATS AU VST3 Standalone)
else()
    set(KICKLAB_FORMATS VST3 Standalone)
endif()

juce_add_plugin(KickLab
        PRODUCT_NAME "${PLUGIN_PRODUCT_NAME}"
        VERSION "${PROJECT_VERSION}"
        COMPANY_NAME "Maxime"
        COMPANY_COPYRIGHT "Copyright © 2026 Software de Boiron"
        BUNDLE_ID "com.maxime.kicklab"
        PLUGIN_MANUFACTURER_CODE Mxbr
        PLUGIN_CODE Kklb
        FORMATS ${KICKLAB_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        VST3_CATEGORIES Instrument Drum
        # Copies the AU/VST3 into ~/Library/Audio/Plug-Ins after each build
        COPY_PLUGIN_AFTER_BUILD TRUE
)

target_sources(KickLab PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/SampleTabs.cpp
    Source/Dsp/DspUtils.cpp
    Source/Dsp/KickModels.cpp
    Source/Dsp/KickVoice.cpp
    Source/Dsp/KickEngine.cpp
    Source/Dsp/KickCompressor.cpp
    Source/Dsp/SampleAlign.cpp
    Source/Dsp/BandAnalyzer.cpp
    Source/UI/Theme.cpp
    Source/UI/KickLabLookAndFeel.cpp
    Source/UI/ModelKeyButton.cpp
    Source/UI/ArcVisualizer.cpp
)

# Embedded resources: fonts (SIL Open Font License, see Resources/Fonts/OFL-*.txt)
# and the 707 kick sample
juce_add_binary_data(KickLabBinaryData
        SOURCES
        Resources/Fonts/BarlowCondensed-SemiBold.ttf
        Resources/Fonts/BarlowCondensed-Bold.ttf
        Resources/Fonts/IBMPlexMono-Regular.ttf
        Resources/Samples/TR707-Kick.wav
        Resources/Samples/TR707-Kick2.wav)

target_include_directories(KickLab PRIVATE
    Source
)

target_compile_definitions(KickLab PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(KickLab
    PRIVATE
        KickLabBinaryData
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
    Source/Dsp/KickVoice.cpp
    Source/Dsp/KickEngine.cpp
)
