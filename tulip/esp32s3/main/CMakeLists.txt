# Set location of base MicroPython directory.
# Set location of base MicroPython directory.


idf_build_get_property(native_profile MODULA_NATIVE)
if(native_profile)
    include(${CMAKE_CURRENT_LIST_DIR}/../native.cmake)
else()
    include(${CMAKE_CURRENT_LIST_DIR}/../esp32_common.cmake)
endif()
