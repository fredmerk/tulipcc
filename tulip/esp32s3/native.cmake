# SPDX-License-Identifier: MIT
# Standalone native R11 component, using the M1-011 compilation profiles.
set(PORT_DIR ${CMAKE_CURRENT_LIST_DIR})
get_filename_component(ROOT_DIR ${PORT_DIR}/../.. ABSOLUTE)
set(TULIP_SHARED_DIR ${ROOT_DIR}/tulip/shared)
set(AMY_DIR ${ROOT_DIR}/amy)
set(LITTLEFS_DIR ${ROOT_DIR}/micropython/lib/littlefs)
set(LV_BINDING_DIR ${ROOT_DIR}/lv_binding_micropython_tulip)
set(LVGL_DIR ${LV_BINDING_DIR}/lvgl)

include(${PORT_DIR}/amy_sources.cmake)
file(GLOB_RECURSE LVGL_SOURCES ${LVGL_DIR}/src/*.c)
list(FILTER LVGL_SOURCES EXCLUDE REGEX "/stdlib/micropython/")
set(DISPLAY_SOURCES
    ${PORT_DIR}/native_lvgl_alloc.c
    ${PORT_DIR}/native_ui.c
    ${PORT_DIR}/esp32s3_display.c
    ${PORT_DIR}/esp_lcd_touch.c
    ${PORT_DIR}/esp_lcd_touch_gt911.c
    ${PORT_DIR}/gt911_touchscreen.c
    ${TULIP_SHARED_DIR}/display.c
    ${TULIP_SHARED_DIR}/polyfills.c
    ${TULIP_SHARED_DIR}/keyscan.c
    ${TULIP_SHARED_DIR}/smallfont.c
    ${TULIP_SHARED_DIR}/bigfont.c
)

idf_component_register(
    SRCS
        ${PORT_DIR}/native_main.c
        ${PORT_DIR}/native_platform.c
        ${PORT_DIR}/native_storage.c
        ${PORT_DIR}/native_amy_storage.c
        ${LITTLEFS_DIR}/lfs2.c
        ${LITTLEFS_DIR}/lfs2_util.c
        ${AMY_SOURCES}
        ${LVGL_SOURCES}
        ${DISPLAY_SOURCES}
        ${TULIP_SHARED_DIR}/amy_connector.c
        ${TULIP_SHARED_DIR}/modula/module.c
        ${TULIP_SHARED_DIR}/modula/module_registry.c
        ${TULIP_SHARED_DIR}/modula/juno_module.c
    INCLUDE_DIRS
        ${PORT_DIR}
        ${TULIP_SHARED_DIR}
        ${AMY_DIR}/src
        ${LITTLEFS_DIR}
        ${LV_BINDING_DIR}
        ${LVGL_DIR}/src
    PRIV_REQUIRES
        app_update driver esp_event esp_lcd esp_partition esp_psram esp_timer
        nvs_flash usb
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    MODULA_NATIVE_LVGL
    ${BOARD_DEFINITION1} ${BOARD_DEFINITION2}
    GAMMA9001 STATIC=static
    LV_CONF_PATH=${PORT_DIR}/native_lvgl_conf.h
    LFS2_MULTIVERSION LFS2_NO_MALLOC LFS2_NO_DEBUG
)
target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wno-clobbered
    -Wno-uninitialized
    -Wno-dangling-pointer
    -Wno-deprecated-declarations
    -Wno-missing-field-initializers
    -Wno-unused-const-variable
    -fsingle-precision-constant
    -Wno-strict-aliasing
)

# M1-011G native-r11: preserve AMY's Tulip-specific allocation and placement
# policies, except in the two translation units with VM parser branches.
set(AMY_R11_SOURCES ${AMY_SOURCES})
list(REMOVE_ITEM AMY_R11_SOURCES ${AMY_DIR}/src/amy_midi.c ${AMY_DIR}/src/parse.c)
set_source_files_properties(${AMY_R11_SOURCES}
    ${TULIP_SHARED_DIR}/amy_connector.c
    ${TULIP_SHARED_DIR}/modula/juno_module.c
    PROPERTIES COMPILE_DEFINITIONS TULIP)
set_source_files_properties(${LVGL_SOURCES} ${DISPLAY_SOURCES}
    PROPERTIES COMPILE_OPTIONS "-include;${LVGL_DIR}/src/lv_conf_internal.h")

# Retain the prepared services through section GC while app_main only reports
# a linkage build. Remove these roots once the native host calls the APIs.
foreach(symbol IN ITEMS
    run_amy amy_stop
    modula_platform_init modula_platform_report_startup modula_platform_ready
    modula_platform_confirm_boot
    modula_storage_mount modula_storage_unmount modula_storage_open
    modula_storage_read modula_storage_write modula_storage_seek
    modula_storage_sync modula_storage_close modula_storage_mkdir modula_storage_remove
    display_init display_teardown run_esp32s3_display run_gt911
    native_ui_prepare native_ui_start_failed native_ui_get_status native_ui_request_stop
    modula_module_count modula_module_at modula_module_load modula_module_activate
    modula_module_deactivate modula_module_unload
)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--undefined=${symbol}")
endforeach()
