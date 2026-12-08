cmake_minimum_required(VERSION 3.12)
project(heap_timer VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

add_library(heap_timer INTERFACE)
target_include_directories(heap_timer INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include>
)

option(HEAP_TIMER_BUILD_TESTS "Build unit tests and benchmark binary" ON)

# Optional sibling/header path for WheelTimer compare benchmark.
set(HEAP_TIMER_WHEEL_TIMER_DIR "" CACHE PATH
    "Directory containing wheel_timer.h (optional compare benchmark)")
if(NOT HEAP_TIMER_WHEEL_TIMER_DIR)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../wheel_timer/wheel_timer.h")
        set(HEAP_TIMER_WHEEL_TIMER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../wheel_timer")
    endif()
endif()

if(HEAP_TIMER_BUILD_TESTS)
    add_executable(heap_timer_test test.cpp)
    target_link_libraries(heap_timer_test PRIVATE heap_timer)
    target_compile_options(heap_timer_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra>
        $<$<CXX_COMPILER_ID:MSVC>:/W4>
    )

    add_executable(heap_timer_test_capacity test_capacity.cpp)
    target_link_libraries(heap_timer_test_capacity PRIVATE heap_timer)
    target_compile_options(heap_timer_test_capacity PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra>
        $<$<CXX_COMPILER_ID:MSVC>:/W4>
    )

    add_executable(heap_timer_bench_compare bench_compare.cpp)
    target_link_libraries(heap_timer_bench_compare PRIVATE heap_timer)
    target_compile_options(heap_timer_bench_compare PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra>
        $<$<CXX_COMPILER_ID:MSVC>:/W4>
    )
    if(HEAP_TIMER_WHEEL_TIMER_DIR AND EXISTS "${HEAP_TIMER_WHEEL_TIMER_DIR}/wheel_timer.h")
        message(STATUS "bench_compare: WheelTimer from ${HEAP_TIMER_WHEEL_TIMER_DIR}")
        target_include_directories(heap_timer_bench_compare PRIVATE "${HEAP_TIMER_WHEEL_TIMER_DIR}")
        target_compile_definitions(heap_timer_bench_compare PRIVATE
            HEAP_TIMER_HAVE_WHEEL_TIMER=1
            WHEEL_TIMER_ENABLE_TEST_CLOCK=1
        )
    else()
        message(STATUS "bench_compare: WheelTimer not found; building std::priority_queue compare only")
    endif()

    enable_testing()
    add_test(
        NAME heap_timer_unit
        COMMAND $<TARGET_FILE:heap_timer_test>
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    )
    add_test(
        NAME heap_timer_capacity
        COMMAND $<TARGET_FILE:heap_timer_test_capacity>
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    )
endif()
