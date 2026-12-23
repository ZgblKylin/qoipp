#!/usr/bin/env bash
# Configure a separate build with AddressSanitizer and UndefinedBehaviorSanitizer
# and run the full CTest suite (quick, memory, fuzz, compile_fail).
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$(cd "$script_dir/.." && pwd)"
scratch_dir="${QOIPP_SCRATCH_DIR:-$source_dir/build-tests}"
build="${QOIPP_SANITIZER_BUILD_DIR:-$scratch_dir/sanitize}"
cxx="${QOIPP_SANITIZE_CXX:-${CXX:-g++}}"
sanitizers="${QOIPP_SANITIZE:-address,undefined}"

if ! command -v "$cxx" >/dev/null 2>&1; then
    echo "FAIL: compiler not found: $cxx"
    exit 1
fi
echo "=== sanitizer build: compiler=$cxx sanitizers=$sanitizers"
echo "    version: $("$cxx" --version 2>&1 | sed -n '1p')"

san_runtime="$("$cxx" -print-file-name=libasan.so 2>/dev/null || true)"
if [ -n "$san_runtime" ] && [ -f "$san_runtime" ]; then
    export LD_LIBRARY_PATH="$(dirname "$san_runtime")${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi

rm -rf "$build"
cmake -S "$source_dir" -B "$build" \
    -DCMAKE_CXX_COMPILER="$cxx" \
    -DCMAKE_BUILD_TYPE=Debug \
    -DQOIPP_SANITIZE="$sanitizers" \
    -DQOIPP_BUILD_TESTS=ON \
    -DQOIPP_BUILD_BENCHMARKS=OFF \
    -DQOIPP_ENABLE_COMPILE_MATRIX=OFF
cmake --build "$build" --parallel

export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=1:abort_on_error=1}"
export UBSAN_OPTIONS="${UBSAN_OPTIONS:-print_stacktrace=1:halt_on_error=1}"
(cd "$build" && ctest --output-on-failure)
