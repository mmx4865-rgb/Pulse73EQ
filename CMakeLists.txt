cmake_minimum_required(VERSION 3.22)
project(SeventyThreeStyle VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
# JUCE: use ./JUCE if present, otherwise fetch it
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt)
  add_subdirectory(JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(SeventyThreeStyle
  COMPANY_NAME "Friends Audio"
  PRODUCT_NAME "73 Style Preamp"
  PLUGIN_MANUFACTURER_CODE Frnd
  PLUGIN_CODE S73p
  FORMATS VST3 AU Standalone
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(SeventyThreeStyle PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(SeventyThreeStyle PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(SeventyThreeStyle PRIVATE
  juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(S73_BUILD_TESTS "Build plugin-level tests" OFF)
if(S73_BUILD_TESTS)
  add_executable(ProcTest tests/proc_test.cpp)
  target_link_libraries(ProcTest PRIVATE SeventyThreeStyle juce::juce_recommended_config_flags)
  target_include_directories(ProcTest PRIVATE $<TARGET_PROPERTY:SeventyThreeStyle,INCLUDE_DIRECTORIES>)
  target_compile_definitions(ProcTest PRIVATE $<TARGET_PROPERTY:SeventyThreeStyle,COMPILE_DEFINITIONS>)
endif()
