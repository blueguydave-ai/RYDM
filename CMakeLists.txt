cmake_minimum_required(VERSION 3.21)
project(RYDM VERSION 0.1.0)

if(NOT DEFINED IPLUG2_DIR)
  set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/iPlug2" CACHE PATH "Path to iPlug2")
endif()

if(NOT EXISTS "${IPLUG2_DIR}/iPlug2.cmake")
  message(FATAL_ERROR "iPlug2 not found at ${IPLUG2_DIR}")
endif()

include("${IPLUG2_DIR}/iPlug2.cmake")
find_package(iPlug2 REQUIRED)

iplug_add_plugin(RYDM
  SOURCES
    RYDM.cpp
    RYDM.h
    config.h
    resources/resource.h
  FORMATS VST3
  UI IGRAPHICS
)

set_target_properties(RYDM-vst3 PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out"
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out"
)
