#!/usr/bin/env bash
# Build and run the QOI Next CUDA round-3 data generator in WSL.
# Outputs stay under bin/qoi-next-research/cuda-round3/ (ignored).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNC3_BUILD_DIR:-$ROOT/bin/qoi-next-research/cuda-round3/linux}"
DATA="${QNC3_DATA_DIR:-$ROOT/bin/qoi-next-research/cuda-round3/data}"
mkdir -p "$BUILD" "$DATA"
INC=(-I"$ROOT/research/qoi-next/prototype" -I"$ROOT/benchmark")
"${CC:-gcc}" -O2 -std=c99 -DNDEBUG -Wall -Wextra "${INC[@]}" -c "$ROOT/research/qoi-next/prototype/qoi_next_proto.c" -o "$BUILD/qoi_next_proto.o"
"${CXX:-g++}" -O2 -std=c++14 -DNDEBUG -Wall -Wextra "${INC[@]}" "$SCRIPT_DIR/gen_data_round3.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" "$BUILD/qoi_next_proto.o" -o "$BUILD/gen_data_round3"
cd "$ROOT"
"$BUILD/gen_data_round3" "$DATA" "$ROOT/bin/qoi-next-research/data/real" > "$BUILD/gen_data_round3.json"
cat "$BUILD/gen_data_round3.json"
python3 "$SCRIPT_DIR/data_manifest_round3.py" "$DATA" > "$DATA/manifest.json"
echo "[data] manifest written to $DATA/manifest.json"
