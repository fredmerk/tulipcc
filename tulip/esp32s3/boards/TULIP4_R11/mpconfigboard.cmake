set(IDF_TARGET esp32s3)

set(MICROPY_PY_TINYUSB ON)


set(BOARD_DEFINITION1 TULIP4_R11)
set(BOARD_DEFINITION2 MAKERFABS)

if(MODULA_NATIVE)
    set(R11_SDKCONFIG_DIR boards/TULIP4_R11/native-sdkconfig)
else()
    set(R11_SDKCONFIG_DIR ../../micropython/ports/esp32/boards)
endif()

set(SDKCONFIG_DEFAULTS
    ${R11_SDKCONFIG_DIR}/sdkconfig.base
    ${R11_SDKCONFIG_DIR}/sdkconfig.240mhz
    boards/sdkconfig.tulip
    boards/N32R8/sdkconfig.board
    boards/TULIP4_R11/sdkconfig.board
)

list(APPEND MICROPY_SOURCE_BOARD
     gt911_touchscreen.c
     esp_lcd_touch_gt911.c
     esp32s3_display.c
     usb_host.c
)