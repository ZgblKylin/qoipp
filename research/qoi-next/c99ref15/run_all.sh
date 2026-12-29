#!/usr/bin/env bash
# c99ref15 build/test driver (WSL/Linux, run from anywhere).
# Build artifacts, raw corpora and scratch streams stay under ignored
# bin/qoi-next-research/build-ref15. Tracked outputs are small logs/JSON/CSV.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD_REL="bin/qoi-next-research/build-ref15"
BUILD="$ROOT/$BUILD_REL"
RESULTS="$SCRIPT_DIR/results"
CORE_REL="research/qoi-next/c99ref15"
CC="${CC:-gcc}"
mkdir -p "$BUILD" "$RESULTS"
cd "$ROOT"

compile_step() {
  local name="$1"; shift
  local log="$BUILD/compile_$name.log"
  local rc=0
  if "$@" 2>"$log"; then rc=0; else rc=$?; fi
  { printf '$ %s\n' "$*"; printf 'rc=%d\n' "$rc"; cat "$log"; } > "$RESULTS/compile_$name.txt"
  if [ "$rc" -ne 0 ]; then cat "$RESULTS/compile_$name.txt"; exit 1; fi
}

run_test() {
  local name="$1"; shift
  local out="$RESULTS/$name"
  local rc=0
  if "$@" > "$out" 2>&1; then rc=0; else rc=$?; fi
  echo "exit=$rc" >> "$out"
  if [ "$rc" -ne 0 ]; then cat "$out"; exit 1; fi
}

run_san() {
  local name="$1"; shift
  local out="$RESULTS/$name"
  local rc=0
  if ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$@" > "$out" 2>&1; then rc=0; else rc=$?; fi
  echo "exit=$rc" >> "$out"
  if [ "$rc" -ne 0 ]; then cat "$out"; exit 1; fi
}

C99="-std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror"
echo "[build] c99ref15 CLI and C tests (strict C99, zero warnings)"
compile_step qnref15 "$CC" $C99 "$CORE_REL/qnref.c" -o "$BUILD_REL/qnref15"
compile_step geom13_reuse "$CC" $C99 "$CORE_REL/tests/geom13_reuse.c" -o "$BUILD_REL/geom13_reuse15"
compile_step negative14 "$CC" $C99 "$CORE_REL/tests/negative14.c" -o "$BUILD_REL/negative15"
compile_step failalloc "$CC" $C99 "$CORE_REL/tests/failalloc.c" -o "$BUILD_REL/failalloc15"
echo "[build] extra const-qualification check (-Wcast-qual)"
compile_step const_qual "$CC" $C99 -Wcast-qual "$CORE_REL/qnref.c" -o "$BUILD_REL/qnref15_castqual"
echo "[build] comparator CLI (c99ref14) and flags CLI (both headers)"
compile_step qnref14 "$CC" $C99 research/qoi-next/c99ref14/qnref.c -o "$BUILD_REL/qnref14"
compile_step flagcli14 "$CC" $C99 -I research/qoi-next/c99ref14 bin/qoi-next-research/review-rate13/tests/cli.c -o "$BUILD_REL/flagcli14"
compile_step flagcli15 "$CC" $C99 -I research/qoi-next/c99ref15 bin/qoi-next-research/review-rate13/tests/cli.c -o "$BUILD_REL/flagcli15"

echo "[count] counted lines and provenance"
python3 -B "$SCRIPT_DIR/count_lines.py" "$CORE_REL/qoi_next.h" --functions | tee "$RESULTS/line_count.txt"
python3 -B "$SCRIPT_DIR/tools/provenance.py" > "$BUILD/provenance.log"

echo "[test] C suites (O2)"
run_test geom13_reuse_stdout.txt "$BUILD_REL/geom13_reuse15"
run_test negative14_stdout.txt "$BUILD_REL/negative15"
run_test failalloc_stdout.txt "$BUILD_REL/failalloc15"

echo "[sanitizer] ASan+UBSan builds for the C suites"
SAN="-std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wshadow -Werror"
compile_step geom13_reuse_san "$CC" $SAN "$CORE_REL/tests/geom13_reuse.c" -o "$BUILD_REL/geom13_reuse15_san"
compile_step negative14_san "$CC" $SAN "$CORE_REL/tests/negative14.c" -o "$BUILD_REL/negative15_san"
compile_step failalloc_san "$CC" $SAN "$CORE_REL/tests/failalloc.c" -o "$BUILD_REL/failalloc15_san"
run_san geom13_reuse_sanitizer.txt "$BUILD_REL/geom13_reuse15_san"
run_san negative14_sanitizer.txt "$BUILD_REL/negative15_san"
run_san failalloc_sanitizer.txt "$BUILD_REL/failalloc15_san"

echo "[flags] c99ref15 vs c99ref14 accepted header flags"
"$BUILD_REL/flagcli14" flags > "$RESULTS/flags14.txt"
"$BUILD_REL/flagcli15" flags > "$RESULTS/flags15.txt"
if cmp -s "$RESULTS/flags14.txt" "$RESULTS/flags15.txt"; then
  { echo "accepted flags identical to c99ref14"; cat "$RESULTS/flags15.txt"; echo "exit=0"; } > "$RESULTS/flags14_vs_15.txt"
else
  echo "flag outputs differ" | tee "$RESULTS/flags14_vs_15.txt"; exit 1
fi

echo "[streams] CRC vs zlib (1288), fixed 29, YUVA119"
run_test streams_stdout.txt python3 -B "$SCRIPT_DIR/tests/test_streams.py"

if [ "${QN_SKIP_REAL:-0}" = "1" ]; then
  echo "[real] skipped (QN_SKIP_REAL=1)"
  echo "[done]"
  exit 0
fi

echo "[real] 646 old-layout actual streams vs c99ref14 (bytes + decode)"
run_test real_compare_stdout.txt python3 -B "$SCRIPT_DIR/tests/compare_real15.py"
echo "[done]"
