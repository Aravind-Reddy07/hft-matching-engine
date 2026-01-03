cmake_minimum_required(VERSION 3.16)
project(hft_matching_engine VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Build type configuration
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Compiler flags
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -DDEBUG -fsanitize=address,undefined")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native -DNDEBUG")

# Warning flags
add_compile_options(-Wall -Wextra -Wpedantic -Werror)

# Include directories
include_directories(${CMAKE_SOURCE_DIR}/include)

# ============================================================================
# Core Library
# ============================================================================
add_library(matching_engine_lib STATIC
    src/book/order_pool.cpp
    src/book/order_book.cpp
    src/engine/matching_engine.cpp
    src/io/csv_reader.cpp
    src/io/trade_log.cpp
)

target_include_directories(matching_engine_lib PUBLIC
    ${CMAKE_SOURCE_DIR}/include
)

# ============================================================================
# Main Executable
# ============================================================================
add_executable(matching_engine src/main.cpp)
target_link_libraries(matching_engine PRIVATE matching_engine_lib)

# ============================================================================
# Testing with GoogleTest
# ============================================================================
include(FetchContent)
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)
# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()

add_executable(test_order_book tests/test_order_book.cpp)
target_link_libraries(test_order_book PRIVATE matching_engine_lib GTest::gtest_main)

add_executable(test_matching_engine tests/test_matching_engine.cpp)
target_link_libraries(test_matching_engine PRIVATE matching_engine_lib GTest::gtest_main)

add_executable(test_invariants tests/test_invariants.cpp)
target_link_libraries(test_invariants PRIVATE matching_engine_lib GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(test_order_book)
gtest_discover_tests(test_matching_engine)
gtest_discover_tests(test_invariants)

# ============================================================================
# Benchmarks
# ============================================================================
FetchContent_Declare(
    googlebenchmark
    URL https://github.com/google/benchmark/archive/refs/tags/v1.8.3.zip
)
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googlebenchmark)

add_executable(bench_engine bench/bench_engine.cpp)
target_link_libraries(bench_engine PRIVATE matching_engine_lib benchmark::benchmark)
target_compile_options(bench_engine PRIVATE -O3 -march=native -DNDEBUG)

# ============================================================================
# Install targets
# ============================================================================
install(TARGETS matching_engine RUNTIME DESTINATION bin)
install(DIRECTORY include/ DESTINATION include)

