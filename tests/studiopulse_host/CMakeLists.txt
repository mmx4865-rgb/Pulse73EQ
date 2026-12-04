cmake_minimum_required(VERSION 3.22)
project(sp_harness CXX)
set(CMAKE_CXX_STANDARD 17)
set(SDK "" CACHE PATH "VST3 SDK root (base, pluginterfaces, public.sdk) at the commits StudioPulse pins")
set(HOST "" CACHE PATH "StudioPulse plugins/obs-vst3 folder (obs-studio fork, branch vox-31.1.2)")
if(NOT SDK OR NOT HOST)
  message(FATAL_ERROR "set -DSDK=... and -DHOST=...")
endif()
add_library(vst3sdk STATIC
  ${SDK}/base/source/baseiids.cpp ${SDK}/base/source/fbuffer.cpp ${SDK}/base/source/fdebug.cpp
  ${SDK}/base/source/fdynlib.cpp ${SDK}/base/source/fobject.cpp ${SDK}/base/source/fstreamer.cpp
  ${SDK}/base/source/fstring.cpp ${SDK}/base/source/timer.cpp ${SDK}/base/source/updatehandler.cpp
  ${SDK}/base/thread/source/fcondition.cpp ${SDK}/base/thread/source/flock.cpp
  ${SDK}/pluginterfaces/base/conststringtable.cpp ${SDK}/pluginterfaces/base/coreiids.cpp
  ${SDK}/pluginterfaces/base/funknown.cpp ${SDK}/pluginterfaces/base/ustring.cpp
  ${SDK}/public.sdk/source/common/commoniids.cpp ${SDK}/public.sdk/source/common/commonstringconvert.cpp
  ${SDK}/public.sdk/source/common/memorystream.cpp ${SDK}/public.sdk/source/common/threadchecker_linux.cpp
  ${SDK}/public.sdk/source/vst/hosting/connectionproxy.cpp ${SDK}/public.sdk/source/vst/hosting/eventlist.cpp
  ${SDK}/public.sdk/source/vst/hosting/hostclasses.cpp ${SDK}/public.sdk/source/vst/hosting/module.cpp
  ${SDK}/public.sdk/source/vst/hosting/module_linux.cpp ${SDK}/public.sdk/source/vst/hosting/parameterchanges.cpp
  ${SDK}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp ${SDK}/public.sdk/source/vst/hosting/plugprovider.cpp
  ${SDK}/public.sdk/source/vst/hosting/processdata.cpp ${SDK}/public.sdk/source/vst/utility/stringconvert.cpp
  ${SDK}/public.sdk/source/vst/vstinitiids.cpp)
target_include_directories(vst3sdk PUBLIC ${SDK})
target_compile_definitions(vst3sdk PUBLIC RELEASE=1)
target_compile_options(vst3sdk PRIVATE -w)
target_link_libraries(vst3sdk PUBLIC ${CMAKE_DL_LIBS})
# StudioPulse host source, compiled unmodified
add_executable(sp_test harness.cpp ${HOST}/vst3-host.cpp)
target_include_directories(sp_test PRIVATE ${HOST} ${CMAKE_SOURCE_DIR}/stub ${CMAKE_SOURCE_DIR}/../../Source)
target_link_libraries(sp_test PRIVATE vst3sdk pthread)
