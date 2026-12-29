cmake_minimum_required(VERSION 3.22)

# Universal binary by default on macOS. Must be set before project().
if(NOT DEFINED CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest supported macOS")

project(MoogModular VERSION 1.0.0 LANGUAGES C CXX)

# ---- Product identity. Rename the instrument here and nowhere else. ----
# Once released, never change the two codes: hosts identify the plugin by them.
set(MM_PRODUCT_NAME      "Moog Modular"           CACHE STRING "Name shown to users and hosts")
set(MM_COMPANY_NAME      "Independent"            CACHE STRING "Manufacturer shown by hosts")
set(MM_BUNDLE_ID         "com.independent.moogmodular" CACHE STRING "macOS bundle identifier")
set(MM_MANUFACTURER_CODE "Indp"                   CACHE STRING "Four characters, at least one upper case")
set(MM_PLUGIN_CODE       "Mmdl"                   CACHE STRING "Four characters, at least one upper case")

option(MM_BUILD_PLUGIN "Build the JUCE plugin and standalone application" ON)
option(MM_BUILD_TESTS  "Build the automated tests" ON)
option(MM_BUILD_TOOLS  "Build the offline renderer" ON)
option(MM_WARNINGS_AS_ERRORS "Treat warnings in our own code as errors" OFF)
option(MM_LINUX_MINIMAL_DEPS "Linux only, CI/headless: no ALSA, JACK, Xrandr, Xinerama, Xcursor or XInput. The standalone app gets no audio device." OFF)
set(MM_SANITIZE "" CACHE STRING "Sanitizers for core and tests, e.g. address,undefined or thread")
set(MM_JUCE_PATH "" CACHE PATH "Existing JUCE checkout to use instead of downloading the pinned one")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

get_property(MM_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT MM_MULTI_CONFIG AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(cmake/Warnings.cmake)

add_subdirectory(source/core)

if(MM_BUILD_PLUGIN)
    include(cmake/Juce.cmake)
    add_subdirectory(source/plugin)
    include(cmake/Packaging.cmake)
endif()

if(MM_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if(MM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
