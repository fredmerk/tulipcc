# Build-local override of the existing ESP-IDF component.
set(IDF_I2S_OVERRIDE "${CMAKE_BINARY_DIR}/idf_backports/esp_driver_i2s")
set(IDF_I2S_PREPARE "${CMAKE_CURRENT_LIST_DIR}/../../tools/prepare_idf_i2s.py")
set(IDF_I2S_PATCH "${CMAKE_CURRENT_LIST_DIR}/../../tools/esp_idf_i2s_v5.4.1.patch")
file(GLOB_RECURSE IDF_I2S_ORIGINALS CONFIGURE_DEPENDS
    "$ENV{IDF_PATH}/components/esp_driver_i2s/*")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${IDF_I2S_PREPARE} ${IDF_I2S_PATCH} ${IDF_I2S_ORIGINALS})
if(NOT PYTHON)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(PYTHON "${Python3_EXECUTABLE}")
endif()
execute_process(
    COMMAND "${PYTHON}" "${IDF_I2S_PREPARE}" "$ENV{IDF_PATH}" "${IDF_I2S_OVERRIDE}"
    RESULT_VARIABLE IDF_I2S_RESULT)
if(NOT IDF_I2S_RESULT STREQUAL "0")
    message(FATAL_ERROR "Pinned ESP-IDF I2S preparation failed")
endif()
list(APPEND EXTRA_COMPONENT_DIRS "${IDF_I2S_OVERRIDE}")
