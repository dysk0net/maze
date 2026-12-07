cmake_minimum_required(VERSION 3.22)
project(maze VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if (MSVC)
  # static CRT: the VST3 has no runtime dependencies on a fresh Windows box
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(MAZE_BUILD_PLUGIN "Build the VST3 plugin (needs JUCE)" ON)
option(MAZE_BUILD_TESTS  "Build the engine unit tests"        ON)
set(MAZE_JUCE_DIR "" CACHE PATH "Use a local JUCE checkout instead of downloading one")

# ---- DSP engine: plain C++17, no JUCE ---------------------------------------
add_library(maze_engine STATIC src/dsp/MazeEngine.cpp)
target_include_directories(maze_engine PUBLIC src/dsp)
if (NOT MSVC)
  target_compile_options(maze_engine PRIVATE -O2 -Wall -Wextra)
endif()

if (MAZE_BUILD_TESTS)
  enable_testing()
  add_executable(engine_test tests/engine_test.cpp)
  target_link_libraries(engine_test PRIVATE maze_engine)
  add_test(NAME engine_test COMMAND engine_test)
endif()

# ---- plugin ---------------------------------------------------------------------
if (MAZE_BUILD_PLUGIN)
  if (MAZE_JUCE_DIR)
    add_subdirectory(${MAZE_JUCE_DIR} juce EXCLUDE_FROM_ALL)
  else()
    include(FetchContent)
    FetchContent_Declare(JUCE
      GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
      GIT_TAG 8.0.9
      GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
  endif()

  juce_add_plugin(maze
    COMPANY_NAME "dyskonnekt"
    COMPANY_COPYRIGHT "dyskonnekt"
    PLUGIN_MANUFACTURER_CODE Dysk
    PLUGIN_CODE Mze1
    FORMATS VST3
    PRODUCT_NAME "maze"
    VST3_CATEGORIES Instrument Synth
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

  target_sources(maze PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp)
  target_include_directories(maze PRIVATE src)

  target_compile_definitions(maze PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

  target_link_libraries(maze
    PRIVATE
      maze_engine
      juce::juce_audio_processors
      juce::juce_gui_basics
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags)
endif()
