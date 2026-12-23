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

# Sombras y brillos de la interfaz (MIT). Fijado a un commit para que la compilación sea repetible.
# Su modo Direct2D necesita una versión de JUCE posterior a la 8.0.4: se usa el de CPU.
set(MELATONIN_BLUR_USE_DIRECT2D OFF CACHE BOOL "" FORCE)
FetchContent_Declare(melatonin_blur
    GIT_REPOSITORY https://github.com/sudara/melatonin_blur.git
    GIT_TAG 4147dbac5a2d623f611f90eb44956f6e51d4c995
    SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/melatonin_blur)
FetchContent_MakeAvailable(melatonin_blur)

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

# Tipografía Inter (OFL) e iconos Lucide (ISC)
file(GLOB COMPOSITOR_ASSETS CONFIGURE_DEPENDS Assets/fonts/*.ttf Assets/icons/*.svg)
juce_add_binary_data(CompositorAssets SOURCES ${COMPOSITOR_ASSETS})
file(COPY Assets/licenses DESTINATION ${CMAKE_BINARY_DIR}/Compositor_artefacts/Release)

target_sources(Compositor PRIVATE
    Source/Theory.cpp
    Source/Harmonizer.cpp
    Source/PluginProcessor.cpp
    Source/UiStyle.cpp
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
        melatonin_blur
        CompositorAssets
    PUBLIC
        juce::juce_recommended_config_flags)
