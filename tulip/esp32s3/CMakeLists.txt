# ESP32 firmware build. The native R11 profile bypasses all VM generation.

cmake_minimum_required(VERSION 3.12)

option(MODULA_NATIVE "Build the native TULIP4_R11 firmware" OFF)

if(NOT MODULA_NATIVE)
execute_process(COMMAND bash -c "../shared/grab_submodules.sh"
                    WORKING_DIRECTORY ".."
                    OUTPUT_VARIABLE GIT_SUBMOD_RESULT)

# We have to do some nasty stuff to get the LVGL MP submodule compiled
# We generate a lvgl.pp.c file, which is just the compiler preprocessor running in this env
execute_process(COMMAND bash -c "xtensa-esp32s3-elf-gcc -E -DLVGL_PREPROCESS -I ../../../lv_binding_micropython_tulip/pycparser/utils/fake_libc_include -I../../../lv_binding_micropython_tulip -I. -I../../../lv_binding_micropython_tulip/lvgl/src ../../../lv_binding_micropython_tulip/lvgl/lvgl.h > ../build/lvgl.pp.c"
                    WORKING_DIRECTORY "."
                )

# Then we run a python script which generates a MP module for LVGL based on the source files (and your conf and stuff)
# This gets compiled into Tulip 
execute_process(COMMAND bash -c "python3 ../../../lv_binding_micropython_tulip/gen/gen_mpy.py -M lvgl -MP lv -MD ../build/lv_mpy.json -E ../build/lvgl.pp.c ../../../lv_binding_micropython_tulip/lvgl/lvgl.h > ../build/lv_mpy.c"
                    WORKING_DIRECTORY "."
                )

# We also have to copy over mpconfigport.h
execute_process(COMMAND bash -c "cp ../mpconfigport.h ../../../micropython/ports/esp32/mpconfigport.h" WORKING_DIRECTORY ".")
endif()

# Turn this on for debugging submodules
#file(WRITE "submod" "${GIT_SUBMOD_RESULT}")


# Set the board if it's not already set.
if(NOT MICROPY_BOARD)
    set(MICROPY_BOARD TULIP4_R11)
endif()
if(MODULA_NATIVE AND NOT MICROPY_BOARD STREQUAL "TULIP4_R11")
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

# Save the manifest file set from the cmake command line.
if(NOT MODULA_NATIVE)
    set(MICROPY_USER_FROZEN_MANIFEST ${MICROPY_FROZEN_MANIFEST})
endif()

# Include board config; this is expected to set (among other options):
# - SDKCONFIG_DEFAULTS
# - IDF_TARGET
include(${MICROPY_BOARD_DIR}/mpconfigboard.cmake)
if(MODULA_NATIVE)
    list(APPEND SDKCONFIG_DEFAULTS boards/TULIP4_R11/sdkconfig.native)
endif()

# Set the frozen manifest file. Note if MICROPY_FROZEN_MANIFEST is set from the cmake
# command line, then it will override the default and any manifest set by the board.
if (NOT MODULA_NATIVE AND MICROPY_USER_FROZEN_MANIFEST)
    set(MICROPY_FROZEN_MANIFEST ${MICROPY_USER_FROZEN_MANIFEST})
elseif (NOT MODULA_NATIVE AND NOT MICROPY_FROZEN_MANIFEST)
    set(MICROPY_FROZEN_MANIFEST ${CMAKE_CURRENT_LIST_DIR}/boards/manifest.py)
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

# Set the location of the main component for the project (one per target).
#set(EXTRA_COMPONENT_DIRS main components)

# Export the profile to IDF's early component-requirements expansion as well.
idf_build_set_property(MODULA_NATIVE "${MODULA_NATIVE}")
if(MODULA_NATIVE)
    # Keep the existing IDF component selection and Kconfig (including ULP
    # memory reservation). The native main component has its own source set.
    project(modula)
else()
    project(micropython)
endif()
idf_component_get_property(IDF_I2S_SELECTED esp_driver_i2s COMPONENT_DIR)
if(NOT IDF_I2S_SELECTED STREQUAL IDF_I2S_OVERRIDE)
    message(FATAL_ERROR "Expected the verified build-local I2S component")
endif()
idf_build_set_property(COMPILE_OPTIONS "-fdiagnostics-color=always" APPEND)
if(MODULA_NATIVE AND MODULA_NATIVE_QUALIFICATION)
    include(${CMAKE_CURRENT_LIST_DIR}/native_qualification.cmake)
endif()
