#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
cd "$ROOT"
OUT="bin/qoi-next-research/build-yuva11"
mkdir -p "$OUT/legacy" "$OUT/streams" research/qoi-next/yuva11/results
CXXFLAGS=(-std=c++17 -O2 -Wall -Wextra -I research/qoi-next/yuva11)
g++ "${CXXFLAGS[@]}" research/qoi-next/yuva11/yuva11_tool.cpp -o "$OUT/yuva11_tool"
g++ "${CXXFLAGS[@]}" research/qoi-next/yuva11/yuva11_test.cpp -o "$OUT/yuva11_test"
g++ "${CXXFLAGS[@]}" research/qoi-next/yuva11/yuva11_compare.cpp -o "$OUT/yuva11_compare"
g++ "${CXXFLAGS[@]}" research/qoi-next/yuva11/yuva11_legacy_compare.cpp -o "$OUT/yuva11_legacy_compare"
# Read-only use of the round-10 container10 reference source; output stays in ignored build-yuva11.
g++ -std=c++17 -O2 -Wall -Wextra -I research/qoi-next/container10 research/qoi-next/container10/qnc2_tool.cpp -o "$OUT/legacy/qnc2_tool_old"
echo "built yuva11_tool yuva11_test yuva11_compare yuva11_legacy_compare and legacy/qnc2_tool_old in $OUT"
