cmake_minimum_required(VERSION 3.21)
project(RYDM VERSION 2.1.0)
if(NOT DEFINED IPLUG2_DIR)
  set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/iPlug2" CACHE PATH "Path to iPlug2")
endif()
if(NOT EXISTS "${IPLUG2_DIR}/iPlug2.cmake")
  message(FATAL_ERROR "iPlug2 not found at ${IPLUG2_DIR}")
endif()
include("${IPLUG2_DIR}/iPlug2.cmake")
find_package(iPlug2 REQUIRED)
iplug_add_plugin(${PROJECT_NAME}
  SOURCES
    RYDM.cpp
    RYDMEditor.cpp
    RYDMEditor.h
    RYDM.h
    RYDMDSP.h
    RYDMReactor.cpp
    RYDMReactor.h
    RYDMTheme.h
    RYDMLayout.h
    RYDMControls.h
    RYDMCompositing.h
  RESOURCES
    background.jpg
    ${IPLUG2_DIR}/Examples/IPlugControls/resources/fonts/Roboto-Regular.ttf
  FORMATS VST3
  RC_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${IPLUG2_DIR}/Examples/IPlugControls/resources/fonts
)
