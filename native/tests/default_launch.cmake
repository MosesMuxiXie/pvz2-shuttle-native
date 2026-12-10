# Starts the client the way a shortcut does: from the tree `cmake --install` produced,
# with no arguments, from a working directory that is not the install directory, and
# without PVZ_CONTENT_ROOT. The data has to be found next to the executable.
#
# Three runs:
#   A  packaged data, no override        -> one fresh frame, exit 0
#   B  PVZ_CONTENT_ROOT points elsewhere -> the override wins and its unreadable file is named
#   C  package without its data          -> refuses to start and says what is missing
if(NOT DEFINED BUILD_DIR OR NOT DEFINED STAGE)
    message(FATAL_ERROR "default_launch.cmake needs BUILD_DIR and STAGE")
endif()
if(NOT DEFINED CONFIG OR CONFIG STREQUAL "")
    set(CONFIG Release)
endif()
if(NOT DEFINED RUN_DIR OR RUN_DIR STREQUAL "")
    set(RUN_DIR "${STAGE} run")
endif()

file(REMOVE_RECURSE "${STAGE}" "${RUN_DIR}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${BUILD_DIR}" --config "${CONFIG}" --prefix "${STAGE}"
    RESULT_VARIABLE install_status OUTPUT_VARIABLE install_output ERROR_VARIABLE install_errors)
if(NOT install_status EQUAL 0)
    message(FATAL_ERROR "the package could not be staged (${install_status})\n${install_output}\n${install_errors}")
endif()

set(installed "${STAGE}/PvZ2SHUTTLE.exe")
if(NOT EXISTS "${installed}")
    message(FATAL_ERROR "the staged package has no executable: ${installed}")
endif()
if(NOT EXISTS "${STAGE}/content/plants.json")
    message(FATAL_ERROR "the staged package has no content beside the executable")
endif()

file(MAKE_DIRECTORY "${RUN_DIR}")
set(frame "${RUN_DIR}/launch frame.bmp")
set(facts "${RUN_DIR}/launch facts.json")
file(REMOVE "${frame}" "${facts}")

# A: the packaged launch itself.
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env --unset=PVZ_CONTENT_ROOT "PVZ_SMOKE=1" "PVZ_SMOKE_PNG=${frame}"
            "PVZ_SMOKE_FACTS=${facts}" "${installed}"
    WORKING_DIRECTORY "${RUN_DIR}"
    RESULT_VARIABLE packaged_status OUTPUT_VARIABLE packaged_output ERROR_VARIABLE packaged_errors
    TIMEOUT 120)
if(NOT packaged_status EQUAL 0)
    message(FATAL_ERROR "the packaged client did not start from its own data (${packaged_status})\n${packaged_output}\n${packaged_errors}")
endif()
if(NOT EXISTS "${frame}")
    message(FATAL_ERROR "the packaged run wrote no frame: this run, not a previous one, has to produce it")
endif()
file(SIZE "${frame}" frame_size)
if(frame_size LESS 1000)
    message(FATAL_ERROR "the packaged run wrote an empty frame (${frame_size} bytes)")
endif()
# The frame proves something drew; the facts prove which entry the no-argument route
# opened. A build that silently fell back to the imported first battle still draws.
if(NOT EXISTS "${facts}")
    message(FATAL_ERROR "the packaged run reported no launch facts: ${facts}")
endif()
file(READ "${facts}" facts_json)
string(JSON facts_entry GET "${facts_json}" entry)
if(NOT facts_entry STREQUAL "original_yard_1")
    message(FATAL_ERROR "the no-argument launch opened \"${facts_entry}\" instead of the original sample")
endif()
string(JSON facts_title GET "${facts_json}" title)
string(JSON facts_label GET "${facts_json}" level_label)
if(NOT facts_title MATCHES "Native Yard")
    message(FATAL_ERROR "the original sample lost its authored title: \"${facts_title}\"")
endif()
if(NOT facts_label STREQUAL facts_title)
    message(FATAL_ERROR "the battle screen shows \"${facts_label}\" instead of the sample title \"${facts_title}\"")
endif()

# B: an explicit content root still overrides the packaged copy, and its error names the
# file that root supplied. A fake root with an unreadable registry is enough to prove it.
set(override "${RUN_DIR}/override content")
file(MAKE_DIRECTORY "${override}/levels")
file(WRITE "${override}/plants.json" "{ this is not json")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "PVZ_CONTENT_ROOT=${override}" "PVZ_SMOKE=1" "${installed}"
    WORKING_DIRECTORY "${RUN_DIR}"
    RESULT_VARIABLE override_status ERROR_VARIABLE override_errors OUTPUT_QUIET
    TIMEOUT 120)
if(override_status EQUAL 0)
    message(FATAL_ERROR "an unreadable content override was accepted instead of failing")
endif()
# The override root is trusted less than the packaged copy, so the failure may come from
# the inventory check or from the registry itself; either way it has to name a file inside
# the root the environment asked for, which is what proves the override was used.
if(NOT override_errors MATCHES "override content")
    message(FATAL_ERROR "the override failure does not name the override root it read:
${override_errors}")
endif()

# C: a package that lost its data must refuse to start, not fall back to something else.
file(RENAME "${STAGE}/content" "${STAGE}/content aside")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env --unset=PVZ_CONTENT_ROOT "PVZ_SMOKE=1" "${installed}"
    WORKING_DIRECTORY "${RUN_DIR}"
    RESULT_VARIABLE missing_status ERROR_VARIABLE missing_errors OUTPUT_QUIET
    TIMEOUT 120)
file(RENAME "${STAGE}/content aside" "${STAGE}/content")
if(missing_status EQUAL 0)
    message(FATAL_ERROR "a package without content started anyway")
endif()
if(NOT missing_errors MATCHES "no content directory found")
    message(FATAL_ERROR "a package without content did not say what was missing:\n${missing_errors}")
endif()

message(STATUS "default launch: ${installed} started from its packaged data in ${RUN_DIR}")
