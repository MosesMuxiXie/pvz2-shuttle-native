cmake_minimum_required(VERSION 3.24)
project(ShuttleIntel LANGUAGES C CXX)

set(SNX_TOOLS_ONLY ON CACHE BOOL "")
set(SNX_PORTABLE_AOT_TARGET ON CACHE BOOL "")
foreach(option BUILD_TESTING SNX_BUILD_TESTING SNX_BUILD_NX SNX_BUILD_GUI SNX_BUILD_ANDROID
               SNX_BUILD_3DS SNX_BUILD_VITA SNX_BUILD_AGB SNX_BUILD_GNUABI)
    set(${option} OFF CACHE BOOL "")
endforeach()
add_subdirectory("${SHUTTLE_SCARLET}" scarlet EXCLUDE_FROM_ALL)

add_executable(test_game_module test_game_module.c)
target_include_directories(test_game_module PRIVATE "${SHUTTLE_SCARLET}/src")
target_link_libraries(test_game_module PRIVATE scarletnx-recompiler)

add_executable(ShuttleNative ${SHUTTLE_OBJECTS})
set_target_properties(ShuttleNative PROPERTIES LINKER_LANGUAGE CXX RUNTIME_OUTPUT_DIRECTORY "${SHUTTLE_OUTPUT}")
target_link_libraries(ShuttleNative PRIVATE scarletnx-recompiler snx_yyjson "${SHUTTLE_CRYPTO}" z objc resolv sqlite3)
foreach(framework IN LISTS SHUTTLE_FRAMEWORKS)
    target_link_libraries(ShuttleNative PRIVATE "-framework ${framework}")
endforeach()
target_link_options(ShuttleNative PRIVATE "-Wl,-rpath,@executable_path/../Frameworks" "-Wl,-U,_husk_native_loaded_apk")
