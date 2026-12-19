# SPDX-License-Identifier: MIT
# A single deterministic sample bank shared by portable streams and ports.
set(NJ_GM_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
function(nj_add_gm_bank target)
    find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
    set(generator "${NJ_GM_ROOT}/tools/make_gm_bank.py")
    set(bank "${CMAKE_CURRENT_BINARY_DIR}/nj_gm_data.c")
    add_custom_command(OUTPUT "${bank}"
        COMMAND "${Python3_EXECUTABLE}" "${generator}" "${bank}.tmp"
        COMMAND "${CMAKE_COMMAND}" -E rename "${bank}.tmp" "${bank}"
        DEPENDS "${generator}" VERBATIM)
    target_sources(${target} PRIVATE "${NJ_GM_ROOT}/src/midp/nj_gm.c" "${bank}")
    target_include_directories(${target} PRIVATE "${NJ_GM_ROOT}/src/midp")
    target_compile_definitions(${target} PRIVATE NJ_MIDI_GM=1)
endfunction()
