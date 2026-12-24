#!/usr/bin/env bash
# 编译并运行 RGB 路线补充实验（块组合模型 + QOI RUN/INDEX 消融）。
# 构建产物只写 /tmp，结果只写 research/qoi-next/rgb-route/results/。
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
BUILD_DIR="${TMPDIR:-/tmp}/qn-rgb-route-build"
mkdir -p "$BUILD_DIR" "$HERE/results"

echo "== compile block_model"
g++ -std=c++17 -O2 -DNDEBUG -Wall -Wextra -Wpedantic \
  -I "$ROOT/benchmark" -I "$ROOT/research/qoi-next/rgb-route" \
  "$HERE/block_model.cpp" "$ROOT/benchmark/bench_image.cpp" \
  -o "$BUILD_DIR/block_model"

echo "== compile qoi_next_proto.c (C99)"
gcc -std=c99 -O2 -DNDEBUG -Wall -Wextra -Wpedantic \
  -c "$ROOT/research/qoi-next/prototype/qoi_next_proto.c" -o "$BUILD_DIR/qoi_next_proto.o"

echo "== compile qoi_ablation"
g++ -std=c++17 -O2 -DNDEBUG -Wall -Wextra -Wpedantic \
  -I "$ROOT/benchmark" -I "$ROOT/third_party" -I "$ROOT/research/qoi-next/prototype" \
  -I "$ROOT/research/qoi-next/rgb-route" \
  "$HERE/qoi_ablation.cpp" "$ROOT/benchmark/bench_image.cpp" "$BUILD_DIR/qoi_next_proto.o" \
  -o "$BUILD_DIR/qoi_ablation"

echo "== run block_model"
"$BUILD_DIR/block_model" "$ROOT" "$HERE/results/block_model.csv"

echo "== run qoi_ablation"
"$BUILD_DIR/qoi_ablation" "$ROOT" "$HERE/results"

echo "== sha256"
sha256sum "$HERE/results/block_model.csv" "$HERE/results/qoi_ablation.csv" "$HERE/results/qoi_vs_block_proto.csv"
