get_filename_component(ROOT_DIR ${CMAKE_CURRENT_LIST_DIR}/../../.. ABSOLUTE)
set(PORT_DIR ${ROOT_DIR}/tulip/esp32s3)
set(TULIP_SHARED_DIR ${ROOT_DIR}/tulip/shared)
set(AMY_DIR ${ROOT_DIR}/amy)
include(${PORT_DIR}/amy_sources.cmake)

idf_component_register(SRCS test_audio.c ${AMY_SOURCES}
    ${PORT_DIR}/native_audio.c
    ${TULIP_SHARED_DIR}/amy_connector.c
    ${TULIP_SHARED_DIR}/modula/preset.c
    ${TULIP_SHARED_DIR}/modula/module.c
    ${TULIP_SHARED_DIR}/modula/module_registry.c
    ${TULIP_SHARED_DIR}/amy_voice_control.c
    ${TULIP_SHARED_DIR}/modula/noju_module.c
    INCLUDE_DIRS ${PORT_DIR} ${TULIP_SHARED_DIR} ${AMY_SOURCE_DIR}
    PRIV_REQUIRES driver esp_driver_i2s esp_driver_gpio esp_driver_uart esp_pm esp_mm
        esp_psram esp_timer esp_partition)
target_include_directories(${COMPONENT_LIB} PRIVATE "${IDF_I2S_OVERRIDE}")

# Same real engine sources and Tulip allocation/placement profile as native.cmake.
target_compile_definitions(${COMPONENT_LIB} PRIVATE MODULA_NATIVE_LVGL TULIP4_R11 MAKERFABS
    GAMMA9001 STATIC=static)
target_compile_options(${COMPONENT_LIB} PRIVATE -fsingle-precision-constant
    -Wno-clobbered -Wno-uninitialized -Wno-dangling-pointer -Wno-deprecated-declarations
    -Wno-missing-field-initializers -Wno-unused-const-variable -Wno-strict-aliasing)
set(AMY_R11_SOURCES ${AMY_SOURCES})
list(REMOVE_ITEM AMY_R11_SOURCES ${AMY_SOURCE_DIR}/amy_midi.c ${AMY_SOURCE_DIR}/parse.c)
set_source_files_properties(${AMY_R11_SOURCES} test_audio.c
    ${PORT_DIR}/native_audio.c ${TULIP_SHARED_DIR}/amy_connector.c
    ${TULIP_SHARED_DIR}/amy_voice_control.c
    ${TULIP_SHARED_DIR}/modula/noju_module.c PROPERTIES COMPILE_DEFINITIONS TULIP)
set_property(SOURCE ${AMY_SOURCE_DIR}/i2s.c APPEND PROPERTY COMPILE_DEFINITIONS MODULA_NATIVE_I2S_AUTO_CLEAR)

# Fault instrumentation is linked only into this executable.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=heap_caps_malloc" "-Wl,--wrap=heap_caps_calloc"
    "-Wl,--wrap=esp_pm_lock_create" "-Wl,--wrap=i2s_new_channel"
    "-Wl,--wrap=i2s_channel_enable" "-Wl,--wrap=xTaskCreatePinnedToCore"
    "-Wl,--wrap=i2s_channel_write" "-Wl,--wrap=amy_render"
    "-Wl,--wrap=vTaskDelete")
