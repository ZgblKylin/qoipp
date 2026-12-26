#!/usr/bin/env bash
# One-shot reproduction for alpha9 (run inside WSL from the repo worktree).
# Prerequisite if ignored build-alpha9 raw was cleaned:
#   (Windows Python with Pillow+numpy)
#   python research/qoi-next/alpha9/rebuild_alpha_corpus.py
#   python research/qoi-next/alpha9/prepare_alpha9_items.py
# This script never touches tracked files outside research/qoi-next/alpha9/.
# Writes only research/qoi-next/alpha9/results/ and bin/qoi-next-research/build-alpha9/.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="$ROOT/bin/qoi-next-research/build-alpha9"
RES="$ROOT/research/qoi-next/alpha9/results"
cd "$ROOT"
mkdir -p "$RES" "$BUILD"
if [ ! -f "$ROOT/research/qoi-next/alpha9/items_alpha9.tsv" ] || [ ! -f "$BUILD/round3_alpha_rebuild/manifest.json" ]; then
  echo "[run_all] raw/manifest missing: run on Windows Python first:" >&2
  echo "  python research/qoi-next/alpha9/rebuild_alpha_corpus.py" >&2
  echo "  python research/qoi-next/alpha9/prepare_alpha9_items.py" >&2
  exit 2
fi
if [ "${QNA9_SKIP_BUILD:-0}" != "1" ]; then
  {
    echo "date_utc: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "uname: $(uname -a)"
    echo "gcc: $(gcc --version | head -1)"; echo "g++: $(g++ --version | head -1)"
    echo "python3: $(python3 --version 2>&1)"
    echo "cpu: $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ //')"
    echo "nproc: $(nproc)"; echo "loadavg: $(cat /proc/loadavg)"
  } > "$RES/ENV.txt"
  bash "$SCRIPT_DIR/build.sh" > "$BUILD/logs/build.log" 2>&1
  echo "[run_all] build ok"
fi
echo "[run_all] core tests $(cat /proc/loadavg)"
taskset -c 3 "$BUILD/alpha9_test" --out "$RES/verification_core.json" | tee "$RES/verification_core.log"
echo "[run_all] full-stream comparison (45 items x {candidate, upstream})"
"$BUILD/alpha9_compare" --root "$ROOT" --items "$ROOT/research/qoi-next/alpha9/items_alpha9.tsv" \
    --results "$RES" --dump "$BUILD/streams" | tee "$RES/comparison.log"
echo "[run_all] independent artifact SHA/framing audit"
python3 "$SCRIPT_DIR/verify_artifacts.py" | tee "$RES/artifact_sha_check.log"
python3 "$SCRIPT_DIR/summarize_alpha9.py" | tee "$RES/summary.log"
