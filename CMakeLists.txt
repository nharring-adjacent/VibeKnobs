# Mandatory line, sets the minimum version of CMake that should be used with this repository.
cmake_minimum_required(VERSION 3.25 FATAL_ERROR)

# Enable setting CMAKE_MSVC_DEBUG_INFORMATION_FORMAT
set(CMAKE_POLICY_DEFAULT_CMP0141
    NEW
    CACHE STRING "" FORCE
)

# Sets the minimum deployment target
set(CMAKE_OSX_DEPLOYMENT_TARGET
    "10.11"
    CACHE STRING "" FORCE
)
# Builds a binary that works on Apple Silicon (arm64) and Intel-based Macs
set(CMAKE_OSX_ARCHITECTURES
    "x86_64;arm64"
    CACHE STRING "" FORCE
)

project(VibeKnobs)

if(PROJECT_IS_TOP_LEVEL)
  if(NOT CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 23)
  endif()

  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT
      "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>"
      CACHE STRING "" FORCE
  )
endif()

set(LIB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/dependencies)
include(cmake/cpm.cmake)

CPMAddPackage(
  NAME
  JUCE
  GIT_TAG
  8.0.12
  GITHUB_REPOSITORY
  juce-framework/JUCE
  SOURCE_DIR
  ${LIB_DIR}/juce
)

CPMAddPackage(
  NAME
  GOOGLETEST
  GITHUB_REPOSITORY
  google/googletest
  VERSION
  1.17.0
  SOURCE_DIR
  ${LIB_DIR}/googletest
  OPTIONS
  "INSTALL_GTEST OFF"
  "gtest_force_shared_crt ON"
)

include(cmake/CompilerWarnings.cmake)

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
  set_directory_properties(PROPERTIES JUCE_VST3_COPY_DIR "$ENV{LOCALAPPDATA}/Programs/Common/VST3")
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/VibeResources.cmake)

# Shared module that all plugins will depend on
add_subdirectory(shared/vibe_core)

# All the individual 1-knob plugins
add_subdirectory(plugins/Glow)
add_subdirectory(plugins/VHSDrift)
add_subdirectory(plugins/Crush)
add_subdirectory(plugins/SubPump)
add_subdirectory(plugins/Widen)
add_subdirectory(plugins/Space)
add_subdirectory(plugins/Vintage)
add_subdirectory(plugins/Smear)
add_subdirectory(plugins/Throb)
add_subdirectory(plugins/Pluck)
add_subdirectory(plugins/Bite)

enable_testing()
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/VibeResources.cmake)
