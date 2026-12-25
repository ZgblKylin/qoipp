#!/usr/bin/env bash
# One-shot reproduction for the round-5 alpha workflow (run inside WSL):
#   build -> correctness/parity test (SIMD + scalar-only build) -> 3 timed
#   rounds on CPU3 (25 samples, warmup 3) -> independent Python reference ->
#   summary tables.
#
# Env overrides:
#   QNA_SKIP_BUILD=1  QNA_SKIP_TEST=1  QNA_SKIP_BENCH=1  QNA_SKIP_REF=1
#   QNA_SAMPLES=25  QNA_WARMUP=3
# Writes only research/qoi-next/alpha/results/ and
# bin/qoi-next-research/build-alpha/.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="$ROOT/bin/qoi-next-research/build-alpha"
RES="$ROOT/research/qoi-next/alpha/results"
SAMPLES="${QNA_SAMPLES:-25}"
WARMUP="${QNA_WARMUP:-3}"
mkdir -p "$RES" "$BUILD"
cd "$ROOT"
if [ ! -f "$ROOT/research/qoi-next/alpha/items_alpha.tsv" ]; then
  python3 "$SCRIPT_DIR/prepare_items.py" > "$BUILD/prepare_items.log" 2>&1
fi

if [ "${QNA_SKIP_BUILD:-0}" != "1" ]; then
  {
    echo "date_utc: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "uname: $(uname -a)"
    echo "gcc: $(gcc --version | head -1)"
    echo "g++: $(g++ --version | head -1)"
    echo "python3: $(python3 --version 2>&1)"
    echo "cpu: $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ //')"
    echo "nproc: $(nproc)"
    echo "loadavg_at_build: $(cat /proc/loadavg)"
    echo "build: -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter (SSE2 baseline; scalar variant -DQN_LEAN_NO_SIMD)"
    echo "prototype: research/qoi-next/prototype/qoi_next_proto.c (untouched, compiled -O2 -std=c99)"
  } > "$RES/ENV.txt"
  bash "$SCRIPT_DIR/build.sh" -O2 all > "$BUILD/build.log" 2>&1
  QNA_BUILD_DIR="$BUILD/varScalar" bash "$SCRIPT_DIR/build.sh" "-O2 -DQN_LEAN_NO_SIMD" test > "$BUILD/build_scalar.log" 2>&1
  echo "[run_all] build ok"
fi

if [ "${QNA_SKIP_TEST:-0}" != "1" ]; then
  echo "[run_all] test (SIMD build) loadavg=$(cat /proc/loadavg)"
  taskset -c 3 "$BUILD/alpha_codec_test" --root "$ROOT" --items "$ROOT/research/qoi-next/alpha/items_alpha.tsv" \
      --out "$RES/verification.json" --dump-ref "$BUILD/ref_dump" | tee "$RES/verification.log"
  echo "[run_all] test (scalar-only build) loadavg=$(cat /proc/loadavg)"
  taskset -c 3 "$BUILD/varScalar/alpha_codec_test" --root "$ROOT" --items "$ROOT/research/qoi-next/alpha/items_alpha.tsv" \
      --out "$RES/verification_scalar.json" | tee "$RES/verification_scalar.log"
fi

if [ "${QNA_SKIP_BENCH:-0}" != "1" ]; then
  for R in 1 2 3; do
    echo "[run_all] round$R loadavg=$(cat /proc/loadavg)"
    EXTRA=()
    if [ "$R" = "1" ]; then EXTRA=(--dump-dir "$BUILD/ref_corpus"); fi
    taskset -c 3 "$BUILD/alpha_bench" --root "$ROOT" --items "$ROOT/research/qoi-next/alpha/items_alpha.tsv" \
        --cpu 3 --round "$R" --samples "$SAMPLES" --warmup "$WARMUP" "${EXTRA[@]}" \
        --out "$RES/round$R.json" > "$RES/round$R.log" 2>&1
    tail -1 "$RES/round$R.log"
  done
fi

if [ "${QNA_SKIP_REF:-0}" != "1" ]; then
  if [ -f "$BUILD/ref_dump/ref_manifest.tsv" ]; then
    python3 "$SCRIPT_DIR/alpha_ref.py" --manifest "$BUILD/ref_dump/ref_manifest.tsv" --out "$RES/ref_check_test.json" > "$RES/ref_check_test.log" 2>&1
    tail -1 "$RES/ref_check_test.log"
  fi
  if [ -f "$BUILD/ref_corpus/ref_manifest.tsv" ]; then
    python3 "$SCRIPT_DIR/alpha_ref.py" --manifest "$BUILD/ref_corpus/ref_manifest.tsv" --out "$RES/ref_check_corpus.json" > "$RES/ref_check_corpus.log" 2>&1
    tail -1 "$RES/ref_check_corpus.log"
  fi
fi

python3 "$SCRIPT_DIR/summarize_alpha.py"
