# The Windows package is whatever this rule stages: a native Release build plus the
# data, licences and runtime it needs. This checks that the stage is complete and
# that the executable in it is the one the build just produced.
if(NOT DEFINED BUILD_DIR OR NOT DEFINED STAGE)
    message(FATAL_ERROR "install_staging.cmake needs BUILD_DIR and STAGE")
endif()
if(NOT DEFINED CONFIG OR CONFIG STREQUAL "")
    set(CONFIG Release)
endif()

file(REMOVE_RECURSE "${STAGE}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${BUILD_DIR}" --config "${CONFIG}" --prefix "${STAGE}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "cmake --install failed (${result})\n${output}\n${errors}")
endif()

foreach(required
        "PvZ2SHUTTLE.exe"
        "content/plants.json"
        "content/levels/frontyard_1.json"
        "licenses/SDL3.txt"
        "LICENSE")
    set(path "${STAGE}/${required}")
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "the staged package is missing ${required}")
    endif()
endforeach()

# bin/ used to receive a second copy of the runtime; a package must not depend on
# which of the two a loader finds first.
if(EXISTS "${STAGE}/bin")
    message(FATAL_ERROR "the staged package still contains a bin/ directory")
endif()

file(SHA256 "${STAGE}/PvZ2SHUTTLE.exe" staged)
# The build tree may be multi-config (Visual Studio: <build>/Release/) or single-config
# (Ninja: <build>/). The caller passes the real target file; the other two are fallbacks
# so a hand-run of this script keeps working.
if(DEFINED EXE AND NOT EXE STREQUAL "" AND EXISTS "${EXE}")
    set(built_exe "${EXE}")
elseif(EXISTS "${BUILD_DIR}/${CONFIG}/PvZ2SHUTTLE.exe")
    set(built_exe "${BUILD_DIR}/${CONFIG}/PvZ2SHUTTLE.exe")
elseif(EXISTS "${BUILD_DIR}/PvZ2SHUTTLE.exe")
    set(built_exe "${BUILD_DIR}/PvZ2SHUTTLE.exe")
else()
    message(FATAL_ERROR "cannot find the built executable under ${BUILD_DIR}")
endif()
file(SHA256 "${built_exe}" built)
if(NOT staged STREQUAL built)
    message(FATAL_ERROR "the staged executable is not the build output")
endif()

file(GLOB python_artifacts "${STAGE}/game" "${STAGE}/PvZ2SHUTTLE.exe.manifest")
if(python_artifacts)
    message(FATAL_ERROR "the staged package still carries legacy Python packaging: ${python_artifacts}")
endif()

message(STATUS "install staging: ${STAGE}")
