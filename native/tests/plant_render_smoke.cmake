# Drives the whole plant palette through one rendered frame. The smoke used to
# read a four-entry colour table, so a deck whose plants did not all come from
# the first four behaviours read past its end; this keeps a rendered frame of
# every behaviour in the build tree so the palette stays visible in review.
if(NOT DEFINED PROGRAM OR NOT DEFINED CONTENT OR NOT DEFINED FRAME)
    message(FATAL_ERROR "PROGRAM, CONTENT and FRAME are required")
endif()

set(frame "${FRAME}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "SDL_VIDEODRIVER=dummy" "PVZ_SMOKE_PNG=${frame}"
            "${PROGRAM}" --plant-smoke "${CONTENT}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Plant palette smoke failed (${result}): ${output}${error}")
endif()
if(NOT EXISTS "${frame}")
    message(FATAL_ERROR "Plant palette smoke produced no frame at ${frame}")
endif()
file(SIZE "${frame}" frame_size)
if(frame_size LESS 1024)
    message(FATAL_ERROR "Plant palette frame is suspiciously small (${frame_size} bytes)")
endif()
message(STATUS "Plant palette frame: ${frame} (${frame_size} bytes)")
