#!/usr/bin/env bash
# Round-6 qoy4-bench one-shot: build, 3 rounds pinned to CPU4, summarize.
set -euo pipefail
SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT=$(cd "$SCRIPT_DIR/../../.." && pwd)
BUILD_DIR=${QOY4_BUILD_DIR:-"$ROOT/bin/qoi-next-research/build-qoy4-bench"}
RESULT_DIR=${QOY4_RESULT_DIR:-"$SCRIPT_DIR/results"}
mkdir -p "$BUILD_DIR/logs" "$RESULT_DIR"
bash "$SCRIPT_DIR/build.sh"
CPU=${QOY4_CPU:-4}
SAMPLES=${QOY4_SAMPLES:-25}
WARMUP=${QOY4_WARMUP:-3}
INSTR=${QOY4_INSTR_SAMPLES:-5}
ROUNDS=${QOY4_ROUNDS:-3}
for r in $(seq 1 "$ROUNDS"); do
  echo "=== round $r (cpu=$CPU samples=$SAMPLES warmup=$WARMUP instr=$INSTR) ==="
  taskset -c "$CPU" "$BUILD_DIR/bench_qoy4" --root "$ROOT" --items "$ROOT/research/qoi-next/alpha/items_alpha.tsv" \
    --out "$RESULT_DIR/round$r.json" --round "$r" --samples "$SAMPLES" --warmup "$WARMUP" \
    --instr-samples "$INSTR" --cpu "$CPU" 2>&1 | tee "$BUILD_DIR/logs/round$r.log"
done
python3 "$SCRIPT_DIR/summarize.py"
