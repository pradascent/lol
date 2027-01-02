cmake_minimum_required(VERSION 3.22)

project(LOL VERSION 1.1.0)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(JUCE)

juce_add_plugin(LOL
    COMPANY_NAME "LOL Audio"
    PLUGIN_MANUFACTURER_CODE LOLA
    PLUGIN_CODE L001
    FORMATS VST3
    PRODUCT_NAME "LOL"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

juce_add_binary_data(LOLCanvas
    NAMESPACE CanvasData
    HEADER_NAME LOLCanvasData.h
    SOURCES
        Assets/Canvas/linen.png
        Assets/Canvas/panel.png
        Assets/Canvas/paint-stroke-00.png
        Assets/Canvas/paint-stroke-01.png
        Assets/Canvas/paint-stroke-02.png
        Assets/Canvas/paint-stroke-03.png
        Assets/Canvas/paint-stroke-04.png
        Assets/Canvas/paint-stroke-05.png
        Assets/Canvas/paint-stroke-06.png
        Assets/Canvas/paint-stroke-07.png
        Assets/Canvas/pearl-knob.png
        Assets/Canvas/amethyst-button.png
        Assets/Canvas/ivory-button.png
)

juce_generate_juce_header(LOL)

target_sources(LOL
    PRIVATE
        PluginProcessor.cpp
        PluginEditor.cpp
)

target_compile_features(LOL PRIVATE cxx_std_17)
if(MSVC)
    target_compile_options(LOL PRIVATE /MP2)
endif()

# The synth uses neither embedded browser views nor network transfers.
target_compile_definitions(LOL PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)


target_link_libraries(LOL
    PRIVATE
        LOLCanvas
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

option(LOL_VERIFY "Build offline checks using the same processor objects as VST3" OFF)
if(LOL_VERIFY)
    target_sources(LOL PRIVATE Probe.cpp)
    add_executable(PearlChecks ProbeMain.cpp)
    target_link_libraries(PearlChecks PRIVATE LOL)

    add_executable(HostCheck HostCheck.cpp)
    target_compile_features(HostCheck PRIVATE cxx_std_17)
    target_compile_definitions(HostCheck PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(HostCheck PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
endif()
