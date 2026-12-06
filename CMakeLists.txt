cmake_minimum_required(VERSION 3.20)

project(do_we_stay_mute VERSION 0.1.0 LANGUAGES CXX)

find_package(Qt6 6.7 COMPONENTS Core Sql Widgets Concurrent REQUIRED)

include(CTest)

add_library(dwsm_core STATIC
    core/src/audio/wav_info.cpp
    core/src/audio/wav_levels.cpp
    core/src/audio/mono_clip.cpp
    core/src/audio/resample.cpp
    core/src/audio/ab_playback.cpp
    core/src/matching/aligned_score.cpp
    core/src/matching/relative_latency.cpp
    core/src/matching/reference_score.cpp
    core/src/matching/candidate_quality.cpp
    core/src/optimizer/bounded_search.cpp
    core/src/optimizer/staged_search.cpp
    core/src/optimizer/chain_search.cpp
    core/src/preset/tone_preset.cpp
    core/src/version.cpp
)
target_include_directories(dwsm_core PUBLIC core/include)
target_compile_features(dwsm_core PUBLIC cxx_std_20)

add_library(dwsm_preset_json STATIC services/preset_json/preset_json.cpp
                                    services/preset_json/preset_diff.cpp)
target_include_directories(dwsm_preset_json PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(dwsm_preset_json PUBLIC cxx_std_20)
target_link_libraries(dwsm_preset_json PUBLIC dwsm_core Qt6::Core)

add_library(dwsm_library STATIC services/library/tone_library.cpp
                                services/library/project_archive.cpp)
target_include_directories(dwsm_library PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(dwsm_library PUBLIC cxx_std_20)
target_link_libraries(dwsm_library PUBLIC dwsm_preset_json Qt6::Sql)

add_library(dwsm_session STATIC services/session/search_checkpoint.cpp
                                services/session/diagnostic_log.cpp
                                services/session/checkpointed_search.cpp)
target_include_directories(dwsm_session PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(dwsm_session PUBLIC cxx_std_20)
target_link_libraries(dwsm_session PUBLIC dwsm_preset_json Qt6::Core)

if(WIN32)
    add_executable(dwsm_desktop app/desktop/main.cpp app/desktop/library_page.cpp
                                app/desktop/device_page.cpp app/desktop/audio_import_page.cpp
                                app/desktop/tone_editor_page.cpp app/desktop/compare_page.cpp
                                app/desktop/setlist_dialog.cpp app/desktop/audio_sources_dialog.cpp
                                app/desktop/project_dialog.cpp)
    target_compile_features(dwsm_desktop PRIVATE cxx_std_20)
    target_include_directories(dwsm_desktop PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(dwsm_desktop PRIVATE Qt6::Widgets Qt6::Concurrent dwsm_library dwsm_session winmm)
endif()

if(MSVC)
    target_compile_options(dwsm_core PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(dwsm_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(dwsm_info tools/cli/dwsm_info.cpp)
target_link_libraries(dwsm_info PRIVATE dwsm_core)

add_executable(wav_probe tools/cli/wav_probe.cpp)
target_link_libraries(wav_probe PRIVATE dwsm_core)

add_executable(wav_levels tools/cli/wav_levels.cpp)
target_link_libraries(wav_levels PRIVATE dwsm_core)

add_executable(aligned_score tools/cli/aligned_score.cpp)
target_link_libraries(aligned_score PRIVATE dwsm_core)

add_executable(relative_latency tools/cli/relative_latency.cpp)
target_link_libraries(relative_latency PRIVATE dwsm_core)

add_executable(reference_score tools/cli/reference_score.cpp)
target_link_libraries(reference_score PRIVATE dwsm_core)

if(WIN32)
    add_executable(library_cli tools/cli/library_cli.cpp)
    target_compile_features(library_cli PRIVATE cxx_std_20)
    target_link_libraries(library_cli PRIVATE dwsm_library)
    add_executable(preset_json tools/cli/preset_json.cpp)
    target_compile_features(preset_json PRIVATE cxx_std_20)
    target_link_libraries(preset_json PRIVATE dwsm_preset_json)
    add_executable(wav_split tools/cli/wav_split.cpp)
    target_compile_features(wav_split PRIVATE cxx_std_20)
    target_link_libraries(wav_split PRIVATE dwsm_core)
    add_executable(device_probe tools/cli/device_probe.cpp)
    target_compile_features(device_probe PRIVATE cxx_std_20)
    target_link_libraries(device_probe PRIVATE winmm)
    add_executable(midi_capture tools/cli/midi_capture.cpp)
    target_compile_features(midi_capture PRIVATE cxx_std_20)
    target_link_libraries(midi_capture PRIVATE winmm)
    add_executable(audio_probe tools/cli/audio_probe.cpp)
    target_compile_features(audio_probe PRIVATE cxx_std_20)
    target_link_libraries(audio_probe PRIVATE winmm)
    add_executable(audio_capture tools/cli/audio_capture.cpp)
    target_compile_features(audio_capture PRIVATE cxx_std_20)
    target_link_libraries(audio_capture PRIVATE winmm)
    add_executable(reamp_probe tools/cli/reamp_probe.cpp)
    target_compile_features(reamp_probe PRIVATE cxx_std_20)
    target_link_libraries(reamp_probe PRIVATE dwsm_core winmm ole32 uuid)
    if(MSVC)
        target_compile_options(device_probe PRIVATE /W4 /permissive- /Zc:__cplusplus)
        target_compile_options(midi_capture PRIVATE /W4 /permissive- /Zc:__cplusplus)
        target_compile_options(audio_probe PRIVATE /W4 /permissive- /Zc:__cplusplus)
        target_compile_options(audio_capture PRIVATE /W4 /permissive- /Zc:__cplusplus)
        target_compile_options(reamp_probe PRIVATE /W4 /permissive- /Zc:__cplusplus)
        target_compile_options(wav_split PRIVATE /W4 /permissive- /Zc:__cplusplus)
        target_compile_options(preset_json PRIVATE /W4 /permissive- /Zc:__cplusplus)
        target_compile_options(library_cli PRIVATE /W4 /permissive- /Zc:__cplusplus)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(wav_info_tests tests/wav_info_tests.cpp)
    target_link_libraries(wav_info_tests PRIVATE dwsm_core)
    add_test(NAME wav_info_tests COMMAND wav_info_tests)
    add_executable(wav_levels_tests tests/wav_levels_tests.cpp)
    target_link_libraries(wav_levels_tests PRIVATE dwsm_core)
    add_test(NAME wav_levels_tests COMMAND wav_levels_tests)
    add_executable(aligned_score_tests tests/aligned_score_tests.cpp)
    target_link_libraries(aligned_score_tests PRIVATE dwsm_core)
    add_test(NAME aligned_score_tests COMMAND aligned_score_tests)
    add_executable(resample_tests tests/resample_tests.cpp)
    target_link_libraries(resample_tests PRIVATE dwsm_core)
    add_test(NAME resample_tests COMMAND resample_tests)
    add_executable(relative_latency_tests tests/relative_latency_tests.cpp)
    target_link_libraries(relative_latency_tests PRIVATE dwsm_core)
    add_test(NAME relative_latency_tests COMMAND relative_latency_tests)
    add_executable(reference_score_tests tests/reference_score_tests.cpp)
    target_link_libraries(reference_score_tests PRIVATE dwsm_core)
    add_test(NAME reference_score_tests COMMAND reference_score_tests)
    add_executable(candidate_quality_tests tests/candidate_quality_tests.cpp)
    target_link_libraries(candidate_quality_tests PRIVATE dwsm_core)
    add_test(NAME candidate_quality_tests COMMAND candidate_quality_tests)
    add_executable(bounded_search_tests tests/bounded_search_tests.cpp)
    target_link_libraries(bounded_search_tests PRIVATE dwsm_core)
    add_test(NAME bounded_search_tests COMMAND bounded_search_tests)
    add_executable(staged_search_tests tests/staged_search_tests.cpp)
    target_link_libraries(staged_search_tests PRIVATE dwsm_core)
    add_test(NAME staged_search_tests COMMAND staged_search_tests)
    add_executable(chain_search_tests tests/chain_search_tests.cpp)
    target_link_libraries(chain_search_tests PRIVATE dwsm_core)
    add_test(NAME chain_search_tests COMMAND chain_search_tests)
    add_executable(search_checkpoint_tests tests/search_checkpoint_tests.cpp)
    target_link_libraries(search_checkpoint_tests PRIVATE dwsm_session)
    add_test(NAME search_checkpoint_tests COMMAND search_checkpoint_tests)
    add_executable(checkpointed_search_tests tests/checkpointed_search_tests.cpp)
    target_link_libraries(checkpointed_search_tests PRIVATE dwsm_session)
    add_test(NAME checkpointed_search_tests COMMAND checkpointed_search_tests)
    add_executable(diagnostic_log_tests tests/diagnostic_log_tests.cpp)
    target_link_libraries(diagnostic_log_tests PRIVATE dwsm_session)
    add_test(NAME diagnostic_log_tests COMMAND diagnostic_log_tests)
    add_executable(ab_playback_tests tests/ab_playback_tests.cpp)
    target_link_libraries(ab_playback_tests PRIVATE dwsm_core)
    add_test(NAME ab_playback_tests COMMAND ab_playback_tests)
    add_executable(tone_preset_tests tests/tone_preset_tests.cpp)
    target_link_libraries(tone_preset_tests PRIVATE dwsm_core)
    add_test(NAME tone_preset_tests COMMAND tone_preset_tests)
    add_executable(preset_json_tests tests/preset_json_tests.cpp)
    target_link_libraries(preset_json_tests PRIVATE dwsm_preset_json)
    add_test(NAME preset_json_tests COMMAND preset_json_tests)
    add_executable(tone_library_tests tests/tone_library_tests.cpp)
    target_link_libraries(tone_library_tests PRIVATE dwsm_library)
    add_test(NAME tone_library_tests COMMAND tone_library_tests)
    add_test(NAME cli_version COMMAND dwsm_info --version)
    set_tests_properties(cli_version PROPERTIES PASS_REGULAR_EXPRESSION "do we stay mute 0\\.1\\.0")
    if(WIN32)
        add_test(NAME desktop_accessibility_audit COMMAND dwsm_desktop
                 --library ${CMAKE_CURRENT_BINARY_DIR}/accessibility-audit.sqlite
                 --accessibility-audit)
        add_test(NAME device_probe_help COMMAND device_probe --help)
        set_tests_properties(device_probe_help PROPERTIES PASS_REGULAR_EXPRESSION "read-only")
        add_test(NAME midi_capture_help COMMAND midi_capture --help)
        set_tests_properties(midi_capture_help PROPERTIES PASS_REGULAR_EXPRESSION "receive-only")
        add_test(NAME audio_probe_help COMMAND audio_probe --help)
        set_tests_properties(audio_probe_help PROPERTIES PASS_REGULAR_EXPRESSION "read-only")
        add_test(NAME audio_capture_help COMMAND audio_capture --help)
        set_tests_properties(audio_capture_help PROPERTIES PASS_REGULAR_EXPRESSION "Ampero One")
        add_test(NAME reamp_probe_help COMMAND reamp_probe --help)
        set_tests_properties(reamp_probe_help PROPERTIES PASS_REGULAR_EXPRESSION "Ampero USB output")
        add_test(NAME wav_split_help COMMAND wav_split --help)
        set_tests_properties(wav_split_help PROPERTIES PASS_REGULAR_EXPRESSION "stereo PCM16")
        add_test(NAME preset_json_help COMMAND preset_json --help)
        set_tests_properties(preset_json_help PROPERTIES PASS_REGULAR_EXPRESSION "schema v1")
        add_test(NAME library_cli_help COMMAND library_cli --help)
        set_tests_properties(library_cli_help PROPERTIES PASS_REGULAR_EXPRESSION "Local SQLite")
    endif()
endif()
