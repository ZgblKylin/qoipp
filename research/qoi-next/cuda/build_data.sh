#!/usr/bin/env bash
# Build and run the QOI Next CUDA prototype data generator in WSL (gcc/g++).
# Outputs go to bin/qoi-next-research/cuda/ (ignored build/data directory).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNC_BUILD_DIR:-$ROOT/bin/qoi-next-research/cuda/linux}"
DATA="${QNC_DATA_DIR:-$ROOT/bin/qoi-next-research/cuda/data}"
mkdir -p "$BUILD" "$DATA"
INC=(-I"$ROOT/research/qoi-next/prototype" -I"$ROOT/benchmark")
"${CC:-gcc}" -O2 -std=c99 -DNDEBUG -Wall -Wextra "${INC[@]}" -c "$ROOT/research/qoi-next/prototype/qoi_next_proto.c" -o "$BUILD/qoi_next_proto.o"
"${CXX:-g++}" -O2 -std=c++14 -DNDEBUG -Wall -Wextra "${INC[@]}" "$SCRIPT_DIR/gen_data.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" "$BUILD/qoi_next_proto.o" -o "$BUILD/gen_data"
cd "$ROOT"
"$BUILD/gen_data" "$DATA" "$ROOT/bin/qoi-next-research/data/real" > "$BUILD/gen_data.json"
cat "$BUILD/gen_data.json"
# Normalize the generator stdout into the checked-in data manifest with hashes/tag stats.
python3 "$SCRIPT_DIR/data_manifest.py" "$DATA" > "$DATA/manifest.json"
echo "[data] manifest written to $DATA/manifest.json"
