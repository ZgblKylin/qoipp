#!/usr/bin/env bash
# c99ref14 build/test driver (WSL/Linux, run from anywhere).
# Build artifacts, raw corpora and temporary streams stay in the ignored
# bin/qoi-next-research/ tree. Tracked outputs are small logs/CSV/JSON only.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD_REL="bin/qoi-next-research/build-ref14"
BUILD="$ROOT/$BUILD_REL"
RESULTS="$SCRIPT_DIR/results"
CORE_REL="research/qoi-next/c99ref14"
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

C99="-std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror"
echo "[build] candidate CLI and C tests"
compile_step candidate_qnref "$CC" $C99 "$CORE_REL/qnref.c" -o "$BUILD_REL/qnref"
compile_step geom13_reuse "$CC" $C99 "$CORE_REL/tests/geom13_reuse.c" -o "$BUILD_REL/geom13_reuse"
compile_step negative14 "$CC" $C99 "$CORE_REL/tests/negative14.c" -o "$BUILD_REL/negative14"
compile_step failalloc "$CC" $C99 "$CORE_REL/tests/failalloc.c" -o "$BUILD_REL/failalloc"
compile_step derive14 "$CC" $C99 "$CORE_REL/tools/derive14.c" -o "$BUILD_REL/derive14"
echo "[build] read-only comparator CLIs"
compile_step qnref12 "$CC" $C99 research/qoi-next/c99ref12/qnref.c -o "$BUILD_REL/qnref12"
compile_step qnref799 "$CC" $C99 research/qoi-next/copy799/qnref.c -o "$BUILD_REL/qnref799"
compile_step flagcli12 "$CC" $C99 -I research/qoi-next/c99ref12 bin/qoi-next-research/review-rate13/tests/cli.c -o "$BUILD_REL/flagcli12"
compile_step flagcli799 "$CC" $C99 -I research/qoi-next/copy799 bin/qoi-next-research/review-rate13/tests/cli.c -o "$BUILD_REL/flagcli799"

echo "[count] counted lines"
python3 -B "$SCRIPT_DIR/count_lines.py" "$CORE_REL/qoi_next.h" --functions | tee "$RESULTS/line_count.txt"
python3 -B "$SCRIPT_DIR/count_lines.py" research/qoi-next/copy799/qoi_next.h --functions > "$RESULTS/line_count_copy799.txt"
python3 -B "$SCRIPT_DIR/count_lines.py" research/qoi-next/c99ref12/qoi_next.h --functions > "$RESULTS/line_count_c99ref12.txt"
python3 -B "$SCRIPT_DIR/count_lines.py" bin/qoi-next-research/review-rate13/proto/qoi_next.h --functions > "$RESULTS/line_count_review13_proto.txt"
python3 -B "$SCRIPT_DIR/tools/provenance.py" > "$BUILD/provenance.log"

echo "[test] geom13 reuse 10,592 checks and negative14"
if "$BUILD/geom13_reuse" > "$RESULTS/geom13_reuse_stdout.txt" 2>&1; then echo "exit=0" >> "$RESULTS/geom13_reuse_stdout.txt"; else rc=$?; echo "exit=$rc" >> "$RESULTS/geom13_reuse_stdout.txt"; cat "$RESULTS/geom13_reuse_stdout.txt"; exit 1; fi
if "$BUILD/negative14" > "$RESULTS/negative14_stdout.txt" 2>&1; then echo "exit=0" >> "$RESULTS/negative14_stdout.txt"; else rc=$?; echo "exit=$rc" >> "$RESULTS/negative14_stdout.txt"; cat "$RESULTS/negative14_stdout.txt"; exit 1; fi
if "$BUILD/failalloc" > "$RESULTS/failalloc_stdout.txt" 2>&1; then echo "exit=0" >> "$RESULTS/failalloc_stdout.txt"; else rc=$?; echo "exit=$rc" >> "$RESULTS/failalloc_stdout.txt"; cat "$RESULTS/failalloc_stdout.txt"; exit 1; fi

echo "[sanitizer] ASan+UBSan builds for the C suites"
SAN="-std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wshadow -Werror"
compile_step geom13_reuse_san "$CC" $SAN "$CORE_REL/tests/geom13_reuse.c" -o "$BUILD_REL/geom13_reuse_san"
compile_step negative14_san "$CC" $SAN "$CORE_REL/tests/negative14.c" -o "$BUILD_REL/negative14_san"
compile_step failalloc_san "$CC" $SAN "$CORE_REL/tests/failalloc.c" -o "$BUILD_REL/failalloc_san"
run_san() {
  local name="$1"; shift
  local out="$RESULTS/$name"
  local rc=0
  if ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$@" > "$out" 2>&1; then rc=0; else rc=$?; fi
  echo "exit=$rc" >> "$out"
  if [ "$rc" -ne 0 ]; then cat "$out"; exit 1; fi
}
run_san geom13_reuse_sanitizer.txt "$BUILD/geom13_reuse_san"
run_san negative14_sanitizer.txt "$BUILD/negative14_san"
run_san failalloc_sanitizer.txt "$BUILD/failalloc_san"

if [ "${QN_SKIP_REAL:-0}" = "1" ]; then
  echo "[real] skipped (QN_SKIP_REAL=1)"
  exit 0
fi

echo "[real] full actual/derived real-stream suites"
SUITES="flags rgb rgba i420 video yuva di444 dyuva444p di422 dyuva422p"
JOBS="${QN_REAL_JOBS:-1}"
if [ "$JOBS" -le 1 ]; then
  for s in $SUITES; do
    python3 -B "$SCRIPT_DIR/tests/run_real_tests.py" --suite "$s" > "$BUILD/real_$s.log" 2>&1 || true
  done
else
  printf '%s\n' $SUITES | xargs -P "$JOBS" -I{} bash -c 'python3 -B "$0/tests/run_real_tests.py" --suite "$1" > "$2/real_$1.log" 2>&1' "$SCRIPT_DIR" {} "$BUILD" || true
fi
python3 -B "$SCRIPT_DIR/tests/run_real_tests.py" --merge | tee "$RESULTS/real_summary_stdout.txt"
echo "[done]"
