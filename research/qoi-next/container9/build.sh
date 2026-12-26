#!/usr/bin/env bash
# Build the container9 prototypes (WSL, g++). Binaries stay under ignored bin/.
set -euo pipefail
cd "$(dirname "$0")/../../.."
OUT=bin/qoi-next-research/build-container9
mkdir -p "$OUT" research/qoi-next/container9/results
CXX="${CXX:-g++}"
CXXFLAGS="${CXXFLAGS:--O2 -std=c++17 -Wall -Wextra}"
$CXX $CXXFLAGS -o "$OUT/qnc_selftest" research/qoi-next/container9/qnc_selftest.cpp
$CXX $CXXFLAGS -o "$OUT/qnc_real" research/qoi-next/container9/qnc_real.cpp
$CXX $CXXFLAGS -o "$OUT/qnc_workspace" research/qoi-next/container9/qnc_workspace.cpp
$CXX $CXXFLAGS -o "$OUT/qnc_alpha9_probe" research/qoi-next/container9/qnc_alpha9_probe.cpp
echo "built into $OUT"
