cmake_minimum_required(VERSION 3.22)
project(maze VERSION 0.1.0)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt)
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(maze
    COMPANY_NAME "dysk0net"
    BUNDLE_ID "com.dysk0net.maze"
    PLUGIN_MANUFACTURER_CODE Dsk0
    PLUGIN_CODE Maze
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "maze"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Synth)

juce_generate_juce_header(maze)
target_include_directories(maze PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source)

target_sources(maze PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/DSP/SynthEngine.cpp)

target_compile_definitions(maze PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0)

target_link_libraries(maze PRIVATE
    juce::juce_audio_utils juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
