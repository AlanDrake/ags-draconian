# Compatibility contracts C1 and C2 (docs/refactor/PLAN.md): the engine runs a game built by a
# released AGS 4 editor and restores a save of the game. The game's own script
# (Common/test/data/compat/fixture.asc) sets known state and saves to slot 1 when the slot is empty; with a save in
# the slot, it restores it, checks the restored state and writes c1result.txt.
#
#   cmake -DENGINE=<ags> -DFIXTURE=<dir> -DWORK=<dir> [-DGAME=<game.ags>] [-DMAKE_SAVE=ON]
#         -P compat_restore.cmake
#
# GAME is the game that runs, ${FIXTURE}/game.ags unless given: a save written by another engine for a game of another
# fixture names that game. With MAKE_SAVE, this engine runs the game once first in the empty work directory, which
# writes the save (the game then quits); without it, the save is ${FIXTURE}/agssave.001. Then the engine runs the game
# again, which restores the save.
foreach(var ENGINE FIXTURE WORK)
    if(NOT DEFINED ${var})
        message(FATAL_ERROR "${var} is not set")
    endif()
endforeach()
if(NOT DEFINED GAME)
    set(GAME "${FIXTURE}/game.ags")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

# Runs the game once in the work directory; out_var takes the engine's output, rc_var its exit code
function(run_game log_name out_var rc_var)
    execute_process(
        COMMAND "${ENGINE}" --gfxdriver Software --windowed --background --no-message-box --nosound
                --log-stdout=all:info --user-data-dir "${WORK}" "${GAME}"
        WORKING_DIRECTORY "${WORK}"
        TIMEOUT 120
        RESULT_VARIABLE rc
        OUTPUT_VARIABLE out
        ERROR_VARIABLE out)
    file(WRITE "${WORK}/${log_name}" "${out}")
    set(${out_var} "${out}" PARENT_SCOPE)
    set(${rc_var} "${rc}" PARENT_SCOPE)
endfunction()

if(MAKE_SAVE)
    run_game(save.log out rc)
    if(NOT EXISTS "${WORK}/agssave.001")
        message(FATAL_ERROR "The first run wrote no save (engine exit: ${rc}); log: ${WORK}/save.log\n${out}")
    endif()
    if(EXISTS "${WORK}/c1result.txt")
        message(FATAL_ERROR "The first run restored a save it was not given; log: ${WORK}/save.log")
    endif()
else()
    file(COPY "${FIXTURE}/agssave.001" DESTINATION "${WORK}")
endif()

run_game(engine.log out rc)

set(result_file "${WORK}/c1result.txt")
if(NOT EXISTS "${result_file}")
    message(FATAL_ERROR "The game wrote no result (engine exit: ${rc}); log: ${WORK}/engine.log\n${out}")
endif()
file(STRINGS "${result_file}" result LIMIT_COUNT 1)
if(NOT result STREQUAL "PASS")
    message(FATAL_ERROR "The restored state differs: ${result}; log: ${WORK}/engine.log")
endif()
message(STATUS "${FIXTURE}: ${result}")
