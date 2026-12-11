cmake_minimum_required(VERSION 3.20)
project(DynamicPlayerHeadsCore LANGUAGES CXX)

enable_testing()

add_library(dph_core INTERFACE)
target_include_directories(dph_core INTERFACE \${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(dph_core INTERFACE cxx_std_17)

add_executable(dph_core_tests tests/test_core.cpp)
target_link_libraries(dph_core_tests PRIVATE dph_core)

if(MSVC)
    target_compile_options(dph_core_tests PRIVATE /W4 /permissive-)
else()
    target_compile_options(dph_core_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

add_test(NAME dph_core_tests COMMAND dph_core_tests)
