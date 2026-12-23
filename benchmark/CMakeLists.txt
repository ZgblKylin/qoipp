cmake_minimum_required(VERSION 3.16)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(qoipp_bench CXX)
endif()

set(QOIPP_BENCH_OPT_LEVEL "-O2" CACHE STRING "Optimization flag for the qoipp_bench target")

add_executable(qoipp_bench
    bench_main.cpp
    bench_image.cpp
    bench_alloc_counter.cpp
    qoi_ref.cpp
    qoi_ref_default.cpp)

target_include_directories(qoipp_bench PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../include
    ${CMAKE_CURRENT_SOURCE_DIR}/../third_party)

target_compile_features(qoipp_bench PRIVATE cxx_std_14)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(qoipp_bench PRIVATE ${QOIPP_BENCH_OPT_LEVEL} -DNDEBUG -Wall -Wextra -Wpedantic)
    string(REPLACE " " "_" QOIPP_BENCH_OPT_TOKEN "${QOIPP_BENCH_OPT_LEVEL}")
    string(REPLACE " " "_" QOIPP_BENCH_BUILD_TYPE_TOKEN "${CMAKE_BUILD_TYPE}")
    target_compile_definitions(qoipp_bench PRIVATE
        QOIPP_BENCH_BUILD_FLAGS=${CMAKE_CXX_COMPILER_ID}-${CMAKE_CXX_COMPILER_VERSION}_opt=${QOIPP_BENCH_OPT_TOKEN}_build=${QOIPP_BENCH_BUILD_TYPE_TOKEN})
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_definitions(qoipp_bench PRIVATE QOIPP_BENCH_MALLOC_WRAP=1)
        target_link_options(qoipp_bench PRIVATE
            -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free)
    endif()
endif()

if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../include/qoipp.hpp)
    message(STATUS "qoipp_bench: ../include/qoipp.hpp not found; the benchmark will build a reference-only placeholder until the header appears")
endif()
