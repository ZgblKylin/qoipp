#!/usr/bin/env bash
# verify15: independent recheck of negative14 sanitizer failure and guarded rerun.
set -u
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify15
OUT=research/qoi-next/round15-verify/results
mkdir -p "$B/neg14/tests" "$OUT"
cp research/qoi-next/c99ref14/qoi_next.h "$B/neg14/qoi_next.h"
cp research/qoi-next/c99ref14/tests/negative14.c research/qoi-next/c99ref14/tests/geom13_reuse.c research/qoi-next/c99ref14/tests/failalloc.c "$B/neg14/tests/"
sha256sum research/qoi-next/c99ref14/qoi_next.h "$B/neg14/qoi_next.h"
SAN="-std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wshadow -Werror"
gcc $SAN "$B/neg14/tests/negative14.c" -o "$B/neg14/negative14_before_san" 2>"$B/neg14/compile_before.log"
echo "compile_before rc=$?"
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$B/neg14/negative14_before_san" > "$B/neg14/before_san.out" 2>&1
rc=$?
echo "exit=$rc" >> "$B/neg14/before_san.out"
echo "--- before sanitizer rc=$rc ---"
cat "$B/neg14/before_san.out"
# independent guarded copy: only take v>>i when i<32; still advance bits each iteration
python3 - <<'PY'
src = 'bin/qoi-next-research/build-verify15/neg14/tests/negative14.c'
dst = 'bin/qoi-next-research/build-verify15/neg14/tests/negative14_guarded.c'
t = open(src, 'r', encoding='utf-8').read()
old = 'if (w->bits < sizeof w->b * 8u && ((v >> i) & 1u))'
new = 'if (i < 32 && w->bits < sizeof w->b * 8u && ((v >> i) & 1u))'
assert t.count(old) == 1, t.count(old)
open(dst, 'w', encoding='utf-8').write(t.replace(old, new))
PY
gcc $SAN "$B/neg14/tests/negative14_guarded.c" -o "$B/neg14/negative14_guarded_san" 2>"$B/neg14/compile_guarded.log"
echo "compile_guarded rc=$?"
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$B/neg14/negative14_guarded_san" > "$B/neg14/guarded_san.out" 2>&1
rc=$?
echo "exit=$rc" >> "$B/neg14/guarded_san.out"
echo "--- guarded sanitizer rc=$rc ---"
cat "$B/neg14/guarded_san.out"
# geom13 + failalloc sanitizer on original c99ref14 header/tests
for t in geom13_reuse failalloc; do
  gcc $SAN "$B/neg14/tests/$t.c" -o "$B/neg14/${t}_san" 2>"$B/neg14/compile_${t}_san.log" || { echo "compile $t FAIL"; cat "$B/neg14/compile_${t}_san.log"; continue; }
  ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$B/neg14/${t}_san" > "$B/neg14/${t}_san.out" 2>&1
  rc=$?
  echo "exit=$rc" >> "$B/neg14/${t}_san.out"
  echo "--- $t sanitizer rc=$rc ---"
  tail -3 "$B/neg14/${t}_san.out"
done
