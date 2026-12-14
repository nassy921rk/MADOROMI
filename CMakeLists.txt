cmake_minimum_required(VERSION 3.22)
project(MADOROMI VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(MADOROMI_LINUX_MINIMAL "Linux build without optional X11/ALSA headers (testing only)" OFF)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.5 GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(MADOROMI
    COMPANY_NAME "BedroomLab"
    PLUGIN_MANUFACTURER_CODE Blab
    PLUGIN_CODE Mdrm
    PRODUCT_NAME "MADOROMI"
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Instrument Synth)

target_sources(MADOROMI PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(MADOROMI PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
if(MADOROMI_LINUX_MINIMAL)
    target_compile_definitions(MADOROMI PUBLIC JUCE_USE_XINPUT=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0
        JUCE_USE_XCURSOR=0 JUCE_ALSA=0 JUCE_JACK=0)
endif()
target_link_libraries(MADOROMI PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# sound engine test (no JUCE needed)
add_executable(render tests/render.cpp)

# whole plug-in test (also draws the screen)
add_executable(plugintest EXCLUDE_FROM_ALL tests/plugin.cpp)
target_link_libraries(plugintest PRIVATE MADOROMI)
target_include_directories(plugintest PRIVATE $<TARGET_PROPERTY:MADOROMI,INCLUDE_DIRECTORIES>)
target_compile_definitions(plugintest PRIVATE $<TARGET_PROPERTY:MADOROMI,COMPILE_DEFINITIONS>)
