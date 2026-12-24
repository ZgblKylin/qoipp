#!/usr/bin/env bash
# 复跑 QOI Next 统计（E1/E2/E2b/E3/E4/E5/E6/E8）。
# 用法：在任意目录执行 bash research/qoi-next/analysis/run_stats.sh [--check-determinism]
# 依赖：WSL/Linux、gcc、g++、python3。结果写入 analysis/results 并镜像到
# bin/qoi-next-research/data/derived/qoi-next-stats/。构建产物在 analysis/build/。
set -euo pipefail

here="$(cd "$(dirname "$BASH_SOURCE")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
build="$here/build"
obj="$build/obj"
results="$here/results"

check_determinism=0
for arg in "$@"; do
  case "$arg" in
    --check-determinism) check_determinism=1 ;;
    *) echo "unknown argument: $arg" >&2; exit 2 ;;
  esac
done

cc=gcc
cxx=g++
mkdir -p "$obj" "$results" "$build"

"$cc" -std=c11 -O2 -DNDEBUG -I "$root/benchmark" -I "$root/third_party" \
  -c "$root/benchmark/qoy_ref.c" -o "$obj/qoy_ref.o"
"$cxx" -std=c++17 -O2 -DNDEBUG -Wall -Wextra \
  -I "$root/benchmark" -I "$root/third_party" -I "$root/include" \
  "$here/stats_tool.cpp" \
  "$root/benchmark/bench_image.cpp" \
  "$root/benchmark/qoypp_bench_image.cpp" \
  "$root/benchmark/qoi_ref.cpp" \
  "$obj/qoy_ref.o" \
  -o "$build/stats_tool"

"$build/stats_tool" "$root" "$results" 2>&1 | tee "$build/run.log"
python3 "$here/summarize.py"

{
  echo "gcc: $("$cc" --version | head -1)"
  echo "g++: $("$cxx" --version | head -1)"
  echo "python: $(python3 --version 2>&1)"
  echo "kernel: $(uname -srmo)"
  echo "--- sha256 of results ---"
  (cd "$results" && sha256sum *.json *.csv TABLES.md)
} > "$build/last_run_meta.txt"

if [ "$check_determinism" = 1 ]; then
  rerun="$build/rerun"
  rm -rf "$rerun"
  mkdir -p "$rerun"
  "$build/stats_tool" "$root" "$rerun" > "$build/rerun.log" 2>&1
  for f in e1_pixel_vs_block e2_residuals_and_blocks e2b_tier_width e3_dictionary e3b_write_policy e4_rgb_transform e5_block_size e6_predict_y e8_group_match tool_checks; do
    cmp "$results/$f.json" "$rerun/$f.json"
  done
  echo "determinism: 10 tool JSON files byte-identical on rerun" | tee -a "$build/last_run_meta.txt"
fi
