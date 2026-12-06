# Keep the pinned MicroPython sources intact. Its qstr preprocessing command
# exceeds the Windows shell limit when all Tulip/LVGL sources are listed.
set(TULIP_WINDOWS_QSTR_HELPER "${CMAKE_CURRENT_LIST_DIR}/windows_qstr.py")
set(_micropy_rules_path "${MICROPY_DIR}/py/mkrules.cmake")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_micropy_rules_path}")
file(READ "${_micropy_rules_path}" _micropy_rules)
set(_qstr_command [=[COMMAND ${Python3_EXECUTABLE} ${MICROPY_PY_DIR}/makeqstrdefs.py pp ${CMAKE_C_COMPILER} -E output ${MICROPY_GENHDR_DIR}/qstr.i.last cflags ${MICROPY_CPP_FLAGS} -DNO_QSTR cxxflags ${MICROPY_CPP_FLAGS} -DNO_QSTR sources ${MICROPY_SOURCE_QSTR}]=])
string(FIND "${_micropy_rules}" "${_qstr_command}" _qstr_command_index)
if(_qstr_command_index EQUAL -1)
    message(FATAL_ERROR "MicroPython qstr rule changed; update windows_micropython.cmake")
endif()
string(REPLACE "# Generate qstrs" [=[
# Generate qstrs, passing the large argument list through a file on Windows.
set(_tulip_qstr_args pp ${CMAKE_C_COMPILER} -E output ${MICROPY_GENHDR_DIR}/qstr.i.last cflags ${MICROPY_CPP_FLAGS} -DNO_QSTR cxxflags ${MICROPY_CPP_FLAGS} -DNO_QSTR sources ${MICROPY_SOURCE_QSTR})
string(REPLACE ";" "\n" _tulip_qstr_args "${_tulip_qstr_args}")
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/qstr-preprocess.args" CONTENT "${_tulip_qstr_args}\n")
string(REPLACE ";" "\n" _tulip_qstr_flags "${MICROPY_CPP_FLAGS}")
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/qstr-preprocess.flags" CONTENT "${_tulip_qstr_flags}\n")
]=] _micropy_rules "${_micropy_rules}")
string(REPLACE "${_qstr_command}" [=[COMMAND ${Python3_EXECUTABLE} ${TULIP_WINDOWS_QSTR_HELPER} ${MICROPY_PY_DIR}/makeqstrdefs.py ${CMAKE_BINARY_DIR}/qstr-preprocess.args]=] _micropy_rules "${_micropy_rules}")
string(REPLACE [=[DEPENDS ${MICROPY_MPVERSION}]=] [=[DEPENDS ${MICROPY_MPVERSION} ${TULIP_WINDOWS_QSTR_HELPER} ${CMAKE_BINARY_DIR}/qstr-preprocess.args]=] _micropy_rules "${_micropy_rules}")
# The following cat/sed/compiler pipeline also exceeds cmd.exe's limit.
string(REGEX REPLACE "COMMAND cat [^\n]+" [=[COMMAND ${Python3_EXECUTABLE} ${TULIP_WINDOWS_QSTR_HELPER} --definitions ${CMAKE_C_COMPILER} ${CMAKE_BINARY_DIR}/qstr-preprocess.flags ${MICROPY_QSTRDEFS_PREPROCESSED} ${MICROPY_QSTRDEFS_PY} ${MICROPY_QSTRDEFS_PORT} ${MICROPY_QSTRDEFS_COLLECTED}]=] _micropy_rules "${_micropy_rules}")
file(WRITE "${CMAKE_BINARY_DIR}/micropython-windows-rules.cmake" "${_micropy_rules}")
include("${CMAKE_BINARY_DIR}/micropython-windows-rules.cmake")
