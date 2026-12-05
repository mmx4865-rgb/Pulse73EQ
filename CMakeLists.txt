cmake_minimum_required(VERSION 3.22)
project(Pulse73EQ VERSION 0.1.0)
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

juce_add_plugin(Pulse73EQ
  COMPANY_NAME "Pulse"
  PRODUCT_NAME "Pulse73EQ"
  PLUGIN_MANUFACTURER_CODE Puls
  PLUGIN_CODE P73q
  FORMATS VST3 AU Standalone
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Pulse73EQ PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(Pulse73EQ PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(Pulse73EQ PRIVATE
  juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(S73_BUILD_TESTS "Build plugin-level tests" OFF)
if(S73_BUILD_TESTS)
  add_executable(ProcTest tests/proc_test.cpp)
  target_link_libraries(ProcTest PRIVATE Pulse73EQ juce::juce_recommended_config_flags)
  target_include_directories(ProcTest PRIVATE $<TARGET_PROPERTY:Pulse73EQ,INCLUDE_DIRECTORIES>)
  target_compile_definitions(ProcTest PRIVATE $<TARGET_PROPERTY:Pulse73EQ,COMPILE_DEFINITIONS>)
  add_executable(Audit tests/audit.cpp)
  target_link_libraries(Audit PRIVATE Pulse73EQ juce::juce_recommended_config_flags)
  target_include_directories(Audit PRIVATE $<TARGET_PROPERTY:Pulse73EQ,INCLUDE_DIRECTORIES>)
  target_compile_definitions(Audit PRIVATE $<TARGET_PROPERTY:Pulse73EQ,COMPILE_DEFINITIONS>)
endif()
