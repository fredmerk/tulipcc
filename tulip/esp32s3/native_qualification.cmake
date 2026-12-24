# SPDX-License-Identifier: MIT
# Replace only the instrumented translation units in the lab build. The
# checked-out SDK and existing build-local I2S backport remain untouched.
set(qualification_tool "${CMAKE_CURRENT_LIST_DIR}/../../tools/prepare_b3c_trace.py")
set(qualification_sources "${CMAKE_BINARY_DIR}/qualification_trace")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${qualification_tool}")
execute_process(COMMAND "${PYTHON}" "${qualification_tool}" "$ENV{IDF_PATH}"
    "${IDF_I2S_OVERRIDE}" "${qualification_sources}" RESULT_VARIABLE qualification_result)
if(NOT qualification_result STREQUAL "0")
    message(FATAL_ERROR "B3C qualification trace preparation failed")
endif()

function(use_qualification_trace component filename)
    idf_component_get_property(component_lib ${component} COMPONENT_LIB)
    idf_component_get_property(component_dir ${component} COMPONENT_DIR)
    get_target_property(sources ${component_lib} SOURCES)
    set(original ${sources})
    list(FILTER original INCLUDE REGEX "(^|/)${filename}$")
    list(LENGTH original original_count)
    if(NOT original_count EQUAL 1)
        message(FATAL_ERROR "Expected one ${filename} in ${component}")
    endif()
    list(REMOVE_ITEM sources ${original})
    list(APPEND sources "${qualification_sources}/${filename}")
    set_property(TARGET ${component_lib} PROPERTY SOURCES "${sources}")
    target_include_directories(${component_lib} PRIVATE "${component_dir}" "${CMAKE_CURRENT_LIST_DIR}")
endfunction()

use_qualification_trace(esp_mm esp_cache.c)
use_qualification_trace(freertos port.c)
use_qualification_trace(esp_driver_i2s i2s_common.c)
