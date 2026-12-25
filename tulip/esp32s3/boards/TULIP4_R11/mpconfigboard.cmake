set(IDF_TARGET esp32s3)

set(BOARD_DEFINITION1 TULIP4_R11)
set(BOARD_DEFINITION2 MAKERFABS)

set(SDKCONFIG_DEFAULTS
    boards/TULIP4_R11/native-sdkconfig/sdkconfig.base
    boards/TULIP4_R11/native-sdkconfig/sdkconfig.240mhz
    boards/sdkconfig.tulip
    boards/N32R8/sdkconfig.board
    boards/TULIP4_R11/sdkconfig.board
)
