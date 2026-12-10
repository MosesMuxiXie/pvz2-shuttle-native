execute_process(COMMAND "${PROGRAM}" --replay-first "${CONTENT}" "${SCENARIO}"
    OUTPUT_VARIABLE first ERROR_VARIABLE error RESULT_VARIABLE status)
if(NOT status STREQUAL "0")
    message(FATAL_ERROR "Replay failed: ${error}")
endif()
set(invalid "${CMAKE_CURRENT_BINARY_DIR}/unsorted-replay.json")
file(WRITE "${invalid}" "{\"seed\":1,\"ticks\":10,\"actions\":[{\"tick\":1,\"action\":\"start\"},{\"tick\":0,\"action\":\"start\"}]}")
execute_process(COMMAND "${PROGRAM}" --replay-first "${CONTENT}" "${invalid}"
    RESULT_VARIABLE invalid_status ERROR_VARIABLE invalid_error OUTPUT_QUIET)
if(NOT invalid_status STREQUAL "1" OR NOT invalid_error MATCHES "sorted by tick")
    message(FATAL_ERROR "Unsorted replay inputs were not rejected with an actionable error")
endif()
execute_process(COMMAND "${PROGRAM}" --replay-first "${CONTENT}" "${SCENARIO}"
    OUTPUT_VARIABLE second RESULT_VARIABLE status)
if(NOT status STREQUAL "0" OR NOT first STREQUAL second)
    message(FATAL_ERROR "Identical replay inputs produced different results")
endif()
if(NOT first MATCHES "\"event\":\"sun_dropped\"[^\n]*\"tick\":120[,}]" OR
   NOT first MATCHES "\"event\":\"wave_started\"[^\n]*\"tick\":720[,}]")
    message(FATAL_ERROR "Replay is missing the reference first sun or first wave timing")
endif()

# A replay that never starts a battle is not a successful run: zero ticks with no actions
# must fail, and a zero-tick replay that does start must report battle_started.
set(empty "${CMAKE_CURRENT_BINARY_DIR}/zero-tick-empty.json")
file(WRITE "${empty}" "{\"seed\":1,\"ticks\":0,\"actions\":[]}")
execute_process(COMMAND "${PROGRAM}" --replay-first "${CONTENT}" "${empty}"
    RESULT_VARIABLE empty_status ERROR_VARIABLE empty_error OUTPUT_QUIET)
if(NOT empty_status STREQUAL "1" OR NOT empty_error MATCHES "at least one action")
    message(FATAL_ERROR "a zero-tick replay with no actions was accepted")
endif()

set(started "${CMAKE_CURRENT_BINARY_DIR}/zero-tick-started.json")
file(WRITE "${started}" "{\"seed\":1,\"ticks\":0,\"actions\":[{\"tick\":0,\"action\":\"select\",\"card\":0},{\"tick\":0,\"action\":\"start\"}]}")
execute_process(COMMAND "${PROGRAM}" --replay-first "${CONTENT}" "${started}"
    OUTPUT_VARIABLE started_output RESULT_VARIABLE started_status ERROR_VARIABLE started_error)
if(NOT started_status STREQUAL "0")
    message(FATAL_ERROR "a zero-tick replay that starts the battle failed: ${started_error}")
endif()
if(NOT started_output MATCHES "\"event\":\"battle_started\"")
    message(FATAL_ERROR "a zero-tick replay that starts the battle reported no battle_started event")
endif()

# An entry the start contract refuses must fail here with the same category, and must not
# leave a replay header behind.
set(refused "${CMAKE_CURRENT_BINARY_DIR}/refused-entry.json")
file(WRITE "${refused}" "{\"seed\":1,\"ticks\":5,\"level\":\"carnival_79\",\"actions\":[{\"tick\":0,\"action\":\"start\"}]}")
execute_process(COMMAND "${PROGRAM}" --replay-first "${CONTENT}" "${refused}"
    OUTPUT_VARIABLE refused_output RESULT_VARIABLE refused_status ERROR_VARIABLE refused_error)
if(NOT refused_status STREQUAL "1")
    message(FATAL_ERROR "a replay of an unplayable entry was accepted")
endif()
if(NOT refused_error MATCHES "is unplayable")
    message(FATAL_ERROR "the refusal did not keep the start contract's category: ${refused_error}")
endif()
if(refused_output MATCHES "replay_header")
    message(FATAL_ERROR "a refused replay still wrote a replay header")
endif()
