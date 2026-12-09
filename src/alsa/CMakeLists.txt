# This file is part of the alsa-rme-adi2-volume-control project

cmake_minimum_required(VERSION 3.24)
project(alsa-rme-adi2-volume-control C)
include(GNUInstallDirs)

# Configure CMake properties
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY bin)

# Never let make run CMake again by itself
# (e.g., from "make status" after "make clean-cache"):
# CMake must be run explicitly, also after modifying this file
set(CMAKE_SUPPRESS_REGENERATION ON)

# Configure custom properties
set(DBG_SANITIZED_BUILD_TYPES dbg_asan dbg_tsan dbg_ubsan)
set(DBG_BUILD_TYPES dbg ${DBG_SANITIZED_BUILD_TYPES})
set(ALL_BUILD_TYPES ${DBG_BUILD_TYPES} rls)
list(JOIN ALL_BUILD_TYPES ", " ALL_BUILD_TYPES_STR)
if(DEFINED CACHE{CMAKE_BUILD_TYPE})
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS ${ALL_BUILD_TYPES})
endif()

# Validate the build type, defaulting to rls
if(NOT (CMAKE_BUILD_TYPE IN_LIST ALL_BUILD_TYPES))
    if(NOT (CMAKE_BUILD_TYPE STREQUAL ""))
        message(WARNING "Build type '${CMAKE_BUILD_TYPE}' is not among the supported build types: ${ALL_BUILD_TYPES_STR}")
    endif()
    set(CMAKE_BUILD_TYPE "rls")
    if(DEFINED CACHE{CMAKE_BUILD_TYPE})
        set(CMAKE_BUILD_TYPE "rls" CACHE STRING "Supported build types: ${ALL_BUILD_TYPES_STR}" FORCE)
    endif()
endif()
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")

# Treat warnings as errors only in debug (development) builds,
# so that a newer compiler emitting a new warning
# does not break the release build for end users.
# It can be overridden either way with:
#   -DCMAKE_COMPILE_WARNING_AS_ERROR=ON|OFF
if(NOT DEFINED CMAKE_COMPILE_WARNING_AS_ERROR)
    if(CMAKE_BUILD_TYPE IN_LIST DBG_BUILD_TYPES)
        set(CMAKE_COMPILE_WARNING_AS_ERROR ON)
    else()
        set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
    endif()
endif()
message(STATUS "Warnings as errors: ${CMAKE_COMPILE_WARNING_AS_ERROR}")

# Find ALSA and cJSON
find_package(PkgConfig REQUIRED)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
pkg_check_modules(CJSON REQUIRED IMPORTED_TARGET libcjson)

# Main executable
add_executable(
    alsa-rme-adi2-volume-control
    src/alsa-rme-adi2-volume-control.c
    src/alsa-helpers.c
    src/configuration-file.c
    src/device-state.c
    src/log-helpers.c
    src/midi-helpers.c
    src/monitor-loop.c
    src/output-control.c
    src/rme-devices.c
    src/signal-helpers.c
    src/string-helpers.c
)
target_include_directories(alsa-rme-adi2-volume-control PRIVATE inc)
target_compile_options(alsa-rme-adi2-volume-control PRIVATE -Wall -Wextra)

# Build type specific flags
if(CMAKE_BUILD_TYPE IN_LIST DBG_BUILD_TYPES)
    target_compile_options(
        alsa-rme-adi2-volume-control
        PRIVATE -g -Wpedantic -Wmissing-format-attribute
    )
else()
    target_compile_options(alsa-rme-adi2-volume-control PRIVATE -O2)
endif()

# Sanitizer flags, needed both when compiling and when linking,
# and libraries needed by the sanitizer runtime libraries
set(SANITIZER_FLAGS "")
set(SANITIZER_LIBRARIES "")
if(CMAKE_BUILD_TYPE IN_LIST DBG_SANITIZED_BUILD_TYPES)
    # atomic is needed on armhf
    set(SANITIZER_LIBRARIES atomic)
endif()
if(CMAKE_BUILD_TYPE STREQUAL "dbg_asan")
    set(SANITIZER_FLAGS -fno-omit-frame-pointer -fsanitize=address)
elseif(CMAKE_BUILD_TYPE STREQUAL "dbg_tsan")
    set(SANITIZER_FLAGS -fsanitize=thread)
