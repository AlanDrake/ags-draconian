# The engine's restore flow (docs/refactor/PLAN.md, task 5.11 steps 2 and 3): one run of the game in
# Engine/test/data/restore_flow (built by make_fixture.py there) saves, then restores a truncated save,
# a save its script refuses, a save with a component ignored and a plain save (checked again a few frames
# later: the room's play values that the save holds, the player's region among them), restarts the game
# without a restart point (a new game from the definition), restores a save into the restarted game,
# restarts it from a restart point, and restores a save in the room's "leaves" event, and checks the
# state after each. The game's script
# (restore_flow.asc) writes restore_flow.txt: "<scenario>: PASS" or "<scenario>: FAIL <what differs>"
# per scenario, then "done".
#
#   cmake -DENGINE=<ags> -DFIXTURE=<Engine/test/data/restore_flow> -DWORK=<dir> [-DONLY=<scenario>]
#         [-DGFX=<driver>] -P restore_flow.cmake
#
# ONLY runs "save" and that scenario alone (truncated, refused, ignored, restored, restart,
# after_restart, restart_point, leave_restore; after_restart runs restart before it). GFX is the graphics driver
# (Software by default; D3D9, D3D11, OGL): a restore drops and rebuilds the driver's textures.
cmake_minimum_required(VERSION 3.13) # IN_LIST, list(SUBLIST), string(JOIN) in script mode

foreach(var ENGINE FIXTURE WORK)
    if(NOT DEFINED ${var})
        message(FATAL_ERROR "${var} is not set")
    endif()
endforeach()

set(scenarios save truncated refused ignored restored restart after_restart restart_point leave_restore)
if(DEFINED ONLY AND NOT ONLY STREQUAL "")
    if(NOT ONLY IN_LIST scenarios OR ONLY STREQUAL "save")
        message(FATAL_ERROR "ONLY=${ONLY}: not one of truncated, refused, ignored, restored, restart, "
                            "after_restart, restart_point, leave_restore")
    endif()
    if(ONLY STREQUAL "after_restart")
        set(scenarios save restart after_restart)
    else()
        set(scenarios save ${ONLY})
    endif()
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
if(DEFINED ONLY AND NOT ONLY STREQUAL "")
    file(WRITE "${WORK}/restore_flow_only.txt" "${ONLY}\n")
endif()

if(NOT DEFINED GFX OR GFX STREQUAL "")
    set(GFX Software)
endif()

execute_process(
    COMMAND "${ENGINE}" --gfxdriver ${GFX} --windowed --background --no-message-box --nosound
            --log-stdout=all:info --user-data-dir "${WORK}" "${FIXTURE}/game.ags"
    WORKING_DIRECTORY "${WORK}"
    TIMEOUT 120
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE out)
file(WRITE "${WORK}/engine.log" "${out}")

# The end of the log, for a failure report
string(REPLACE "\r" "" log_text "${out}")
string(REGEX MATCHALL "[^\n]*\n" log_lines "${log_text}")
list(LENGTH log_lines log_count)
set(log_tail "")
if(log_count GREATER 0)
    math(EXPR first "${log_count} - 25")
    if(first LESS 0)
        set(first 0)
    endif()
    list(SUBLIST log_lines ${first} -1 tail_lines)
    string(JOIN "" log_tail ${tail_lines})
endif()

set(result_file "${WORK}/restore_flow.txt")
if(NOT EXISTS "${result_file}")
    message(FATAL_ERROR "The game wrote no result (engine exit: ${rc}); log: ${WORK}/engine.log\n${log_tail}")
endif()
file(READ "${result_file}" result_text)
file(STRINGS "${result_file}" result_lines)

set(failed "")
foreach(scenario IN LISTS scenarios)
    set(found "")
    foreach(line IN LISTS result_lines)
        if(line MATCHES "^${scenario}: ")
            set(found "${line}")
        endif()
    endforeach()
    if(found STREQUAL "")
        string(APPEND failed "  ${scenario}: no result\n")
    elseif(NOT found STREQUAL "${scenario}: PASS")
        string(APPEND failed "  ${found}\n")
    endif()
endforeach()
list(LENGTH result_lines result_count)
set(last "")
if(result_count GREATER 0)
    list(GET result_lines -1 last)
endif()
if(NOT last STREQUAL "done")
    string(APPEND failed "  the result does not end with 'done' (engine exit: ${rc})\n")
endif()

if(NOT failed STREQUAL "")
    message(FATAL_ERROR "Restore flow failed:\n${failed}Result file ${result_file}:\n${result_text}"
                        "Log ${WORK}/engine.log, last lines:\n${log_tail}")
endif()
message(STATUS "restore_flow (${scenarios}): PASS")
