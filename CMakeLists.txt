cmake_minimum_required(VERSION 3.20)

project(do_we_stay_mute VERSION 0.1.0 LANGUAGES CXX)

include(CTest)

add_library(dwsm_core STATIC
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

if(BUILD_TESTING)
    add_test(NAME cli_version COMMAND dwsm_info --version)
    set_tests_properties(cli_version PROPERTIES PASS_REGULAR_EXPRESSION "do we stay mute 0\\.1\\.0")
endif()
