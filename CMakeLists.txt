cmake_minimum_required(VERSION 3.22)
project(Slowdown VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

if(APPLE)
    set(SLOWDOWN_FORMATS VST3 AU Standalone)
else()
    set(SLOWDOWN_FORMATS VST3 Standalone)
endif()

if(DEFINED ENV{CI})
    set(SLOWDOWN_COPY_PLUGIN FALSE)
else()
    set(SLOWDOWN_COPY_PLUGIN TRUE)
endif()

juce_add_plugin(Slowdown
    COMPANY_NAME "Slowdown Audio"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    PLUGIN_MANUFACTURER_CODE Slwd
    PLUGIN_CODE Slw1
    FORMATS ${SLOWDOWN_FORMATS}
    PRODUCT_NAME "Slowdown"
    BUNDLE_ID "com.slowdownaudio.slowdown"
    COPY_PLUGIN_AFTER_BUILD ${SLOWDOWN_COPY_PLUGIN})

target_sources(Slowdown PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Slowdown PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Slowdown
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
