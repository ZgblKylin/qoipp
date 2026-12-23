#!/usr/bin/env bash
# Compile and run the quick test suites with GCC and Clang in C++14 mode at -O2 and -O3.
# Clang is taken from $QOIPP_CLANGXX, else from PATH.
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$(cd "$script_dir/.." && pwd)"
scratch_dir="${QOIPP_SCRATCH_DIR:-$source_dir/build-tests}"
matrix_root="$scratch_dir/matrix"
mkdir -p "$matrix_root"

gxx="${QOIPP_GXX:-g++}"
clangxx="${QOIPP_CLANGXX:-}"
if [ -z "$clangxx" ]; then
    if command -v clang++ >/dev/null 2>&1; then
        clangxx="$(command -v clang++)"
    fi
fi

compilers=()
labels=()
if command -v "$gxx" >/dev/null 2>&1; then
    compilers+=("$gxx")
    labels+=("gcc")
else
    echo "SKIP: g++ not found (set QOIPP_GXX to override)"
fi
if [ -n "$clangxx" ] && [ -x "$clangxx" ]; then
    compilers+=("$clangxx")
    labels+=("clang")
else
    echo "SKIP: clang++ not found in PATH (set QOIPP_CLANGXX to override)"
fi

if [ "${#compilers[@]}" -eq 0 ]; then
    echo "FAIL: no C++ compiler available"
    exit 1
fi
if [ "${#compilers[@]}" -lt 2 ] && [ "${QOIPP_REQUIRE_BOTH:-0}" = "1" ]; then
    echo "FAIL: QOIPP_REQUIRE_BOTH=1 but both GCC and Clang are required"
    exit 1
fi

generator=()
if command -v ninja >/dev/null 2>&1; then
    generator=(-G Ninja)
fi

summary=""
for index in "${!compilers[@]}"; do
    cc="${compilers[$index]}"
    label="${labels[$index]}"
    version="$("$cc" --version 2>&1 | sed -n '1p')"
    echo "=== compiler: $label ($cc)"
    echo "    version: $version"
    for opt in -O2 -O3; do
        build="$matrix_root/${label}${opt}"
        echo "--- configure/build/test: $label $opt"
        rm -rf "$build"
        cmake -S "$source_dir" -B "$build" "${generator[@]}" \
            -DCMAKE_CXX_COMPILER="$cc" \
            -DCMAKE_BUILD_TYPE= \
            -DCMAKE_CXX_FLAGS="$opt" \
            -DQOIPP_BUILD_TESTS=ON \
            -DQOIPP_BUILD_BENCHMARKS=OFF \
            -DQOIPP_ENABLE_COMPILE_MATRIX=OFF
        cmake --build "$build" --parallel
        (cd "$build" && ctest --output-on-failure -L "quick|compile_fail")
        summary+="$label $opt: $version"$'\n'
    done
done

echo "=== compile matrix passed ==="
printf '%s' "$summary"
