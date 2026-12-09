cmake_minimum_required(VERSION 3.22)
project(MeloPlugin VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

option(MELO_BUILD_PLUGIN "Build the JUCE plugin (VST3 / AU / Standalone)" ON)
option(MELO_BUILD_TESTS  "Build the engine unit tests" ON)

# ---- engine (header only, no JUCE) ------------------------------------------------
add_library(melo_engine INTERFACE)
target_include_directories(melo_engine INTERFACE Source/Engine)

if(MELO_BUILD_TESTS)
  enable_testing()
  add_executable(melo_tests Tests/EngineTests.cpp)
  target_link_libraries(melo_tests PRIVATE melo_engine)
  add_test(NAME engine COMMAND melo_tests)
endif()

# ---- plugin ------------------------------------------------------------------------
if(MELO_BUILD_PLUGIN)
  include(FetchContent)
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.9
    GIT_SHALLOW ON)
  FetchContent_MakeAvailable(JUCE)

  set(MELO_FORMATS VST3 Standalone)
  if(APPLE)
    list(APPEND MELO_FORMATS AU)
  endif()

  juce_add_plugin(Melo
    COMPANY_NAME "Melo"
    PLUGIN_MANUFACTURER_CODE Melo
    PLUGIN_CODE Mel1
    FORMATS ${MELO_FORMATS}
    PRODUCT_NAME "Melo"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Tools
    COPY_PLUGIN_AFTER_BUILD FALSE)

  target_sources(Melo PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PianoRollEditor.cpp)

  target_include_directories(Melo PRIVATE Source)
  target_compile_definitions(Melo PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

  target_link_libraries(Melo
    PRIVATE
      melo_engine
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags)
endif()
