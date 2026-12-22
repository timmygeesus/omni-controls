# SPDX-License-Identifier: GPL-3.0-or-later
# Runs PROG (with ARG, if given) and fails unless its output is exactly WANT, a recording.
execute_process(COMMAND "${PROG}" ${ARG} OUTPUT_VARIABLE got RESULT_VARIABLE rc)
file(READ "${WANT}" want)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "${PROG} failed: ${rc}")
endif()
if(NOT got STREQUAL want)
  get_filename_component(name "${WANT}" NAME_WE)
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/${name}_got.txt" "${got}")
  message(FATAL_ERROR "behaviour differs from ${WANT}: see ${name}_got.txt (diff it)")
endif()
