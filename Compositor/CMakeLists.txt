cmake_minimum_required(VERSION 3.22)
project(Compositor VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Compositor
    COMPANY_NAME "Compositor"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    PLUGIN_MANUFACTURER_CODE Cmps
    PLUGIN_CODE Cmp1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Compositor"
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Compositor PRIVATE
    Source/Theory.cpp
    Source/Harmonizer.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Compositor PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

if(MSVC)
    target_compile_options(Compositor PRIVATE /utf-8)
endif()

target_link_libraries(Compositor
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags)
