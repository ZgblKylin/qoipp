#!/usr/bin/env bash
# Build RGBA10 (QNA9 v2 RGBA32) tests, CLI and 45-item actual comparison.
# Writes only ignored bin/qoi-next-research/build-rgba10/.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${RGBA10_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-rgba10}"
CXX="${CXX:-g++}"
SRC="$ROOT/research/qoi-next/rgba10"
mkdir -p "$BUILD/obj" "$BUILD/logs"
echo "[build-rgba10] root=$ROOT build=$BUILD"
# Untouched upstream reference: benchmark/qoi_ref.cpp + third_party/qoi.h.
"$CXX" -O2 -std=c++14 -DNDEBUG -I"$ROOT/include" -I"$ROOT/benchmark" -I"$ROOT/third_party" -c "$ROOT/benchmark/qoi_ref.cpp" -o "$BUILD/obj/qoi_ref.o"
"$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$SRC" -I"$ROOT/research/qoi-next/alpha9" "$SRC/rgba10_test.cpp" -o "$BUILD/rgba10_test"
"$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$SRC" -I"$ROOT/research/qoi-next/rgb8" "$SRC/rgba10_tool.cpp" -o "$BUILD/rgba10_tool"
"$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$SRC" -I"$ROOT/research/qoi-next/rgb8" -I"$ROOT/include" -I"$ROOT/benchmark" -I"$ROOT/third_party" "$SRC/rgba10_compare.cpp" "$BUILD/obj/qoi_ref.o" -o "$BUILD/rgba10_compare"
echo "[build-rgba10] ok: rgba10_test rgba10_tool rgba10_compare"
