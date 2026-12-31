# AMY source set used by the R11 native and existing ESP32-S3 builds.
# Prepare sources and headers together, including legacy QSTR inputs.
set(AMY_CORE_PREPARE ${CMAKE_CURRENT_LIST_DIR}/../../tools/prepare_amy_core.py)
set(AMY_CORE_PATCHES
    ${CMAKE_CURRENT_LIST_DIR}/../../tools/amy_core_init_a3bd14b.patch
    ${CMAKE_CURRENT_LIST_DIR}/../../tools/amy_esp_i2s_a3bd14b.patch
    ${CMAKE_CURRENT_LIST_DIR}/../../tools/amy_lifecycle_b3c1a_a3bd14b.patch
    ${CMAKE_CURRENT_LIST_DIR}/../../tools/amy_live_edit_a3bd14b.patch)
set(AMY_SOURCE_DIR ${CMAKE_BINARY_DIR}/amy_core)
if(NOT CMAKE_SCRIPT_MODE_FILE)
    file(GLOB AMY_CORE_ORIGINALS CONFIGURE_DEPENDS
        ${AMY_DIR}/src/*.c ${AMY_DIR}/src/*.h ${AMY_DIR}/src/*.inc)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${AMY_CORE_PREPARE} ${AMY_CORE_PATCHES} ${AMY_CORE_ORIGINALS})
    execute_process(
        COMMAND "${PYTHON}" "${AMY_CORE_PREPARE}" "${AMY_SOURCE_DIR}" --r11
        RESULT_VARIABLE AMY_CORE_RESULT)
    if(NOT AMY_CORE_RESULT STREQUAL "0")
        message(FATAL_ERROR "Pinned AMY checked-core preparation failed")
    endif()
endif()
set(AMY_SOURCES
    ${AMY_SOURCE_DIR}/algorithms.c
    ${AMY_SOURCE_DIR}/custom.c
    ${AMY_SOURCE_DIR}/patches.c
    ${AMY_SOURCE_DIR}/amy.c
    ${AMY_SOURCE_DIR}/delay.c
    ${AMY_SOURCE_DIR}/envelope.c
    ${AMY_SOURCE_DIR}/filters.c
    ${AMY_SOURCE_DIR}/oscillators.c
    ${AMY_SOURCE_DIR}/amy_midi.c
    ${AMY_SOURCE_DIR}/transfer.c
    ${AMY_SOURCE_DIR}/api.c
    ${AMY_SOURCE_DIR}/sequencer.c
    ${AMY_SOURCE_DIR}/pcm.c
    ${AMY_SOURCE_DIR}/i2s.c
    ${AMY_SOURCE_DIR}/log2_exp2.c
    ${AMY_SOURCE_DIR}/interp_partials.c
    ${AMY_SOURCE_DIR}/parse.c
    ${AMY_SOURCE_DIR}/instrument.c
    ${AMY_SOURCE_DIR}/midi_mappings.c
    ${AMY_SOURCE_DIR}/note_output.c
    ${AMY_SOURCE_DIR}/cv_trigger.c
)
