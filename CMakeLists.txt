cmake_minimum_required(VERSION 3.16)
project(qoipp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(QOIPP_BUILD_TESTS "Build qoipp tests and register CTest tests" OFF)
option(QOIPP_BUILD_BENCHMARKS "Build qoipp benchmarks" OFF)
option(QOIPP_ENABLE_COMPILE_MATRIX "Register the GCC/Clang compile matrix script as a CTest test" OFF)

set(QOIPP_SANITIZE "" CACHE STRING "Sanitizers for test builds: comma-separated list or ON for address,undefined")
set(QOIPP_ALLOC_WRAP "AUTO" CACHE STRING "Malloc interception for the allocation test: AUTO, ON or OFF")
set_property(CACHE QOIPP_ALLOC_WRAP PROPERTY STRINGS AUTO ON OFF)

if(QOIPP_SANITIZE)
  if(QOIPP_SANITIZE STREQUAL "ON")
    set(QOIPP_SANITIZE_EFFECTIVE "address,undefined")
  else()
    string(REPLACE ";" "," QOIPP_SANITIZE_EFFECTIVE "${QOIPP_SANITIZE}")
  endif()
  add_compile_options("-fsanitize=${QOIPP_SANITIZE_EFFECTIVE}" "-fno-omit-frame-pointer" "-g")
  add_link_options("-fsanitize=${QOIPP_SANITIZE_EFFECTIVE}")
  message(STATUS "qoipp: sanitizers enabled: ${QOIPP_SANITIZE_EFFECTIVE}")
endif()

add_library(qoipp INTERFACE)
add_library(qoipp::qoipp ALIAS qoipp)
target_include_directories(qoipp INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(qoipp INTERFACE cxx_std_14)

add_library(qoi_next INTERFACE)
add_library(qoipp::qoi_next ALIAS qoi_next)
target_include_directories(qoi_next INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(qoi_next INTERFACE c_std_99)

if(QOIPP_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(QOIPP_BUILD_BENCHMARKS)
  add_subdirectory(benchmark)
endif()
