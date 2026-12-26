#!/usr/bin/env bash
# Reproduce mem10: build prototype, selftest, memory audit, synthetic boundary,
# real YUV9 306+14 and YUVA10 45 byte-exact matrices, SHA manifests, summary.
# Writes only research/qoi-next/mem10/ and ignored bin/qoi-next-research/build-mem10/.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../../.." && pwd)"
cd "$ROOT"
B=bin/qoi-next-research/build-mem10
R=research/qoi-next/mem10
OUT="$R/results"
mkdir -p "$B/shards" "$B/streams/yuv9" "$B/streams/yuva10" "$OUT"
{
  echo "date=$(date -Is)"
  echo "uname=$(uname -a)"
  echo "g++=$(g++ --version | head -1)"
  echo "cpu=$(grep -m1 'model name' /proc/cpuinfo | sed 's/^[^:]*: *//')"
  echo "build=-std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wno-mismatched-new-delete -Iresearch/qoi-next/mem10/src -Iresearch/qoi-next/yuv9/src -Iresearch/qoi-next/yuva10"
  echo "note=scalar prototype only; allocation counts are requested bytes from global operator new; no throughput/RSS claims"
} > "$OUT/ENV.txt"
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wno-mismatched-new-delete \
  -Iresearch/qoi-next/mem10/src -Iresearch/qoi-next/yuv9/src -Iresearch/qoi-next/yuva10 \
  -o "$B/mem10_tool" "$R/src/mem10_tool.cpp" 2> "$B/compile.log"
cat "$B/compile.log"
"$B/mem10_tool" selftest --out "$OUT/selftest.csv" | tee "$OUT/selftest.log"
"$B/mem10_tool" audit --sizeof-out "$OUT/sizeof.csv" --workspace-out "$OUT/workspace.csv" \
  --current-out "$OUT/current_impl_alloc.csv" --read-out "$OUT/read_audit.csv" | tee "$OUT/audit.log"
"$B/mem10_tool" boundary --out "$OUT/boundary.csv" | tee "$OUT/boundary.log"
bash "$R/src/run_matrix_yuv9.sh" > "$OUT/matrix_yuv9.log" 2>&1
cat "$OUT/matrix_yuv9.log"
bash "$R/src/run_matrix_yuva10.sh" > "$OUT/matrix_yuva10.log" 2>&1
cat "$OUT/matrix_yuva10.log"
python3 "$R/src/make_sha_manifest.py" | tee "$OUT/sha_manifest.log"
python3 "$R/src/summarize.py" | tee "$OUT/summary.log"
echo 'mem10 run_all complete'
