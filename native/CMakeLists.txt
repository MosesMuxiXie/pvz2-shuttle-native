cmake_minimum_required(VERSION 3.24)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION" SHUTTLE_VERSION LIMIT_COUNT 1)
project(PvZ2SHUTTLE VERSION "${SHUTTLE_VERSION}" LANGUAGES CXX)

include(CTest)
include(FetchContent)
option(PVZ_ENABLE_DESKTOP "Build the SDL desktop launcher" OFF)

# Project sources are UTF-8: tests and diagnostics carry Chinese fixture and message text.
# MSVC otherwise reads them with the host code page, which on a 936 machine reported C4819
# while parsing catalog.cpp. The option is set here so targets defined below inherit it when
# they are created; the two markers around FetchContent keep third-party trees out of it.
if(MSVC)
    add_compile_options(/utf-8)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-finput-charset=UTF-8)
endif()

FetchContent_Declare(nlohmann_json
    URL https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.12.0
    URL_HASH SHA256=4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187)
FetchContent_MakeAvailable(nlohmann_json)

add_library(shuttle_catalog STATIC src/catalog.cpp
    src/module_contracts.cpp src/battle.cpp src/replay.cpp src/save.cpp src/rton.cpp
    src/app_paths.cpp)
if(WIN32)
    # Restart manager answers "who holds this file" for the save diagnostics.
    target_link_libraries(shuttle_catalog PUBLIC Rstrtmgr)
endif()
target_compile_features(shuttle_catalog PUBLIC cxx_std_20)
target_include_directories(shuttle_catalog PUBLIC src)
target_link_libraries(shuttle_catalog PUBLIC nlohmann_json::nlohmann_json)

add_executable(PvZ2SHUTTLE src/main.cpp)
target_link_libraries(PvZ2SHUTTLE PRIVATE shuttle_catalog)
if(MINGW)
    target_link_options(PvZ2SHUTTLE PRIVATE -municode)
endif()

if(PVZ_ENABLE_DESKTOP)
    enable_language(C)
    set(BUILD_SHARED_LIBS OFF)
    set(SDL_SHARED OFF)
    set(SDL_STATIC ON)
    set(SDL_TEST_LIBRARY OFF)
    set(SDLIMAGE_AVIF OFF)
    set(SDLIMAGE_TIF OFF)
    set(SDLIMAGE_WEBP OFF)
    set(SDLIMAGE_JPG_SAVE OFF)
    set(SDLIMAGE_PNG_SAVE OFF)
    # Dependencies keep their own flags: clear the directory default for their subtree only.
    set_property(DIRECTORY PROPERTY COMPILE_OPTIONS "")
    FetchContent_Declare(SDL3
        URL https://codeload.github.com/libsdl-org/SDL/tar.gz/refs/tags/release-3.2.28
        URL_HASH SHA256=5c908f07a93087037d3319bc5d820ba8df14ac98bdbdf24af9084ef460ce01b1)
    FetchContent_Declare(SDL3_image
        URL https://codeload.github.com/libsdl-org/SDL_image/tar.gz/refs/tags/release-3.2.4
        URL_HASH SHA256=6a2f263e69d5cf0f218615e061f0d6cc1ae708e847ffe5372af98d5dd96bd037)
    FetchContent_MakeAvailable(SDL3 SDL3_image)
    if(MSVC)
        add_compile_options(/utf-8)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        add_compile_options(-finput-charset=UTF-8)
    endif()
    target_sources(PvZ2SHUTTLE PRIVATE src/launcher.cpp src/battle_screen.cpp)
    target_compile_definitions(PvZ2SHUTTLE PRIVATE PVZ_ENABLE_DESKTOP)
    target_link_libraries(PvZ2SHUTTLE PRIVATE SDL3::SDL3 SDL3_image::SDL3_image)
endif()

