# Support library shared by all test executables: test runner, reference qoi.h wrapper, data helpers.
enable_language(C)

add_executable(qoi_next_test qoi_next_test.c qoi_next_impl.c)
target_link_libraries(qoi_next_test PRIVATE qoi_next)
set_target_properties(qoi_next_test PROPERTIES C_STANDARD 99 C_EXTENSIONS OFF)
add_test(NAME qoi_next.reference COMMAND qoi_next_test "${CMAKE_CURRENT_BINARY_DIR}/qoi-next-test.qn")
set_tests_properties(qoi_next.reference PROPERTIES LABELS "quick" TIMEOUT 180)

option(QOI_NEXT_TEST_SIMD "Check AVX2 or AArch64 NEON against the C99 reference" OFF)
option(QOI_NEXT_TEST_CUDA "Build and run the QOI Next CUDA interoperability test" OFF)
if(QOI_NEXT_TEST_SIMD)
  target_sources(qoi_next_test PRIVATE qoi_next_vector.c)
  target_compile_definitions(qoi_next_test PRIVATE QOI_NEXT_TEST_SIMD)
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64|i.86)$")
    if(MSVC)
      set_source_files_properties(qoi_next_vector.c PROPERTIES COMPILE_OPTIONS "/arch:AVX2")
    else()
      set_source_files_properties(qoi_next_vector.c PROPERTIES COMPILE_OPTIONS "-mavx2")
    endif()
  endif()
endif()

if(QOI_NEXT_TEST_CUDA)
  enable_language(CUDA)
  add_executable(qoi_next_cuda_test qoi_next_cuda.cu)
  target_include_directories(qoi_next_cuda_test PRIVATE "${PROJECT_SOURCE_DIR}/include")
  set_target_properties(qoi_next_cuda_test PROPERTIES CUDA_STANDARD 17 CUDA_STANDARD_REQUIRED ON)
  add_test(NAME qoi_next.cuda COMMAND qoi_next_cuda_test)
  set_tests_properties(qoi_next.cuda PROPERTIES LABELS "gpu" TIMEOUT 240)
endif()


add_library(qoypp_test_ref STATIC
  support/qoy_reference.c
)
target_include_directories(qoypp_test_ref PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/support"
  "${PROJECT_SOURCE_DIR}/third_party"
)
# Upstream qoy.h:932 reads px_diff.y[4] from a 4-element array (known
# array-bounds violation in the reference implementation, also present in the
# benchmark reference). Keep ASan and the remaining UBSan checks enabled for
# the reference adapter.
if(QOIPP_SANITIZE AND CMAKE_C_COMPILER_ID STREQUAL "GNU")
  target_compile_options(qoypp_test_ref PRIVATE -fno-sanitize=bounds)
elseif(QOIPP_SANITIZE AND CMAKE_C_COMPILER_ID MATCHES "Clang")
  target_compile_options(qoypp_test_ref PRIVATE -fno-sanitize=array-bounds)
endif()

