#!/usr/bin/env bash
# Reproduce the round-6 integrate-alpha evidence on WSL (archlinux):
#   builds default -O2 test/bench/interop + scalar/general parity builds,
#   runs the full correctness suite (default, scalar, force-general), the
#   independent Python reference, the integrate-core interop test, three
#   25-sample rounds x three bench suites on CPU6, and summarize.py.
# Usage: bash research/qoi-next/integrate-alpha/run_all.sh
# Note: heavy (several minutes of g++ template compilation and benchmark time).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNIA_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-integrate-alpha}"
CPU="${QNIA_CPU:-6}"
RES="$SCRIPT_DIR/results"
ITEMS="$ROOT/research/qoi-next/alpha/items_alpha.tsv"
mkdir -p "$BUILD" "$RES"

# 1) default builds (test + bench + interop) and scalar/general parity builds
QNIA_BUILD_DIR="$BUILD" bash "$SCRIPT_DIR/build.sh" -O2 all
QNIA_BUILD_DIR="$BUILD/varScalar" bash "$SCRIPT_DIR/build.sh" "-O2 -DQN_LEAN_NO_SIMD" test
QNIA_BUILD_DIR="$BUILD/varGeneral" bash "$SCRIPT_DIR/build.sh" "-O2 -DQN_INT_FORCE_GENERAL=1" test

# 2) correctness: default, scalar-only and force-general builds
taskset -c "$CPU" "$BUILD/integrate_alpha_test" --root "$ROOT" --items "$ITEMS" \
    --out "$RES/verification.json" --dump-ref "$BUILD/ref_dump" > "$RES/verification.log" 2>&1
tail -25 "$RES/verification.log"
taskset -c "$CPU" "$BUILD/varScalar/integrate_alpha_test" --root "$ROOT" --items "$ITEMS" \
    --out "$RES/verification_scalar.json" > "$RES/verification_scalar.log" 2>&1
tail -15 "$RES/verification_scalar.log"
taskset -c "$CPU" "$BUILD/varGeneral/integrate_alpha_test" --root "$ROOT" --items "$ITEMS" \
    --out "$RES/verification_general.json" > "$RES/verification_general.log" 2>&1
tail -15 "$RES/verification_general.log"

# 3) independent pure-Python reference over the dumped canonical streams
python3 "$SCRIPT_DIR/int_ref.py" --manifest "$BUILD/ref_dump/ref_manifest.tsv" \
    --out "$RES/ref_check.json" | tee "$RES/ref_check.log"

# 4) canonical cross-workstream interop with integrate-core (alpha=0 layouts)
taskset -c "$CPU" "$BUILD/integrate_core_interop_test" | tee "$RES/interop_core.log"

# 5) three rounds x {main, alpha, odd} benchmark suites, 25 samples, CPU6
for R in 1 2 3; do
  for S in main alpha odd; do
    taskset -c "$CPU" "$BUILD/integrate_alpha_bench" --suite "$S" --round "$R" --samples 25 --warmup 3 \
      --cpu "$CPU" --root "$ROOT" --items "$ITEMS" --data-dir "$ROOT/bin/qoi-next-research/data" \
      --out "$RES/bench_${S}_r${R}.json" > "$RES/bench_${S}_r${R}.log" 2>&1
    tail -2 "$RES/bench_${S}_r${R}.log"
  done
done

# 6) CSV / JSON rollup
python3 "$SCRIPT_DIR/summarize.py"

# 7) environment / source hashes
ENV="$RES/ENV.txt"
{
  echo "generated_utc=$(date -u +%FT%TZ)"
  echo "host_cpu=$(grep -m1 'model name' /proc/cpuinfo | sed 's/.*: //')"
  echo "nproc=$(nproc)"
  echo "kernel=$(uname -srm)"
  echo "g++=$(g++ --version | head -1)"
  echo "gcc=$(gcc --version | head -1)"
  echo "python3=$(python3 --version)"
  echo "cpu_pinned=$CPU"
  echo "samples=25 warmup=3 rounds=1,2,3 suites=main,alpha,odd"
  echo "build_flags=-O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter (GCC SSE2)"
  echo "loadavg_at_capture=$(cat /proc/loadavg)"
  sha256sum "$SCRIPT_DIR"/qn_int_decode.hpp "$SCRIPT_DIR"/qn_int_encode.hpp "$SCRIPT_DIR"/integrate_alpha_test.cpp \
    "$SCRIPT_DIR"/integrate_alpha_bench.cpp "$SCRIPT_DIR"/integrate_core_interop_test.cpp "$SCRIPT_DIR"/int_ref.py \
    "$SCRIPT_DIR"/summarize.py "$SCRIPT_DIR"/build.sh "$ROOT"/research/qoi-next/integrate-core/qn_canonical.hpp
} > "$ENV"
echo "[run_all] done; results in $RES"
