cmake_minimum_required(VERSION 3.16)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(qoipp_bench C CXX)
else()
    enable_language(C)
endif()

set(QOIPP_BENCH_OPT_LEVEL "-O2" CACHE STRING "Optimization flag for the qoipp_bench target")
set(QOYPP_BENCH_OPT_LEVEL "-O2" CACHE STRING "Optimization flag for the qoypp_bench target")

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
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT QOIPP_SANITIZE)
        target_compile_definitions(qoipp_bench PRIVATE QOIPP_BENCH_MALLOC_WRAP=1)
        target_link_options(qoipp_bench PRIVATE
            -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free)
    endif()
endif()

add_executable(qoypp_bench
    qoypp_bench_main.cpp
    qoypp_bench_image.cpp
    bench_alloc_counter.cpp
    qoy_ref.c
    qoy_ref_default.c)

target_include_directories(qoypp_bench PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../include)
target_include_directories(qoypp_bench SYSTEM PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../third_party)

target_compile_features(qoypp_bench PRIVATE cxx_std_14 c_std_11)

if(QOIPP_SANITIZE)
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        set_source_files_properties(qoy_ref.c qoy_ref_default.c PROPERTIES COMPILE_OPTIONS "-fno-sanitize=bounds")
    elseif(CMAKE_C_COMPILER_ID MATCHES "Clang")
        set_source_files_properties(qoy_ref.c qoy_ref_default.c PROPERTIES COMPILE_OPTIONS "-fno-sanitize=array-bounds")
    endif()
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(qoypp_bench PRIVATE ${QOYPP_BENCH_OPT_LEVEL} -Wall -Wextra -Wpedantic)
    target_compile_definitions(qoypp_bench PRIVATE NDEBUG)
    string(REPLACE " " "_" QOYPP_BENCH_OPT_TOKEN "${QOYPP_BENCH_OPT_LEVEL}")
    string(REPLACE " " "_" QOYPP_BENCH_BUILD_TYPE_TOKEN "${CMAKE_BUILD_TYPE}")
    target_compile_definitions(qoypp_bench PRIVATE
        QOYPP_BENCH_BUILD_FLAGS=${CMAKE_CXX_COMPILER_ID}-${CMAKE_CXX_COMPILER_VERSION}_opt=${QOYPP_BENCH_OPT_TOKEN}_build=${QOYPP_BENCH_BUILD_TYPE_TOKEN})
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT QOIPP_SANITIZE)
        target_compile_definitions(qoypp_bench PRIVATE QOIPP_BENCH_MALLOC_WRAP=1)
        target_link_options(qoypp_bench PRIVATE
            -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free)
    endif()
endif()

if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../include/qoipp.hpp)
    message(STATUS "qoipp_bench: ../include/qoipp.hpp not found; the benchmark will build a reference-only placeholder until the header appears")
endif()
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../include/qoypp.hpp)
    message(FATAL_ERROR "qoypp_bench: ../include/qoypp.hpp not found")
endif()

find_path(QOIPP_LZ4_INCLUDE_DIR
    NAMES lz4.h lz4frame.h
    PATH_SUFFIXES include)
find_library(QOIPP_LZ4_LIBRARY
    NAMES lz4
    PATH_SUFFIXES lib lib64)

set(QOIPP_LZ4_FOUND FALSE)
if(QOIPP_LZ4_INCLUDE_DIR AND QOIPP_LZ4_LIBRARY
   AND EXISTS "${QOIPP_LZ4_INCLUDE_DIR}/lz4.h"
   AND EXISTS "${QOIPP_LZ4_INCLUDE_DIR}/lz4frame.h")
    set(QOIPP_LZ4_FOUND TRUE)
endif()

if(QOIPP_LZ4_FOUND)
    add_executable(codec_compare
        compare_main.cpp
        bench_image.cpp
        qoypp_bench_image.cpp
        qoi_ref.cpp
        qoy_ref.c)

    target_include_directories(codec_compare PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/../include)
    target_include_directories(codec_compare SYSTEM PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../third_party
        ${QOIPP_LZ4_INCLUDE_DIR})

    target_compile_features(codec_compare PRIVATE cxx_std_14 c_std_11)
    target_link_libraries(codec_compare PRIVATE ${QOIPP_LZ4_LIBRARY})

    if(QOIPP_SANITIZE)
        if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
            set_source_files_properties(qoy_ref.c PROPERTIES COMPILE_OPTIONS "-fno-sanitize=bounds")
        elseif(CMAKE_C_COMPILER_ID MATCHES "Clang")
            set_source_files_properties(qoy_ref.c PROPERTIES COMPILE_OPTIONS "-fno-sanitize=array-bounds")
        endif()
    endif()

    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(codec_compare PRIVATE ${QOIPP_BENCH_OPT_LEVEL} -DNDEBUG -Wall -Wextra -Wpedantic)
    endif()

    message(STATUS "codec_compare: LZ4 found at ${QOIPP_LZ4_INCLUDE_DIR} and ${QOIPP_LZ4_LIBRARY}")
else()
    message(STATUS "codec_compare: LZ4 not found (need lz4.h, lz4frame.h and liblz4); skipping codec_compare target")
endif()

if(UNIX OR WIN32)
    add_executable(qoi_next_compare next/compare.c next/reference.c)
    target_include_directories(qoi_next_compare PRIVATE ../include)
    target_include_directories(qoi_next_compare SYSTEM PRIVATE ../third_party)
    target_compile_definitions(qoi_next_compare PRIVATE HAVE_NEXT)
    set_target_properties(qoi_next_compare PROPERTIES C_STANDARD 99 C_EXTENSIONS OFF)
    if(QOIPP_LZ4_FOUND)
        target_include_directories(qoi_next_compare SYSTEM PRIVATE ${QOIPP_LZ4_INCLUDE_DIR})
        target_compile_definitions(qoi_next_compare PRIVATE HAVE_LZ4)
        target_link_libraries(qoi_next_compare PRIVATE ${QOIPP_LZ4_LIBRARY})
    endif()
    add_executable(qoi_next_synthetic next/synthetic.cpp bench_image.cpp qoypp_bench_image.cpp)
    target_include_directories(qoi_next_synthetic PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_features(qoi_next_synthetic PRIVATE cxx_std_14)
endif()
