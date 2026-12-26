#!/usr/bin/env bash
# Build the round-6 qoy4-bench harness. Objects/binary go under ignored bin/ only.
set -euo pipefail
SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT=$(cd "$SCRIPT_DIR/../../.." && pwd)
BUILD_DIR=${QOY4_BUILD_DIR:-"$ROOT/bin/qoi-next-research/build-qoy4-bench"}
mkdir -p "$BUILD_DIR/obj"
CXX=${CXX:-g++}
CC=${CC:-gcc}
OPT=${OPT:--O2 -std=c++14 -DNDEBUG}
INCS="-I$ROOT/include -I$ROOT/benchmark -I$ROOT/research/qoi-next/alpha -I$ROOT/third_party"
"$CC" -O2 -std=c99 -I"$ROOT/third_party" -I"$ROOT/benchmark" -c "$ROOT/benchmark/qoy_ref.c" -o "$BUILD_DIR/obj/qoy_ref.o"
"$CXX" $OPT $INCS -c "$ROOT/benchmark/qoi_ref.cpp" -o "$BUILD_DIR/obj/qoi_ref.o"
"$CXX" $OPT $INCS -c "$ROOT/benchmark/qoypp_bench_image.cpp" -o "$BUILD_DIR/obj/qoypp_bench_image.o"
"$CXX" $OPT $INCS -DQOY4_BENCH_BUILD_FLAGS="\"$OPT\"" -c "$SCRIPT_DIR/bench_qoy4.cpp" -o "$BUILD_DIR/obj/bench_qoy4.o"
"$CXX" $OPT "$BUILD_DIR/obj/bench_qoy4.o" "$BUILD_DIR/obj/qoi_ref.o" "$BUILD_DIR/obj/qoypp_bench_image.o" "$BUILD_DIR/obj/qoy_ref.o" -o "$BUILD_DIR/bench_qoy4"
echo "built $BUILD_DIR/bench_qoy4"