elseif(CMAKE_BUILD_TYPE STREQUAL "dbg_ubsan")
    set(SANITIZER_FLAGS -fsanitize=undefined)
endif()
if(SANITIZER_FLAGS)
    # Not all sanitizers are available on all platforms
    # (e.g., there is no thread sanitizer on 32-bit ARM):
    # fail at configure time with a clear message,
    # instead of failing later with an obscure linker error
    include(CheckCSourceCompiles)
    list(JOIN SANITIZER_FLAGS " " SANITIZER_FLAGS_STR)
    set(SANITIZER_CHECK "SANITIZER_IS_AVAILABLE_${CMAKE_BUILD_TYPE}")
    set(CMAKE_REQUIRED_FLAGS "${SANITIZER_FLAGS_STR}")
    set(CMAKE_REQUIRED_LINK_OPTIONS ${SANITIZER_FLAGS})
    set(CMAKE_REQUIRED_LIBRARIES ${SANITIZER_LIBRARIES})
    check_c_source_compiles("int main(void) { return 0; }" ${SANITIZER_CHECK})
    unset(CMAKE_REQUIRED_FLAGS)
    unset(CMAKE_REQUIRED_LINK_OPTIONS)
    unset(CMAKE_REQUIRED_LIBRARIES)
    if(NOT ${SANITIZER_CHECK})
        # do not cache the failure, so that the check is run again
        # after e.g. installing the missing sanitizer runtime library
        unset(${SANITIZER_CHECK} CACHE)
        message(FATAL_ERROR "Build type '${CMAKE_BUILD_TYPE}' is not available on this platform: the compiler cannot link a program with '${SANITIZER_FLAGS_STR}'. The sanitizer runtime library might be missing or not supported on this architecture. See CMakeFiles/CMakeConfigureLog.yaml in the build directory for the actual error.")
    endif()
endif()
target_compile_options(alsa-rme-adi2-volume-control PRIVATE ${SANITIZER_FLAGS})
target_link_options(alsa-rme-adi2-volume-control PRIVATE ${SANITIZER_FLAGS})

# m (math), ALSA, and cJSON are needed on all platforms
target_link_libraries(
    alsa-rme-adi2-volume-control
    PRIVATE ${SANITIZER_LIBRARIES} m PkgConfig::ALSA PkgConfig::CJSON
)

# Install
install(
    TARGETS alsa-rme-adi2-volume-control
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# Clean all: remove the compiled executable
# and the files generated by CMake in the build directory.
# (The executable is removed directly, instead of running
# the clean target through CMake, which would need the CMake cache,
# possibly already removed by the clean-cache target.)
# The Makefile is removed too, since without the other files
# it is broken (e.g., its clean target fails):
# CMake must be run again before building.
add_custom_target(
    clean-all
    COMMAND ${CMAKE_COMMAND} -E rm -rf
        $<TARGET_FILE:alsa-rme-adi2-volume-control>
        ${CMAKE_BINARY_DIR}/CMakeCache.txt
        ${CMAKE_BINARY_DIR}/CMakeFiles
        ${CMAKE_BINARY_DIR}/Makefile
        ${CMAKE_BINARY_DIR}/cmake_install.cmake
        ${CMAKE_BINARY_DIR}/install_manifest.txt
    COMMENT "Removing built files and files generated by CMake"
    VERBATIM
)

# Clean cache: remove only the CMake cache, keeping the Makefile
# and the other files generated by CMake, so that all the make targets
# keep working, still with the configuration they were generated with.
# The next explicit run of CMake starts from scratch,
# with the default values (e.g., build type rls),
# since those previously specified with -D... are forgotten.
add_custom_target(
    clean-cache
    COMMAND ${CMAKE_COMMAND} -E rm -f ${CMAKE_BINARY_DIR}/CMakeCache.txt
    COMMENT "Removing the CMake cache"
    VERBATIM
)

# Status: show the git status of the source directory,
# including the ignored files (e.g., those generated by the build)
find_package(Git QUIET)
if(Git_FOUND)
    add_custom_target(
        status
        COMMAND ${GIT_EXECUTABLE} status --ignored .
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        USES_TERMINAL
        VERBATIM
    )
endif()
