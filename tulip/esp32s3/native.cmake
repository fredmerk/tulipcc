# SPDX-License-Identifier: MIT
# Standalone native R11 component, using the M1-011 compilation profiles.
set(PORT_DIR ${CMAKE_CURRENT_LIST_DIR})
get_filename_component(ROOT_DIR ${PORT_DIR}/../.. ABSOLUTE)
set(TULIP_SHARED_DIR ${ROOT_DIR}/tulip/shared)
set(AMY_DIR ${ROOT_DIR}/amy)
set(LITTLEFS_DIR ${PORT_DIR}/third_party/littlefs)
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

set(STATIC_INSTRUMENT_SOURCES)
if(NOT MODULA_PRODUCT)
    list(APPEND STATIC_INSTRUMENT_SOURCES
        ${TULIP_SHARED_DIR}/modula/module.c
        ${TULIP_SHARED_DIR}/modula/module_registry.c
        ${TULIP_SHARED_DIR}/modula/noju_module.c)
endif()

idf_component_register(
    SRCS
        ${PORT_DIR}/native_main.c
        ${PORT_DIR}/native_ui_startup.c
        ${PORT_DIR}/native_platform.c
        ${PORT_DIR}/native_storage.c
        ${PORT_DIR}/native_amy_storage.c
        ${PORT_DIR}/native_audio.c
        ${PORT_DIR}/native_midi_ingress.c
        ${PORT_DIR}/native_midi_tx.c
        ${LITTLEFS_DIR}/lfs2.c
        ${LITTLEFS_DIR}/lfs2_util.c
        ${AMY_SOURCES}
        ${LVGL_SOURCES}
        ${DISPLAY_SOURCES}
        ${TULIP_SHARED_DIR}/amy_connector.c
        ${TULIP_SHARED_DIR}/modula/preset.c
        ${TULIP_SHARED_DIR}/modula/preset_worker.c
        ${TULIP_SHARED_DIR}/modula/midi_settings.c
        ${STATIC_INSTRUMENT_SOURCES}
        ${TULIP_SHARED_DIR}/amy_voice_control.c
    INCLUDE_DIRS
        ${PORT_DIR}
        ${TULIP_SHARED_DIR}
        ${AMY_SOURCE_DIR}
        ${LITTLEFS_DIR}
        ${LV_BINDING_DIR}
        ${LVGL_DIR}/src
    PRIV_REQUIRES
        app_update driver esp_event esp_lcd esp_mm esp_partition esp_psram esp_timer
        nvs_flash usb
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    MODULA_NATIVE_LVGL
    ${BOARD_DEFINITION1} ${BOARD_DEFINITION2}
    AMY_NO_BUILTIN_PCM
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
# Audio startup stays out of the image until the B3C-2 target gates pass.
option(MODULA_NATIVE_AUDIO "Start native I2S audio and NOJU at boot" OFF)
if(MODULA_NATIVE_AUDIO)
    message(WARNING "Native audio startup is enabled. Hardware validation requires explicit flash approval.")
endif()
option(MODULA_NATIVE_VALIDATION "Instrument integrated R11 audio and display validation" OFF)
option(MODULA_NATIVE_QUALIFICATION "Enable lab-only B3C qualification probes and controls" OFF)
set(MODULA_NATIVE_SCANOUT "BACKGROUND_ONLY" CACHE STRING "Native R11 scanout profile")
set_property(CACHE MODULA_NATIVE_SCANOUT PROPERTY STRINGS BACKGROUND_ONLY DIRECT_PSRAM COMPOSITOR)
if(NOT MODULA_NATIVE_SCANOUT MATCHES "^(BACKGROUND_ONLY|DIRECT_PSRAM|COMPOSITOR)$")
    message(FATAL_ERROR "Select BACKGROUND_ONLY, DIRECT_PSRAM or COMPOSITOR for MODULA_NATIVE_SCANOUT")
endif()
set(scanout_sources ${PORT_DIR}/esp32s3_display.c ${PORT_DIR}/native_main.c
    ${TULIP_SHARED_DIR}/display.c)
if(NOT MODULA_NATIVE_SCANOUT STREQUAL "COMPOSITOR")
    set_property(SOURCE ${scanout_sources} APPEND PROPERTY COMPILE_DEFINITIONS MODULA_DISPLAY_NO_OVERLAYS)
endif()
if(MODULA_NATIVE_SCANOUT STREQUAL "DIRECT_PSRAM")
    set_property(SOURCE ${scanout_sources} ${PORT_DIR}/native_ui.c ${PORT_DIR}/native_validation.c
        APPEND PROPERTY COMPILE_DEFINITIONS MODULA_DIRECT_PSRAM)
elseif(MODULA_NATIVE_SCANOUT STREQUAL "BACKGROUND_ONLY")
    set_property(SOURCE ${scanout_sources} ${PORT_DIR}/native_validation.c
        APPEND PROPERTY COMPILE_DEFINITIONS MODULA_BACKGROUND_REFILL)
endif()

set(MODULA_NATIVE_VALIDATION_WORKLOAD "REFERENCE" CACHE STRING "Native display validation workload")
set_property(CACHE MODULA_NATIVE_VALIDATION_WORKLOAD PROPERTY STRINGS REFERENCE LOCAL QUANTIZED)
if(MODULA_NATIVE_QUALIFICATION)
    if(NOT MODULA_NATIVE_VALIDATION OR NOT MODULA_NATIVE_SCANOUT STREQUAL "DIRECT_PSRAM"
       OR NOT MODULA_NATIVE_VALIDATION_WORKLOAD STREQUAL "LOCAL")
        message(FATAL_ERROR "B3C qualification requires Direct PSRAM with Local validation")
    endif()
    target_sources(${COMPONENT_LIB} PRIVATE ${PORT_DIR}/native_qualification.c)
    target_link_libraries(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=amy_try_grab_render_lock" "-Wl,--wrap=esp_partition_read"
        "-Wl,--wrap=esp_partition_write" "-Wl,--wrap=esp_partition_erase_range")
    set_property(SOURCE ${scanout_sources} ${PORT_DIR}/native_qualification.c
        ${PORT_DIR}/native_validation.c ${PORT_DIR}/native_validation_ui.c
        APPEND PROPERTY COMPILE_DEFINITIONS MODULA_NATIVE_QUALIFICATION)
endif()
if(MODULA_NATIVE_VALIDATION)
    if(NOT MODULA_NATIVE_AUDIO)
        message(FATAL_ERROR "MODULA_NATIVE_VALIDATION requires MODULA_NATIVE_AUDIO")
    endif()
    if(NOT MODULA_NATIVE_VALIDATION_WORKLOAD MATCHES "^(REFERENCE|LOCAL|QUANTIZED)$")
        message(FATAL_ERROR "Select REFERENCE, LOCAL or QUANTIZED for MODULA_NATIVE_VALIDATION_WORKLOAD")
    endif()
    target_sources(${COMPONENT_LIB} PRIVATE
        ${PORT_DIR}/native_validation.c ${PORT_DIR}/native_validation_ui.c)
    set_property(SOURCE ${PORT_DIR}/esp32s3_display.c ${PORT_DIR}/native_validation.c
        APPEND PROPERTY COMPILE_DEFINITIONS MODULA_SCANOUT_DIAGNOSTICS)
    if(NOT MODULA_NATIVE_SCANOUT STREQUAL "DIRECT_PSRAM")
        set_property(SOURCE ${PORT_DIR}/esp32s3_display.c ${PORT_DIR}/native_validation.c
            ${TULIP_SHARED_DIR}/display.c APPEND PROPERTY COMPILE_DEFINITIONS MODULA_REFILL_PROBE)
    endif()
    set_property(SOURCE ${PORT_DIR}/native_validation_ui.c APPEND PROPERTY COMPILE_DEFINITIONS
        "MODULA_VALIDATION_UI_${MODULA_NATIVE_VALIDATION_WORKLOAD}")
    target_link_libraries(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=amy_render" "-Wl,--wrap=i2s_channel_write")
    set_property(SOURCE ${PORT_DIR}/native_validation.c APPEND PROPERTY COMPILE_DEFINITIONS TULIP)
endif()

set(AMY_R11_SOURCES ${AMY_SOURCES})
list(REMOVE_ITEM AMY_R11_SOURCES ${AMY_SOURCE_DIR}/amy_midi.c ${AMY_SOURCE_DIR}/parse.c)
set_property(SOURCE ${AMY_SOURCE_DIR}/i2s.c APPEND PROPERTY COMPILE_DEFINITIONS MODULA_NATIVE_I2S_AUTO_CLEAR)
set_property(SOURCE ${AMY_R11_SOURCES}
    ${TULIP_SHARED_DIR}/amy_connector.c
    ${TULIP_SHARED_DIR}/amy_voice_control.c
    ${TULIP_SHARED_DIR}/modula/noju_module.c
    ${PORT_DIR}/native_audio.c
    ${PORT_DIR}/native_main.c
    APPEND PROPERTY COMPILE_DEFINITIONS TULIP)
if(MODULA_NATIVE_AUDIO)
    set_property(SOURCE ${PORT_DIR}/native_main.c APPEND PROPERTY COMPILE_DEFINITIONS MODULA_NATIVE_AUDIO)
endif()
if(MODULA_NATIVE_VALIDATION)
    set_property(SOURCE ${PORT_DIR}/native_main.c ${PORT_DIR}/native_ui.c ${TULIP_SHARED_DIR}/display.c
        APPEND PROPERTY COMPILE_DEFINITIONS MODULA_NATIVE_VALIDATION)
endif()
if(MODULA_PLAYABLE)
    if(NOT MODULA_PLAYABLE MATCHES "^(VOLATILE|WRITES)$" OR NOT MODULA_NATIVE_AUDIO
       OR MODULA_NATIVE_VALIDATION OR NOT MODULA_NATIVE_SCANOUT STREQUAL "DIRECT_PSRAM"
       OR CONFIG_ESP_CONSOLE_SECONDARY_USB_SERIAL_JTAG OR NOT CONFIG_ESP_CONSOLE_UART_DEFAULT)
        message(FATAL_ERROR "Playable requires independent UART, internal USB PHY and normal Direct PSRAM audio")
    endif()
    if(MODULA_PRODUCT)
        if(MODULA_MODULE_PROBE OR NOT MODULA_PLAYABLE STREQUAL "WRITES")
            message(FATAL_ERROR "Modular requires standalone Writes")
        endif()
        set(SDK ${ROOT_DIR}/instruments/sdk)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE MODULA_PRODUCT)
        target_include_directories(${COMPONENT_LIB} PRIVATE ${SDK})
        target_link_libraries(${COMPONENT_LIB} PRIVATE idf::mbedtls)
        target_sources(${COMPONENT_LIB} PRIVATE ${SDK}/r11_loader.c ${SDK}/product.c
            ${SDK}/screen.c ${SDK}/preset_view.c ${SDK}/catalog.c ${SDK}/session.c ${SDK}/switch.c)
        set_property(SOURCE ${SDK}/product.c APPEND PROPERTY COMPILE_DEFINITIONS TULIP)
        list(APPEND DISPLAY_SOURCES ${SDK}/screen.c ${SDK}/preset_view.c)
    endif()
    if(MODULA_MODULE_PROBE)
        if(NOT MODULA_PLAYABLE STREQUAL "WRITES")
            message(FATAL_ERROR "Module probe requires Writes")
        endif()
        target_link_libraries(${COMPONENT_LIB} PRIVATE idf::mbedtls)
        target_include_directories(${COMPONENT_LIB} PRIVATE ${ROOT_DIR}/instruments/sdk)
        target_sources(${COMPONENT_LIB} PRIVATE ${ROOT_DIR}/instruments/sdk/r11_loader.c
                       ${PORT_DIR}/native_module_probe.c)
        set_property(SOURCE ${PORT_DIR}/native_module_probe.c APPEND PROPERTY COMPILE_DEFINITIONS TULIP)
        set_property(SOURCE ${PORT_DIR}/native_main.c APPEND PROPERTY COMPILE_DEFINITIONS MODULA_PROBE_BOOT)
    endif()
    set(PLAY_SOURCES
        ${PORT_DIR}/native_play.c
        ${PORT_DIR}/native_usb_midi.c
        ${PORT_DIR}/native_trs_midi.c
        ${TULIP_SHARED_DIR}/modula_ui/header.c
        ${TULIP_SHARED_DIR}/modula_ui/noju_view.c
        ${TULIP_SHARED_DIR}/modula_ui/midi_input_view.c)
    if(MODULA_PRODUCT)
        list(REMOVE_ITEM PLAY_SOURCES ${TULIP_SHARED_DIR}/modula_ui/noju_view.c)
    endif()
    target_sources(${COMPONENT_LIB} PRIVATE ${PLAY_SOURCES})
    if(NOJU_SOUND_TRIAL)
        if(NOT MODULA_PLAYABLE STREQUAL "VOLATILE" OR NOT NOJU_SOUND_TRIAL MATCHES "^(A|FAST24|NOISE|LIVE)$")
            message(FATAL_ERROR "NOJU sound trials require Volatile and A, FAST24, NOISE or LIVE")
        endif()
        target_sources(${COMPONENT_LIB} PRIVATE ${ROOT_DIR}/tools/noju_sound_001/probe.c)
        set_property(SOURCE ${PORT_DIR}/native_play.c ${PORT_DIR}/native_main.c
            ${ROOT_DIR}/tools/noju_sound_001/probe.c APPEND PROPERTY COMPILE_DEFINITIONS
            "NOJU_SOUND_TRIAL=\"${NOJU_SOUND_TRIAL}\"")
        target_link_libraries(${COMPONENT_LIB} INTERFACE
            "-Wl,--wrap=amy_execute_deltas" "-Wl,--wrap=amy_render" "-Wl,--wrap=amy_fill_buffer")
        if(NOT NOJU_SOUND_TRIAL STREQUAL "LIVE")
            set_property(SOURCE ${TULIP_SHARED_DIR}/modula/noju_module.c
                APPEND PROPERTY COMPILE_DEFINITIONS NOJU_SOUND_LEGACY)
        endif()
        if(NOJU_SOUND_TRIAL STREQUAL "LIVE")
            target_compile_definitions(${COMPONENT_LIB} PRIVATE MODULA_LIVE_TRIAL)
            set_property(SOURCE ${TULIP_SHARED_DIR}/modula/noju_module.c
                APPEND PROPERTY COMPILE_DEFINITIONS NOJU_SOUND_FAST NOJU_SOUND_24 NOJU_SOUND_NOISE=0)
            target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=render_noise" "-Wl,--wrap=filter_process")
        elseif(NOJU_SOUND_TRIAL STREQUAL "FAST24")
            set_property(SOURCE ${TULIP_SHARED_DIR}/modula/noju_module.c
                APPEND PROPERTY COMPILE_DEFINITIONS NOJU_SOUND_FAST NOJU_SOUND_24)
        elseif(NOJU_SOUND_TRIAL STREQUAL "NOISE")
            set_property(SOURCE ${TULIP_SHARED_DIR}/modula/noju_module.c
                APPEND PROPERTY COMPILE_DEFINITIONS NOJU_SOUND_NOISE=3)
        endif()
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ROOT_DIR}/VERSION")
    file(STRINGS "${ROOT_DIR}/VERSION" product_version LIMIT_COUNT 1)
    # ESP-IDF can truncate PROJECT_VER. Use the same 12 Git digits as Windows.
    execute_process(COMMAND git describe --always --abbrev=12 --dirty "--exclude=*"
        WORKING_DIRECTORY "${ROOT_DIR}" OUTPUT_VARIABLE revision
        OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    set_property(SOURCE ${TULIP_SHARED_DIR}/modula_ui/header.c APPEND PROPERTY COMPILE_DEFINITIONS
        "MODULA_VERSION=\"${product_version}\"" "MODULA_REVISION=\"${revision}\""
        "MODULA_CONFIGURATION=\"${MODULA_PLAYABLE}\"")
    set_property(SOURCE ${PLAY_SOURCES} ${PORT_DIR}/native_ui.c ${PORT_DIR}/native_main.c
        ${PORT_DIR}/native_storage.c APPEND PROPERTY COMPILE_DEFINITIONS MODULA_PLAYABLE MODULA_PLAY_${MODULA_PLAYABLE})
    set_property(SOURCE ${TULIP_SHARED_DIR}/modula/preset_worker.c APPEND PROPERTY COMPILE_DEFINITIONS MODULA_PLAYABLE)
    set_property(SOURCE ${PORT_DIR}/native_play.c APPEND PROPERTY COMPILE_DEFINITIONS TULIP)
    list(APPEND DISPLAY_SOURCES ${PLAY_SOURCES})
endif()
set_source_files_properties(${LVGL_SOURCES} ${DISPLAY_SOURCES}
    PROPERTIES COMPILE_OPTIONS "-include;${LVGL_DIR}/src/lv_conf_internal.h")

# Retain prepared APIs for the remaining startup stages through section GC.
foreach(symbol IN ITEMS
    run_amy amy_stop amy_core_init amy_core_deinit
    amy_esp_audio_start amy_esp_audio_stop amy_esp_audio_status
    native_audio_start native_audio_recover native_audio_stop
    native_audio_get_state native_audio_first_fault
    modula_platform_ready
    modula_platform_confirm_boot
    preset_worker_start preset_worker_send preset_worker_take preset_worker_stop
    midi_settings_load midi_settings_write midi_preferences_stage midi_preferences_complete
    preset_dispatch preset_execute preset_complete modula_noju_session modula_noju_saved modula_noju_submit
    modula_storage_open
    modula_storage_read modula_storage_write modula_storage_seek
    modula_storage_sync modula_storage_close modula_storage_mkdir modula_storage_remove
    modula_module_count modula_module_at modula_module_load modula_module_activate
    modula_module_deactivate modula_module_unload
)
    if(MODULA_PRODUCT AND symbol MATCHES "^modula_(noju_|module_)")
        continue()
    endif()
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--undefined=${symbol}")
endforeach()
