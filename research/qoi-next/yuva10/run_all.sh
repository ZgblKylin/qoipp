#!/usr/bin/env bash
# One-shot reproduction for yuva10 / QNA9 v2 (run inside WSL from the repo worktree).
# Writes research/qoi-next/yuva10/results/ and ignored
# bin/qoi-next-research/build-yuva10/ only.  Reads alpha9 raw/items read-only.
set -euo pipefail
export PYTHONDONTWRITEBYTECODE=1
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${YUVA10_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-yuva10}"
RES="$ROOT/research/qoi-next/yuva10/results"
cd "$ROOT"
mkdir -p "$RES" "$BUILD/logs" "$BUILD/streams"
{
  echo "date_utc: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "uname: $(uname -a)"
  echo "gcc: $(gcc --version | head -1)"; echo "g++: $(g++ --version | head -1)"
  echo "python3: $(python3 --version 2>&1)"
  echo "nproc: $(nproc)"
} > "$RES/ENV.txt"
if [ "${YUVA10_SKIP_BUILD:-0}" != "1" ]; then
  bash "$SCRIPT_DIR/build.sh" > "$BUILD/logs/build.log" 2>&1
  echo "[run_all] build ok"
fi
echo "[run_all] core tests"
"$BUILD/yuva10_test" --out "$RES/verification_core.json" 2>&1 | tee "$RES/verification_core.log"
echo "[run_all] 45-item actual full-stream comparison (QNA9 v2 + regenerated QOY4/QOY3 upstream)"
"$BUILD/yuva10_compare" --root "$ROOT" --items "$ROOT/research/qoi-next/alpha9/items_alpha9.tsv" \
    --results "$RES" --dump "$BUILD/streams" \
    --oracle "$ROOT/bin/qoi-next-research/review-rate9/alpha.csv" 2>&1 | tee "$RES/comparison.log"
echo "[run_all] summary + failure analysis (uses independent Python decoder for Y block attribution)"
python3 "$SCRIPT_DIR/summarize.py" 2>&1 | tee "$RES/summary.log"
echo "[run_all] independent framing/SHA/upstream + pure-Python decode audit (45/45)"
python3 "$SCRIPT_DIR/verify_artifacts.py" 2>&1 | tee "$RES/artifact_audit.log"
