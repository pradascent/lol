
cmake_minimum_required(VERSION 3.22)

project(LOL VERSION 1.0.0)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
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
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

juce_generate_juce_header(LOL)

target_sources(LOL
    PRIVATE
        PluginProcessor.cpp
        PluginEditor.cpp
)

target_compile_features(LOL PRIVATE cxx_std_17)

juce_add_binary_data(LOLAssets SOURCES inter_medium.otf inter_semibold.otf sound_bg.png knob.png pages_bg.jpg list_bg.jpg)

target_link_libraries(LOL
    PRIVATE
        LOLAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