if(WIN32 AND PVZ_ENABLE_DESKTOP)
    # A shortcut passes no arguments and no working directory, so the installed
    # layout keeps content beside the executable and stages the runtime it needs.
    # The runtime goes beside the executable, not into bin/, because the shortcut
    # starts the exe from the install root where `content/` lives.
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
    include(InstallRequiredSystemLibraries)
    install(TARGETS PvZ2SHUTTLE RUNTIME DESTINATION .)
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../content" DESTINATION .)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE" "${CMAKE_CURRENT_SOURCE_DIR}/../NOTICE.md"
        DESTINATION .)
    install(FILES "${sdl3_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses RENAME SDL3.txt)
    install(FILES "${sdl3_image_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses RENAME SDL3_image.txt)
    install(FILES "${nlohmann_json_SOURCE_DIR}/LICENSE.MIT" DESTINATION licenses RENAME nlohmann_json.txt)

endif()

if(APPLE AND PVZ_ENABLE_DESKTOP)
    set_target_properties(PvZ2SHUTTLE PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.mosesmuxixie.pvz2-shuttle-pc"
        MACOSX_BUNDLE_BUNDLE_NAME "PvZ 2 SHUTTLE"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
    install(TARGETS PvZ2SHUTTLE BUNDLE DESTINATION .)
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../content" DESTINATION PvZ2SHUTTLE.app/Contents/Resources)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE" "${CMAKE_CURRENT_SOURCE_DIR}/../NOTICE.md"
        DESTINATION PvZ2SHUTTLE.app/Contents/Resources)
    set(bundle_licenses PvZ2SHUTTLE.app/Contents/Resources/licenses)
    install(FILES "${sdl3_SOURCE_DIR}/LICENSE.txt" DESTINATION "${bundle_licenses}" RENAME SDL3.txt)
    install(FILES "${sdl3_image_SOURCE_DIR}/LICENSE.txt" DESTINATION "${bundle_licenses}" RENAME SDL3_image.txt)
    install(FILES "${nlohmann_json_SOURCE_DIR}/LICENSE.MIT" DESTINATION "${bundle_licenses}" RENAME nlohmann_json.txt)
    set(CPACK_GENERATOR DragNDrop)
    set(CPACK_PACKAGE_FILE_NAME "PvZ2SHUTTLE-${PROJECT_VERSION}-macOS-dev")
    set(CPACK_DMG_VOLUME_NAME "PvZ 2 SHUTTLE")
    include(CPack)
endif()

if(BUILD_TESTING)
    add_executable(rton_test tests/rton_test.cpp)
    target_link_libraries(rton_test PRIVATE shuttle_catalog)
    add_test(NAME rton_binary_semantics COMMAND rton_test)
    add_executable(rton_budget_test tests/rton_budget_test.cpp)
    target_link_libraries(rton_budget_test PRIVATE shuttle_catalog)
    add_test(NAME rton_expansion_budget COMMAND rton_budget_test)
    add_executable(android_save_fixture tests/android_save_fixture.cpp)
    target_compile_features(android_save_fixture PRIVATE cxx_std_20)
    add_test(NAME android_save_format_audit COMMAND "${CMAKE_COMMAND}"
        "-DPROGRAM=$<TARGET_FILE:PvZ2SHUTTLE>"
        "-DWRITER=$<TARGET_FILE:android_save_fixture>"
        "-DFIXTURE_DIR=${CMAKE_CURRENT_BINARY_DIR}/android save audit fixtures"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/android_save_audit.cmake")
    add_executable(plantfood_test tests/plantfood_test.cpp)
    target_link_libraries(plantfood_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(plantfood_test PRIVATE -municode)
    endif()
    add_test(NAME starter_plantfood COMMAND plantfood_test "${CMAKE_CURRENT_SOURCE_DIR}/../content")
    add_executable(parity_test tests/parity_test.cpp)
    target_link_libraries(parity_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(parity_test PRIVATE -municode)
    endif()
    add_test(NAME battle_parity COMMAND parity_test "${CMAKE_CURRENT_SOURCE_DIR}/../content")
    find_package(Threads REQUIRED)
    add_executable(first_battle_test tests/first_battle_test.cpp)
    target_link_libraries(first_battle_test PRIVATE shuttle_catalog Threads::Threads)
    if(MINGW)
        target_link_options(first_battle_test PRIVATE -municode)
    endif()
    add_executable(progress_test tests/progress_test.cpp)
    target_link_libraries(progress_test PRIVATE shuttle_catalog Threads::Threads)
    if(MINGW)
        target_link_options(progress_test PRIVATE -municode)
    endif()
    add_executable(targeting_test tests/targeting_test.cpp)
    target_link_libraries(targeting_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(targeting_test PRIVATE -municode)
    endif()
    add_test(NAME targeting COMMAND targeting_test "${CMAKE_CURRENT_SOURCE_DIR}/../content")

    add_executable(app_paths_test tests/app_paths_test.cpp)
    target_link_libraries(app_paths_test PRIVATE shuttle_catalog)
    if(MSVC)
        # The cases use Chinese directory names, so the source must be read as UTF-8
        # rather than the machine's ANSI code page.
        target_compile_options(app_paths_test PRIVATE /utf-8)
    endif()
    if(MINGW)
        target_link_options(app_paths_test PRIVATE -municode)
    endif()
    add_test(NAME default_content_lookup COMMAND app_paths_test
        "${CMAKE_CURRENT_BINARY_DIR}/path fixtures")

    add_executable(battle_input_test tests/battle_input_test.cpp)
target_link_libraries(battle_input_test PRIVATE shuttle_catalog)
add_executable(mode_objective_test tests/mode_objective_test.cpp)
    target_link_libraries(mode_objective_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(mode_objective_test PRIVATE -municode)
    endif()
    add_test(NAME mode_objectives COMMAND mode_objective_test
        "${CMAKE_CURRENT_SOURCE_DIR}/../content")
add_test(NAME battle_input COMMAND battle_input_test "${CMAKE_CURRENT_SOURCE_DIR}/../content")

    add_test(NAME level_progress COMMAND progress_test
        "${CMAKE_CURRENT_SOURCE_DIR}/../content" "${CMAKE_CURRENT_BINARY_DIR}/progress fixtures")

    add_test(NAME first_battle COMMAND first_battle_test
        "${CMAKE_CURRENT_SOURCE_DIR}/../content" "${CMAKE_CURRENT_BINARY_DIR}/battle fixtures")
    set_tests_properties(first_battle PROPERTIES FIXTURES_SETUP battle_replays)
    add_test(NAME recorded_battle_replay COMMAND "${CMAKE_COMMAND}"
        "-DPROGRAM=$<TARGET_FILE:PvZ2SHUTTLE>"
        "-DCONTENT=${CMAKE_CURRENT_SOURCE_DIR}/../content"
        "-DREPLAYS=${CMAKE_CURRENT_BINARY_DIR}/battle fixtures/replays"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/recorded_replay.cmake")
    set_tests_properties(recorded_battle_replay PROPERTIES FIXTURES_REQUIRED battle_replays)
    add_test(NAME first_battle_replay COMMAND "${CMAKE_COMMAND}"
        "-DPROGRAM=$<TARGET_FILE:PvZ2SHUTTLE>"
        "-DCONTENT=${CMAKE_CURRENT_SOURCE_DIR}/../content"
        "-DSCENARIO=${CMAKE_CURRENT_SOURCE_DIR}/tests/first_replay.json"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/first_replay.cmake")
    add_test(NAME rail_battle_replay COMMAND "${CMAKE_COMMAND}"
        "-DPROGRAM=$<TARGET_FILE:PvZ2SHUTTLE>"
        "-DCONTENT=${CMAKE_CURRENT_SOURCE_DIR}/../content"
        "-DSCENARIO=${CMAKE_CURRENT_SOURCE_DIR}/tests/rail_replay.json"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/rail_replay.cmake")

    add_executable(catalog_test tests/catalog_test.cpp)
    target_link_libraries(catalog_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(catalog_test PRIVATE -municode)
    endif()
    set(catalog_fixtures "${CMAKE_CURRENT_BINARY_DIR}/catalog fixtures 🌻")
    add_test(NAME catalog COMMAND catalog_test
        "${CMAKE_CURRENT_SOURCE_DIR}/../content"
        "${catalog_fixtures}")
    set_tests_properties(catalog PROPERTIES FIXTURES_SETUP catalog_fixture)
    add_test(NAME catalog_cli_unicode COMMAND PvZ2SHUTTLE --audit-content-fixture "${catalog_fixtures}/关卡")
    set_tests_properties(catalog_cli_unicode PROPERTIES FIXTURES_REQUIRED catalog_fixture)

    add_executable(content_trust_test tests/content_trust_test.cpp)
    target_link_libraries(content_trust_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(content_trust_test PRIVATE -municode)
    endif()
    add_test(NAME content_trust
             COMMAND content_trust_test "${CMAKE_CURRENT_SOURCE_DIR}/../content"
                     "${CMAKE_CURRENT_BINARY_DIR}/content trust fixtures")

    add_executable(level_support_test tests/level_support_test.cpp)
    target_link_libraries(level_support_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(level_support_test PRIVATE -municode)
    endif()
    add_test(NAME level_support COMMAND level_support_test "${CMAKE_CURRENT_SOURCE_DIR}/../content")

    add_executable(original_sample_test tests/original_sample_test.cpp)
target_link_libraries(original_sample_test PRIVATE shuttle_catalog)
add_executable(start_contract_test tests/start_contract_test.cpp)
    target_link_libraries(start_contract_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(start_contract_test PRIVATE -municode)
    endif()
    add_test(NAME original_sample COMMAND original_sample_test "${CMAKE_CURRENT_SOURCE_DIR}/../content")

add_executable(original_settlement_test tests/original_settlement_test.cpp)
target_link_libraries(original_settlement_test PRIVATE shuttle_catalog)
if(MINGW)
    target_link_options(original_settlement_test PRIVATE -municode)
endif()
add_test(NAME original_settlement
         COMMAND original_settlement_test "${CMAKE_CURRENT_SOURCE_DIR}/../content"
                 "${CMAKE_CURRENT_BINARY_DIR}/settlement fixtures")
add_test(NAME start_contract COMMAND start_contract_test "${CMAKE_CURRENT_SOURCE_DIR}/../content")

    add_executable(requirement_trust_test tests/requirement_trust_test.cpp)
    target_link_libraries(requirement_trust_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(requirement_trust_test PRIVATE -municode)
    endif()
    add_test(NAME requirement_trust COMMAND requirement_trust_test "${CMAKE_CURRENT_SOURCE_DIR}/../content"
        "${CMAKE_CURRENT_BINARY_DIR}/requirement trust fixtures")

    add_executable(attack_lifecycle_test tests/attack_lifecycle_test.cpp)
    target_link_libraries(attack_lifecycle_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(attack_lifecycle_test PRIVATE -municode)
    endif()
    add_test(NAME attack_lifecycle COMMAND attack_lifecycle_test "${CMAKE_CURRENT_SOURCE_DIR}/../content" volley)
    add_test(NAME row_attack_bounds COMMAND attack_lifecycle_test "${CMAKE_CURRENT_SOURCE_DIR}/../content" bounds)

    add_executable(thread_start_test tests/thread_start_test.cpp)
target_link_libraries(thread_start_test PRIVATE shuttle_catalog Threads::Threads)
add_test(NAME thread_start COMMAND thread_start_test)

add_executable(module_contracts_test tests/module_contracts_test.cpp)
target_link_libraries(module_contracts_test PRIVATE shuttle_catalog)
if(MINGW)
    target_link_options(module_contracts_test PRIVATE -municode)
endif()
add_test(NAME module_contracts COMMAND module_contracts_test "${CMAKE_CURRENT_SOURCE_DIR}/../content" "${CMAKE_CURRENT_BINARY_DIR}/contract fixtures")

add_executable(entrypoints_test tests/entrypoints_test.cpp)
target_link_libraries(entrypoints_test PRIVATE shuttle_catalog)
if(MINGW)
    target_link_options(entrypoints_test PRIVATE -municode)
endif()
add_test(NAME level_entrypoints COMMAND entrypoints_test "${CMAKE_CURRENT_SOURCE_DIR}/../content")
add_executable(entrypoint_trust_test tests/entrypoint_trust_test.cpp)
target_link_libraries(entrypoint_trust_test PRIVATE shuttle_catalog)
if(MINGW)
    target_link_options(entrypoint_trust_test PRIVATE -municode)
endif()
add_test(NAME entrypoint_trust COMMAND entrypoint_trust_test
    "${CMAKE_CURRENT_SOURCE_DIR}/../content"
    "${CMAKE_CURRENT_BINARY_DIR}/entrypoint fixtures")

add_executable(save_failure_test tests/save_failure_test.cpp)
    target_link_libraries(save_failure_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(save_failure_test PRIVATE -municode)
    endif()
    add_test(NAME save_failure_diagnostics COMMAND save_failure_test "${CMAKE_CURRENT_BINARY_DIR}/save failure fixtures")

    add_executable(save_process_writer tests/save_process_writer.cpp)
    target_link_libraries(save_process_writer PRIVATE shuttle_catalog)
    add_executable(save_process_test tests/save_process_test.cpp)
    target_link_libraries(save_process_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(save_process_writer PRIVATE -municode)
        target_link_options(save_process_test PRIVATE -municode)
    endif()
    add_test(NAME save_process_transaction COMMAND save_process_test
        "${CMAKE_CURRENT_BINARY_DIR}/save process fixtures"
        "$<TARGET_FILE:save_process_writer>")

    add_executable(rail_layout_test tests/rail_layout_test.cpp)
    target_link_libraries(rail_layout_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(rail_layout_test PRIVATE -municode)
    endif()
    add_test(NAME authored_rail_layout COMMAND rail_layout_test "${CMAKE_CURRENT_SOURCE_DIR}/../content")

    add_executable(behavior_test tests/behavior_test.cpp)
    target_link_libraries(behavior_test PRIVATE shuttle_catalog)
    if(MINGW)
        target_link_options(behavior_test PRIVATE -municode)
    endif()
    add_test(NAME seed_behaviors COMMAND behavior_test "${CMAKE_CURRENT_SOURCE_DIR}/../content")

    add_executable(artifact_test tests/artifact_test.cpp)
    target_link_libraries(artifact_test PRIVATE shuttle_catalog nlohmann_json::nlohmann_json)
    if(MINGW)
        target_link_options(artifact_test PRIVATE -municode)
    endif()
    add_test(NAME artifacts COMMAND artifact_test "${CMAKE_CURRENT_SOURCE_DIR}/../content"
                                                 "${CMAKE_CURRENT_BINARY_DIR}/artifact fixtures")

    if(PVZ_ENABLE_DESKTOP)
        add_test(NAME first_battle_frame COMMAND PvZ2SHUTTLE --play-first-smoke "${CMAKE_CURRENT_SOURCE_DIR}/../content")
        set_tests_properties(first_battle_frame PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
        add_test(NAME rail_level_frame
            COMMAND PvZ2SHUTTLE --play-level-smoke "${CMAKE_CURRENT_SOURCE_DIR}/../content" cowboy_6)
        set_tests_properties(rail_level_frame PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
        add_test(NAME boss_level_frame
            COMMAND PvZ2SHUTTLE --play-level-smoke "${CMAKE_CURRENT_SOURCE_DIR}/../content" beach_19)
        set_tests_properties(boss_level_frame PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
        # §4: the level the build designs itself has to reach the same desktop entry
        # as an imported one - real window path, real card row, real first frame.
        add_test(NAME original_level_frame
            COMMAND PvZ2SHUTTLE --play-level-smoke "${CMAKE_CURRENT_SOURCE_DIR}/../content"
                    original_yard_1)
        set_tests_properties(original_level_frame PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
        add_test(NAME install_staging COMMAND "${CMAKE_COMMAND}"
        "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
        "-DCONFIG=$<CONFIG>"
        "-DEXE=$<TARGET_FILE:PvZ2SHUTTLE>"
        "-DSTAGE=${CMAKE_CURRENT_BINARY_DIR}/install staging"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/install_staging.cmake")
    add_test(NAME default_launch COMMAND "${CMAKE_COMMAND}"
        "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
        "-DCONFIG=$<CONFIG>"
        "-DSTAGE=${CMAKE_CURRENT_BINARY_DIR}/default launch package"
        "-DRUN_DIR=${CMAKE_CURRENT_BINARY_DIR}/default launch run"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/default_launch.cmake")

    add_test(NAME plant_render_smoke COMMAND "${CMAKE_COMMAND}"
            -DPROGRAM=$<TARGET_FILE:PvZ2SHUTTLE>
            -DCONTENT=${CMAKE_CURRENT_SOURCE_DIR}/../content
            -DFRAME=${CMAKE_CURRENT_BINARY_DIR}/plant-palette.bmp
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/plant_render_smoke.cmake")
add_test(NAME reward_card_input COMMAND ${CMAKE_COMMAND} -E env SDL_VIDEODRIVER=dummy
    $<TARGET_FILE:PvZ2SHUTTLE> --reward-smoke "${CMAKE_CURRENT_SOURCE_DIR}/../content")
        set(launcher_assets "${CMAKE_CURRENT_BINARY_DIR}/launcher fixture")
        file(MAKE_DIRECTORY "${launcher_assets}/ui")
        configure_file(tests/launcher.png "${launcher_assets}/ui/launcher.png" COPYONLY)
        add_test(NAME launcher_frame COMMAND PvZ2SHUTTLE --launcher-smoke "${launcher_assets}")
        set_tests_properties(launcher_frame PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
        add_test(NAME launcher_missing_art
            COMMAND "${CMAKE_COMMAND}"
                "-DPROGRAM=$<TARGET_FILE:PvZ2SHUTTLE>"
                "-DASSET_ROOT=${CMAKE_CURRENT_BINARY_DIR}/missing assets"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/launcher_missing.cmake")
    endif()
endif()
