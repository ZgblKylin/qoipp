#!/usr/bin/env bash
# Reproduce the tiers-fast validation + main measurements (bash, WSL x86-64).
# Usage: research/qoi-next/tiers-fast/run_all.sh [--all]
#   default: build, run tests, official 25-sample 7-scenario bench, summary, E2b cross-check
#   --all  : also run the 25-sample photo repeat and 51-sample photo stability run
# Writes only research/qoi-next/tiers-fast/results/ and bin/qoi-next-research/build-tiers/.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
cd "$ROOT"
RES="$ROOT/research/qoi-next/tiers-fast/results"
BUILD="$ROOT/bin/qoi-next-research/build-tiers"
mkdir -p "$RES"

# 1) Main build: g++ -O2 (SSE2 baseline, no -march), -DQNT_SIMD_DISPATCH=1 default.
bash "$SCRIPT_DIR/build.sh" -O2 all

# 2) Correctness / E2b validation suite (expects "9925 checks, 0 failures").
"$BUILD/tier_codec_test"

# 3) Official 25-sample main benchmark on CPU1 (hotpath uses CPU2).
taskset -c 1 "$BUILD/tier_bench" --cpu 1 --samples 25 --warmup 3 \
    --scenarios photo/nv12,photo/i420,photo/rgb24,ui/nv12,noise/nv12,real/win_img28/nv12,real/win_img28/i420 \
    --out "$RES/bench_tiers.json"
python3 "$SCRIPT_DIR/summarize.py" "$RES/bench_tiers.json"
python3 "$SCRIPT_DIR/crosscheck_e2b.py"

if [ "${1:-}" = "--all" ]; then
  # 4) Stability repeats for the central photo scenarios.
  taskset -c 1 "$BUILD/tier_bench" --cpu 1 --samples 25 --warmup 3 \
      --scenarios photo/nv12,photo/i420 --out "$RES/bench_tiers_photo_repeat.json"
  taskset -c 1 "$BUILD/tier_bench" --cpu 1 --samples 51 --warmup 3 \
      --scenarios photo/nv12,photo/i420 --out "$RES/bench_tiers_photo_long51.json"
  python3 "$SCRIPT_DIR/summarize.py" "$RES/bench_tiers_photo_repeat.json"
  python3 "$SCRIPT_DIR/summarize.py" "$RES/bench_tiers_photo_long51.json"
fi

# Optional dispatch ablation (not run by default; separate build dir under build-tiers/):
#   QNT_BUILD_DIR=$ROOT/bin/qoi-next-research/build-tiers/var1 \
#     bash research/qoi-next/tiers-fast/build.sh "-O2 -DQNT_SIMD_DISPATCH=1" bench
#   for N in 0 1 2 3; do QNT_BUILD_DIR=... bash build.sh "-O2 -DQNT_SIMD_DISPATCH=$N" bench; \
#     taskset -c 1 .../tier_bench --samples 12 --warmup 2 --scenarios photo/nv12 --out ...; done
echo "[run_all] done"
