#!/usr/bin/env bash
# Build/run C suites against the eng15 engineering header; outputs in ignored build-eng15/tests.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-eng15
D=research/qoi-next/eng15
mkdir -p "$B/tests" "$B/logs"
CF='-std=c99 -O2 -Wall -Wextra -Wshadow -Wpedantic -Werror'
SF='-std=c99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wall -Wextra -Wshadow -Wpedantic -Werror'
rc=0
for t in geom13_reuse negative14 failalloc
do
  rm -f "$B/tests/$t" "$B/tests/${t}_san"
  if gcc $CF "$D/tests/$t.c" -o "$B/tests/$t" 2> "$B/logs/compile_$t.txt"; then
    "$B/tests/$t" > "$B/tests/$t.out" 2>&1; r=$?; echo "$t O2 rc=$r"; tail -2 "$B/tests/$t.out"; [ $r -eq 0 ] || rc=1
  else echo "$t O2 COMPILE_FAIL"; head -4 "$B/logs/compile_$t.txt"; rc=1; fi
  if gcc $SF "$D/tests/$t.c" -o "$B/tests/${t}_san" 2> "$B/logs/compile_${t}_san.txt"; then
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$B/tests/${t}_san" > "$B/tests/${t}_san.out" 2>&1; r=$?; echo "$t SAN rc=$r"; tail -2 "$B/tests/${t}_san.out"; [ $r -eq 0 ] || rc=1
  else echo "$t SAN COMPILE_FAIL"; head -4 "$B/logs/compile_${t}_san.txt"; rc=1; fi
done
cp "$B/tests/geom13_reuse.out" "$D/results/geom13_eng15_stdout.txt"
cp "$B/tests/negative14.out" "$D/results/negative14_eng15_stdout.txt"
cp "$B/tests/failalloc.out" "$D/results/failalloc_eng15_stdout.txt"
cp "$B/tests/geom13_reuse_san.out" "$D/results/geom13_eng15_san.txt"
cp "$B/tests/negative14_san.out" "$D/results/negative14_eng15_san.txt"
cp "$B/tests/failalloc_san.out" "$D/results/failalloc_eng15_san.txt"
echo "tests rc=$rc"
exit $rc
