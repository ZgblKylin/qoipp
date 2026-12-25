#!/usr/bin/env bash
# Run the isa-opt decode benchmark: same program, CPU5, 25 samples per round,
# R rounds; each variant binary carries its own same-process SSE2 baseline op.
# Env: QN_ISA_BENCH_VARIANTS, QN_ISA_ROUNDS (default "1 2 3"), QN_ISA_SAMPLES (25),
#      QN_ISA_ROUND_PREFIX (default "round"), QN_ISA_CPU (5), QN_ISA_EXTRA_ARGS.
set -uo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_ISA_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-isa-opt}"
OUT="$ROOT/research/qoi-next/isa-opt/results"
CPU="${QN_ISA_CPU:-5}"
SAMPLES="${QN_ISA_SAMPLES:-25}"
ROUNDS="${QN_ISA_ROUNDS:-1 2 3}"
PREFIX="${QN_ISA_ROUND_PREFIX:-round}"
VARIANTS="${QN_ISA_BENCH_VARIANTS:-base_sse2 mssse3_flags mavx2_flags opt_sse2 opt_ssse3 opt_avx2 opt_avx2_d1 opt_avx2_d2}"
mkdir -p "$OUT/logs"
read -r -a ARR <<< "$VARIANTS"
N=${#ARR[@]}
START_UTC=$(date -u +%Y-%m-%dT%H:%M:%SZ)
echo "[run_bench] start=$START_UTC cpu=$CPU samples=$SAMPLES rounds=[$ROUNDS] variants=[$VARIANTS] loadavg=$(cat /proc/loadavg)"
for r in $ROUNDS; do
  DIR="$OUT/${PREFIX}${r}"
  mkdir -p "$DIR"
  OFF=$(( (r - 1) % N ))
  for i in $(seq 0 $((N - 1))); do
    v="${ARR[$(( (i + OFF) % N ))]}"
    bin="$BUILD/$v/isa_bench"
    log="$OUT/logs/${v}_${PREFIX}${r}.log"
    if [ ! -x "$bin" ]; then echo "[run_bench] MISSING $bin"; exit 2; fi
    la0="$(cat /proc/loadavg)"
    t0=$(date -u +%H:%M:%S)
    taskset -c "$CPU" "$bin" --cpu "$CPU" --round "$r" --samples "$SAMPLES" --warmup 3 ${QN_ISA_EXTRA_ARGS:-} --out "$DIR/$v.json" > "$log" 2>&1
    rc=$?
    t1=$(date -u +%H:%M:%S)
    la1="$(cat /proc/loadavg)"
    if [ $rc -ne 0 ]; then echo "[run_bench] FAIL r=$r $v rc=$rc"; tail -20 "$log"; exit 3; fi
    echo "[run_bench] r=$r $v ok $t0-$t1 load=$la0 -> $la1"
  done
done
echo "[run_bench] done loadavg=$(cat /proc/loadavg)"
case "$PREFIX" in
  round) TAG="" ;;
  quiet_round) TAG="quiet_" ;;
  *) TAG="${PREFIX}_" ;;
esac
python3 "$SCRIPT_DIR/summarize.py" --results-dir "$OUT" --pattern "${PREFIX}*/*.json" --out-prefix "$TAG"