add_library(qoipp_test_support STATIC
  support/test_main.cpp
  support/qoi_reference.cpp
  support/test_data.cpp
)
target_link_libraries(qoipp_test_support PUBLIC qoipp)
target_include_directories(qoipp_test_support PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/support"
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/third_party"
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  set(QOIPP_TEST_WARNINGS -Wall -Wextra -Wpedantic)
else()
  set(QOIPP_TEST_WARNINGS "")
endif()
target_compile_options(qoipp_test_support PRIVATE ${QOIPP_TEST_WARNINGS})

function(qoipp_add_unit_test name source)
  add_executable(${name} ${source})
  target_link_libraries(${name} PRIVATE qoipp_test_support qoipp)
  target_include_directories(${name} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/support"
    "${CMAKE_CURRENT_SOURCE_DIR}"
  )
  target_compile_options(${name} PRIVATE ${QOIPP_TEST_WARNINGS})
endfunction()

qoipp_add_unit_test(qoipp_test_reference test_reference.cpp)
qoipp_add_unit_test(qoipp_test_errors test_errors.cpp)
qoipp_add_unit_test(qoipp_test_stream test_stream.cpp)
qoipp_add_unit_test(qoipp_test_range test_range.cpp)
qoipp_add_unit_test(qoipp_test_fuzz test_fuzz.cpp)

add_executable(qoipp_test_odr test_odr_a.cpp test_odr_b.cpp)
target_link_libraries(qoipp_test_odr PRIVATE qoipp_test_support qoipp)
target_include_directories(qoipp_test_odr PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/support"
  "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_compile_options(qoipp_test_odr PRIVATE ${QOIPP_TEST_WARNINGS})

add_test(NAME qoipp.reference COMMAND qoipp_test_reference)
add_test(NAME qoipp.errors COMMAND qoipp_test_errors)
add_test(NAME qoipp.stream COMMAND qoipp_test_stream)
add_test(NAME qoipp.range COMMAND qoipp_test_range)
add_test(NAME qoipp.odr COMMAND qoipp_test_odr)
add_test(NAME qoipp.fuzz COMMAND qoipp_test_fuzz)

set_tests_properties(qoipp.reference PROPERTIES LABELS "quick" TIMEOUT 60)
set_tests_properties(qoipp.errors PROPERTIES LABELS "quick" TIMEOUT 60)
set_tests_properties(qoipp.stream PROPERTIES LABELS "quick" TIMEOUT 90)
set_tests_properties(qoipp.range PROPERTIES LABELS "quick" TIMEOUT 90)
set_tests_properties(qoipp.odr PROPERTIES LABELS "quick;odr" TIMEOUT 60)
set_tests_properties(qoipp.fuzz PROPERTIES LABELS "fuzz" TIMEOUT 180)

function(qoypp_add_unit_test name source)
  add_executable(${name} ${source})
  target_link_libraries(${name} PRIVATE qoipp_test_support qoypp_test_ref qoipp)
  target_include_directories(${name} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/support"
    "${PROJECT_SOURCE_DIR}/include"
  )
  target_compile_options(${name} PRIVATE ${QOIPP_TEST_WARNINGS})
endfunction()

qoypp_add_unit_test(qoypp_test_reference qoypp_test_reference.cpp)
add_test(NAME qoypp.reference COMMAND qoypp_test_reference)
qoypp_add_unit_test(qoypp_test_errors qoypp_test_errors.cpp)
add_test(NAME qoypp.errors COMMAND qoypp_test_errors)
qoypp_add_unit_test(qoypp_test_stream qoypp_test_stream.cpp)
add_test(NAME qoypp.stream COMMAND qoypp_test_stream)
qoypp_add_unit_test(qoypp_test_range qoypp_test_range.cpp)
add_test(NAME qoypp.range COMMAND qoypp_test_range)
qoypp_add_unit_test(qoypp_test_alloc qoypp_test_alloc.cpp)
add_test(NAME qoypp.alloc COMMAND qoypp_test_alloc)
qoypp_add_unit_test(qoypp_test_marker qoypp_test_marker.cpp)
add_test(NAME qoypp.marker COMMAND qoypp_test_marker)
qoypp_add_unit_test(qoypp_test_iterators qoypp_test_iterators.cpp)
add_test(NAME qoypp.iterators COMMAND qoypp_test_iterators)
qoypp_add_unit_test(qoypp_test_optimize qoypp_test_optimize.cpp)
add_test(NAME qoypp.optimize COMMAND qoypp_test_optimize)
qoypp_add_unit_test(qoypp_test_fuzz qoypp_test_fuzz.cpp)
add_test(NAME qoypp.fuzz COMMAND qoypp_test_fuzz)

add_executable(qoypp_test_odr qoypp_test_odr_a.cpp qoypp_test_odr_b.cpp)
target_link_libraries(qoypp_test_odr PRIVATE qoipp_test_support qoipp)
target_include_directories(qoypp_test_odr PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/support"
  "${PROJECT_SOURCE_DIR}/include"
)
target_compile_options(qoypp_test_odr PRIVATE ${QOIPP_TEST_WARNINGS})
add_test(NAME qoypp.odr COMMAND qoypp_test_odr)

if(UNIX AND NOT WIN32)
  find_program(QOIPP_BASH_EXECUTABLE bash)
  if(QOIPP_BASH_EXECUTABLE)
    add_test(NAME qoypp.compile_fail
      COMMAND ${QOIPP_BASH_EXECUTABLE}
        "${CMAKE_CURRENT_SOURCE_DIR}/qoypp_compile_fail/run_compile_fail.sh"
        "${CMAKE_CXX_COMPILER}"
        "${PROJECT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/qoypp_compile_fail"
    )
    set_tests_properties(qoypp.compile_fail PROPERTIES LABELS "compile_fail" TIMEOUT 240)
  endif()
endif()

set_tests_properties(qoypp.reference PROPERTIES LABELS "quick" TIMEOUT 120)
set_tests_properties(qoypp.errors PROPERTIES LABELS "quick" TIMEOUT 90)
set_tests_properties(qoypp.stream PROPERTIES LABELS "quick" TIMEOUT 120)
set_tests_properties(qoypp.range PROPERTIES LABELS "quick" TIMEOUT 120)
set_tests_properties(qoypp.alloc PROPERTIES LABELS "memory" TIMEOUT 60)
set_tests_properties(qoypp.marker PROPERTIES LABELS "quick" TIMEOUT 120)
set_tests_properties(qoypp.iterators PROPERTIES LABELS "quick" TIMEOUT 120)
set_tests_properties(qoypp.optimize PROPERTIES LABELS "quick" TIMEOUT 120)
set_tests_properties(qoypp.fuzz PROPERTIES LABELS "fuzz" TIMEOUT 300)
set_tests_properties(qoypp.odr PROPERTIES LABELS "quick;odr" TIMEOUT 60)

# Allocation interception test: global operator new counting always; malloc/calloc/realloc
# wrapping via GNU ld --wrap when the linker supports it and sanitizers are not active.
set(QOIPP_TEST_ALLOC_WRAP OFF)
if(NOT QOIPP_ALLOC_WRAP STREQUAL "OFF")
  include(CheckCXXSourceCompiles)
  set(CMAKE_REQUIRED_LINK_OPTIONS "-Wl,--wrap=malloc")
  check_cxx_source_compiles("
#include <cstddef>
extern \"C\" void* __real_malloc(std::size_t);
extern \"C\" void* qoipp_wrap_probe(std::size_t n) { return __real_malloc(n); }
int main() { void* p = qoipp_wrap_probe(8); return p == 0; }
" QOIPP_LINKER_SUPPORTS_WRAP_MALLOC)
  unset(CMAKE_REQUIRED_LINK_OPTIONS)
  if(QOIPP_LINKER_SUPPORTS_WRAP_MALLOC)
    set(QOIPP_TEST_ALLOC_WRAP ON)
  elseif(QOIPP_ALLOC_WRAP STREQUAL "ON")
    message(WARNING "qoipp: QOIPP_ALLOC_WRAP=ON but the linker does not support -Wl,--wrap=malloc; malloc interception disabled")
  endif()
endif()

if(QOIPP_TEST_ALLOC_WRAP AND QOIPP_SANITIZE)
  message(STATUS "qoipp: QOIPP_SANITIZE is enabled; malloc wrap interception is disabled because it is incompatible with the sanitizer runtime")
  set(QOIPP_TEST_ALLOC_WRAP OFF)
endif()

add_executable(qoipp_test_alloc test_alloc.cpp)
target_link_libraries(qoipp_test_alloc PRIVATE qoipp_test_support qoipp)
target_include_directories(qoipp_test_alloc PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/support"
  "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_compile_options(qoipp_test_alloc PRIVATE ${QOIPP_TEST_WARNINGS})
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  # Keep direct malloc/calloc/realloc calls observable so the --wrap counter sanity check is not optimized away.
  target_compile_options(qoipp_test_alloc PRIVATE
    -fno-builtin-malloc -fno-builtin-calloc -fno-builtin-realloc -fno-builtin-free)
endif()
if(QOIPP_TEST_ALLOC_WRAP)
  target_compile_definitions(qoipp_test_alloc PRIVATE QOIPP_HAVE_WRAP_MALLOC=1)
  target_link_options(qoipp_test_alloc PRIVATE
    "-Wl,--wrap=malloc"
    "-Wl,--wrap=calloc"
    "-Wl,--wrap=realloc"
  )
  message(STATUS "qoipp: allocation test counts operator new and wraps malloc/calloc/realloc")
else()
  target_compile_definitions(qoipp_test_alloc PRIVATE QOIPP_HAVE_WRAP_MALLOC=0)
  message(STATUS "qoipp: malloc interception disabled; allocation test checks global operator new only (malloc/calloc/realloc portion skipped)")
endif()

add_test(NAME qoipp.alloc COMMAND qoipp_test_alloc)
set_tests_properties(qoipp.alloc PROPERTIES LABELS "memory" TIMEOUT 60)

# Negative compilation and static_assert diagnostics.
if(UNIX AND NOT WIN32)
  find_program(QOIPP_BASH_EXECUTABLE bash)
  if(QOIPP_BASH_EXECUTABLE)
    add_test(NAME qoipp.compile_fail
      COMMAND ${QOIPP_BASH_EXECUTABLE}
        "${CMAKE_CURRENT_SOURCE_DIR}/compile_fail/run_compile_fail.sh"
        "${CMAKE_CXX_COMPILER}"
        "${PROJECT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/compile_fail"
    )
    set_tests_properties(qoipp.compile_fail PROPERTIES LABELS "compile_fail" TIMEOUT 240)
  else()
    message(WARNING "qoipp: bash not found; compile-fail tests are disabled")
  endif()
endif()

if(QOIPP_ENABLE_COMPILE_MATRIX AND UNIX)
  find_program(QOIPP_BASH_EXECUTABLE bash)
  if(QOIPP_BASH_EXECUTABLE)
    add_test(NAME qoipp.matrix
      COMMAND ${QOIPP_BASH_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/compile_matrix.sh"
    )
    set_tests_properties(qoipp.matrix PROPERTIES LABELS "matrix" TIMEOUT 900)
  endif()
endif()
