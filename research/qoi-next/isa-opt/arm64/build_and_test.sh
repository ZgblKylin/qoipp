#!/usr/bin/env bash
# AArch64 functional cross-build + QEMU run for the isa-opt (lean-hot) header.
# Compile lean-hot correctness test and minimal decode driver with
#   aarch64-linux-gnu-g++ -O2 -DNDEBUG -std=c++14 -mcpu=cortex-a76 -static
# and run under QEMU_CPU=cortex-a76. QEMU results are CORRECTNESS ONLY: no
# performance, cycle, instruction-count or code-generation conclusions.
# Env: QN_ISA_ARM64_RUN_FULL=1|0 (default 1), QN_ISA_ARM64_TIMEOUT (default 1800),
#      QN_ISA_ARM64_CPU (default cortex-a76).
set -uo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../../.." && pwd)"
BUILD="${QN_ISA_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-isa-opt}/arm64"
LOGS="$SCRIPT_DIR/logs"
ISO="$ROOT/research/qoi-next/isa-opt"
CPU="${QN_ISA_ARM64_CPU:-cortex-a76}"
RUN_FULL="${QN_ISA_ARM64_RUN_FULL:-1}"
TIMEOUT="${QN_ISA_ARM64_TIMEOUT:-1800}"
CXX="${ARM64_CXX:-aarch64-linux-gnu-g++}"
mkdir -p "$BUILD/include" "$BUILD/ref" "$LOGS"
cp "$ISO/qn_isa_decode.hpp" "$BUILD/include/qn_lean_decode.hpp"
if [ ! -f "$BUILD/ref/qn_lean_ref_decode.hpp" ]; then
  sed -e "s/QN_LEAN_DECODE_HPP/QN_LEAN_REF_DECODE_HPP/g" -e "s/\bqnlean\b/qnlean_ref/g" "$ROOT/research/qoi-next/lean-tiers/qn_lean_decode.hpp" > "$BUILD/ref/qn_lean_ref_decode.hpp"
  sed -e "s/QN_LEAN_ENCODE_HPP/QN_LEAN_REF_ENCODE_HPP/g" -e "s/\bqnlean\b/qnlean_ref/g" -e "s|#include \"qn_lean_decode.hpp\"|#include \"qn_lean_ref_decode.hpp\"|" "$ROOT/research/qoi-next/lean-tiers/qn_lean_encode.hpp" > "$BUILD/ref/qn_lean_ref_encode.hpp"
fi
FLAGS=(-O2 -DNDEBUG -std=c++14 "-mcpu=$CPU" -static -Wall -Wextra -Wno-unused-parameter)
INC=(-I"$BUILD/include" -I"$ISO" -I"$BUILD/ref" -I"$ROOT/benchmark" -I"$ROOT/include")
echo "== ARM64 build $(date -u +%Y-%m-%dT%H:%M:%SZ) CPU=$CPU ==" | tee "$LOGS/build.log"
"$CXX" --version | head -1 | tee -a "$LOGS/build.log"
sha256sum "$ISO/qn_isa_decode.hpp" "$BUILD/include/qn_lean_decode.hpp" | tee -a "$LOGS/build.log"
echo "-- compile minimal driver --" | tee -a "$LOGS/build.log"
if "$CXX" "${FLAGS[@]}" "${INC[@]}" "$ISO/arm64_min_driver.cpp" -lm -o "$BUILD/arm64_min_driver" 2> "$LOGS/compile_min.log"; then
  echo "PASS compile arm64_min_driver" | tee -a "$LOGS/build.log"
else
  echo "FAIL compile arm64_min_driver" | tee -a "$LOGS/build.log"; tail -30 "$LOGS/compile_min.log"; exit 1
fi
echo "-- compile full lean-hot correctness suite --" | tee -a "$LOGS/build.log"
if "$CXX" "${FLAGS[@]}" "${INC[@]}" "$ISO/isa_codec_test.cpp" "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" -lm -o "$BUILD/isa_codec_test" 2> "$LOGS/compile_full.log"; then
  echo "PASS compile isa_codec_test" | tee -a "$LOGS/build.log"
else
  echo "FAIL compile isa_codec_test" | tee -a "$LOGS/build.log"; tail -30 "$LOGS/compile_full.log"; exit 1
fi
for b in arm64_min_driver isa_codec_test; do
  bin="$BUILD/$b"; [ -x "$bin" ] || continue
  { file "$bin"; sha256sum "$bin"; stat -c "size_bytes=%s" "$bin"; readelf -h "$bin" | grep -E "Class:|Data:|Machine:|Type:"; if readelf -l "$bin" | grep -q "Requesting program interpreter"; then echo "PT_INTERP present: dynamic"; else echo "no PT_INTERP: statically linked"; fi; } | tee "$LOGS/binary_$b.txt"
done
FAIL=0
run_one() {
  local name="$1"; shift
  local out="$LOGS/$name.stdout.log" err="$LOGS/$name.stderr.log" rc=0
  local t0 t1
  t0=$(date +%s)
  ( cd "$ROOT" && timeout --foreground "${TIMEOUT}s" env QEMU_CPU="$CPU" "$@" ) > "$out" 2> "$err"
  rc=$?
  t1=$(date +%s)
  echo "== run $name QEMU_CPU=$CPU rc=$rc elapsed_s=$((t1-t0)) ==" | tee -a "$LOGS/runs.log"
  tail -5 "$out" | tee -a "$LOGS/runs.log"
  if [ -s "$err" ]; then echo "[stderr non-empty: see $err]"; tail -5 "$err"; fi
  [ $rc -eq 0 ] || FAIL=1
}
: > "$LOGS/runs.log"
echo "== run minimal AArch64 driver (QEMU_CPU=$CPU) =="
run_one min "$BUILD/arm64_min_driver"
if [ "$RUN_FULL" = "1" ]; then
  echo "== run full lean-hot correctness suite under QEMU_CPU=$CPU (may take minutes) =="
  run_one full "$BUILD/isa_codec_test"
fi
if [ $FAIL -eq 0 ]; then echo "RESULT: PASS (QEMU functional correctness only; no performance claims)"; else echo "RESULT: FAIL"; fi
exit $FAIL
