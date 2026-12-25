#!/usr/bin/env bash
# Build E10 tag-separation tests and benchmark into bin/qoi-next-research/build-tag-sep.
# Usage: build.sh [OPT_FLAGS]   (default -O2, x86-64 SSE2 as in hotpath)
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNT_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-tag-sep}"
OPT="${1:--O2}"
CXX="${CXX:-g++}"
INC=(-I"$ROOT/research/qoi-next/tag-sep" -I"$ROOT/research/qoi-next/hotpath" -I"$ROOT/research/qoi-next/fastpath" -I"$ROOT/benchmark")
FLAGS="$OPT -std=c++14 -DNDEBUG (GCC)"
mkdir -p "$BUILD"
echo "[build] root=$ROOT build=$BUILD opt=$OPT"
"$CXX" "$OPT" -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${INC[@]}" \
    "$ROOT/research/qoi-next/tag-sep/tagsep_test.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
    -lm -o "$BUILD/tagsep_test"
"$CXX" "$OPT" -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -DQNT_BUILD_FLAGS="\"$FLAGS\"" "${INC[@]}" \
    "$ROOT/research/qoi-next/tag-sep/tagsep_bench.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
    -lm -o "$BUILD/tagsep_bench"
echo "[build] ok: $BUILD/tagsep_test, $BUILD/tagsep_bench"
