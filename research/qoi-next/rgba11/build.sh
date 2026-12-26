#!/usr/bin/env bash
# Build RGBA11 tool and self-tests. Writes only ignored build-rgba11/.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
SRC="$ROOT/research/qoi-next/rgba11"
OUT="${RGBA11_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-rgba11}"
CXX="${CXX:-g++}"
mkdir -p "$OUT/bin" "$OUT/logs" "$OUT/streams"
echo "[rgba11] cxx=$CXX root=$ROOT out=$OUT"
"$CXX" -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -I "$SRC" "$SRC/rgba11_tool.cpp" -o "$OUT/bin/rgba11_tool"
"$CXX" -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -I "$SRC" "$SRC/rgba11_test.cpp" -o "$OUT/bin/rgba11_test"
echo "[rgba11] built $OUT/bin/rgba11_tool $OUT/bin/rgba11_test"
