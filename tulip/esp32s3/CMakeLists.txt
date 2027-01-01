# Native Modula TULIP4_R11 firmware build.

cmake_minimum_required(VERSION 3.12)

option(MODULA_NATIVE "Build the native TULIP4_R11 firmware" ON)

if(NOT MODULA_NATIVE)
    message(FATAL_ERROR "Legacy Tulip builds are retired. Use the native build directory and see docs/LEGACY_TULIP_BUILD_MANIFEST.md for historical builds.")
endif()

# Set the board if it's not already set.
if(NOT MICROPY_BOARD)
    set(MICROPY_BOARD TULIP4_R11)
endif()
if(NOT MICROPY_BOARD STREQUAL "TULIP4_R11")
    message(FATAL_ERROR "The native build supports TULIP4_R11 only")
endif()

# Set the board directory and check that it exists.
if(NOT MICROPY_BOARD_DIR)
    set(MICROPY_BOARD_DIR ${CMAKE_CURRENT_LIST_DIR}/boards/${MICROPY_BOARD})
endif()
if(NOT EXISTS ${MICROPY_BOARD_DIR}/mpconfigboard.cmake)
    message(FATAL_ERROR "Invalid MICROPY_BOARD specified: ${MICROPY_BOARD}")
endif()

# Define the output sdkconfig so it goes in the build directory.
set(SDKCONFIG ${CMAKE_BINARY_DIR}/sdkconfig)

# Include board config; this is expected to set (among other options):
# - SDKCONFIG_DEFAULTS
# - IDF_TARGET
include(${MICROPY_BOARD_DIR}/mpconfigboard.cmake)
list(APPEND SDKCONFIG_DEFAULTS boards/TULIP4_R11/sdkconfig.native)
if(MODULA_PLAYABLE)
    list(APPEND SDKCONFIG_DEFAULTS boards/TULIP4_R11/sdkconfig.playable)
endif()

if(MODULA_MAINTENANCE)
    if(NOT MODULA_PLAYABLE STREQUAL "WRITES")
        message(FATAL_ERROR "Maintenance is limited to R11 Writes")
    endif()
    list(APPEND SDKCONFIG_DEFAULTS boards/TULIP4_R11/sdkconfig.maintenance)
endif()

# Concatenate all sdkconfig files into a combined one for the IDF to use.
file(WRITE ${CMAKE_BINARY_DIR}/sdkconfig.combined.in "")
foreach(SDKCONFIG_DEFAULT ${SDKCONFIG_DEFAULTS})
    file(READ ${SDKCONFIG_DEFAULT} CONTENTS)
    file(APPEND ${CMAKE_BINARY_DIR}/sdkconfig.combined.in "${CONTENTS}")
endforeach()
configure_file(${CMAKE_BINARY_DIR}/sdkconfig.combined.in ${CMAKE_BINARY_DIR}/sdkconfig.combined COPYONLY)
set(SDKCONFIG_DEFAULTS ${CMAKE_BINARY_DIR}/sdkconfig.combined)

# Include main IDF cmake file.
include(${CMAKE_CURRENT_LIST_DIR}/idf_i2s_backport.cmake)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(modula)
idf_component_get_property(IDF_I2S_SELECTED esp_driver_i2s COMPONENT_DIR)
if(NOT IDF_I2S_SELECTED STREQUAL IDF_I2S_OVERRIDE)
    message(FATAL_ERROR "Expected the verified build-local I2S component")
endif()
idf_build_set_property(COMPILE_OPTIONS "-fdiagnostics-color=always" APPEND)
if(MODULA_NATIVE_QUALIFICATION)
    include(${CMAKE_CURRENT_LIST_DIR}/native_qualification.cmake)
endif()
