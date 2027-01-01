cmake_minimum_required(VERSION 3.25)

# Must be set before project() so every target, SDKs included, picks them up.
set(CMAKE_OSX_DEPLOYMENT_TARGET 12.0 CACHE STRING "Minimum macOS version")
if (NOT DEFINED CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build architectures")
endif()

project(kathos VERSION 0.4.0 LANGUAGES C CXX)

# Off, only core with its tests, the pictures and the analyzers' editors are
# built, which are plain C++. They need no SDK but CLAP's headers.
option(KATHOS_BUILD_PLUGINS "Build the plugins, and on macOS the apps" ${APPLE})
if (KATHOS_BUILD_PLUGINS)
    if (APPLE)
        enable_language(OBJC OBJCXX)
    elseif (NOT WIN32)
        message(FATAL_ERROR "The plugins build on macOS and Windows only")
    endif()
endif()

# SDKs and clap-wrapper build as C++17 (the VST3 wrapper does not compile as
# C++20). Our own targets opt into C++20 through kathos_cxx20() instead, which
# does not propagate to the wrapper targets that link them.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# The C++ runtime inside each plugin, so that a PC needs nothing installed.
# clap-wrapper does the same.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# A .pdb beside each one, to read a crash report with. The code stays the same,
# and only the .pdb's name goes into it.
if (MSVC)
    add_compile_options($<$<CONFIG:Release>:/Zi>)
    add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>
                     $<$<CONFIG:Release>:/INCREMENTAL:NO> $<$<CONFIG:Release>:/PDBALTPATH:%_PDB%>)
endif()

option(KATHOS_COPY_AFTER_BUILD "Copy built plugins into ~/Library/Audio/Plug-Ins" ON)
option(KATHOS_BUILD_TESTS "Build unit tests" ON)
option(KATHOS_BUILD_DEV_TOOLS "Build developer tools (dev/)" ON)
set(KATHOS_SANITIZER "" CACHE STRING "Build everything with a sanitizer: thread, address or empty")

if (KATHOS_SANITIZER)
    add_compile_options(-fsanitize=${KATHOS_SANITIZER} -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${KATHOS_SANITIZER})
endif()

# --- SDKs (git submodules in libs/, see scripts/bootstrap.sh) ---
set(CLAP_SDK_ROOT      "${CMAKE_SOURCE_DIR}/libs/clap"         CACHE PATH "")
set(VST3_SDK_ROOT      "${CMAKE_SOURCE_DIR}/libs/vst3sdk"      CACHE PATH "")
set(AUDIOUNIT_SDK_ROOT "${CMAKE_SOURCE_DIR}/libs/AudioUnitSDK" CACHE PATH "")
set(WIL_SDK_ROOT       "${CMAKE_SOURCE_DIR}/libs/wil"          CACHE PATH "")   # the Windows apps'
set(CLAP_WRAPPER_DOWNLOAD_DEPENDENCIES OFF CACHE BOOL "" FORCE)

if (KATHOS_BUILD_PLUGINS)
    add_subdirectory(libs/clap EXCLUDE_FROM_ALL)
    add_subdirectory(libs/clap-wrapper EXCLUDE_FROM_ALL)
endif()
if (KATHOS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(libs/doctest EXCLUDE_FROM_ALL)
endif()

include(cmake/KathosPlugin.cmake)

add_subdirectory(core)
add_subdirectory(render)

add_subdirectory(plugins/common)
if (KATHOS_BUILD_PLUGINS)
    add_subdirectory(plugins/spectrum)
    add_subdirectory(plugins/scope)
    add_subdirectory(plugins/spectrogram)
    add_subdirectory(plugins/meter)
    add_subdirectory(plugins/tuner)
    add_subdirectory(plugins/compass)
    add_subdirectory(plugins/waveform)
    add_subdirectory(plugins/suite)
endif()

if (KATHOS_BUILD_DEV_TOOLS)
    add_subdirectory(dev)
endif()
