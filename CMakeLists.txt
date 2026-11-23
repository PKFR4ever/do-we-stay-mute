cmake_minimum_required(VERSION 3.20)

project(do_we_stay_mute VERSION 0.1.0 LANGUAGES CXX)

include(CTest)

add_library(dwsm_core STATIC
    core/src/audio/wav_info.cpp
    core/src/version.cpp
)
target_include_directories(dwsm_core PUBLIC core/include)
target_compile_features(dwsm_core PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(dwsm_core PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(dwsm_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(dwsm_info tools/cli/dwsm_info.cpp)
target_link_libraries(dwsm_info PRIVATE dwsm_core)

add_executable(wav_probe tools/cli/wav_probe.cpp)
target_link_libraries(wav_probe PRIVATE dwsm_core)

if(WIN32)
    add_executable(device_probe tools/cli/device_probe.cpp)
    target_compile_features(device_probe PRIVATE cxx_std_20)
    target_link_libraries(device_probe PRIVATE winmm)
    add_executable(midi_capture tools/cli/midi_capture.cpp)
    target_compile_features(midi_capture PRIVATE cxx_std_20)
    target_link_libraries(midi_capture PRIVATE winmm)
    add_executable(audio_probe tools/cli/audio_probe.cpp)
    target_compile_features(audio_probe PRIVATE cxx_std_20)
    target_link_libraries(audio_probe PRIVATE winmm)
    if(MSVC)
        target_compile_options(device_probe PRIVATE /W4 /permissive- /Zc:__cplusplus)
        target_compile_options(midi_capture PRIVATE /W4 /permissive- /Zc:__cplusplus)
        target_compile_options(audio_probe PRIVATE /W4 /permissive- /Zc:__cplusplus)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(wav_info_tests tests/wav_info_tests.cpp)
    target_link_libraries(wav_info_tests PRIVATE dwsm_core)
    add_test(NAME wav_info_tests COMMAND wav_info_tests)
    add_test(NAME cli_version COMMAND dwsm_info --version)
    set_tests_properties(cli_version PROPERTIES PASS_REGULAR_EXPRESSION "do we stay mute 0\\.1\\.0")
    if(WIN32)
        add_test(NAME device_probe_help COMMAND device_probe --help)
        set_tests_properties(device_probe_help PROPERTIES PASS_REGULAR_EXPRESSION "read-only")
        add_test(NAME midi_capture_help COMMAND midi_capture --help)
        set_tests_properties(midi_capture_help PROPERTIES PASS_REGULAR_EXPRESSION "receive-only")
        add_test(NAME audio_probe_help COMMAND audio_probe --help)
        set_tests_properties(audio_probe_help PROPERTIES PASS_REGULAR_EXPRESSION "read-only")
    endif()
endif()
