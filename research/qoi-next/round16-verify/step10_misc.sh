#!/bin/bash
set -uo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16; V=research/qoi-next/round16-verify; E=research/qoi-next/c99ref16
printf 'XXXXX' > "$B/badmagic5.qnc"
printf 'XXXX' > "$B/badmagic4.qnc"
printf 'QNC3' > "$B/goodmagic4.qnc"
echo 'C decoder on short/bad-magic headers:'
for f in badmagic5 badmagic4 goodmagic4; do printf '%s -> ' "$f"; "$B/decode_cli" "$B/$f.qnc"; done
python3 - <<'PY'
import importlib.util
so=importlib.util.spec_from_file_location('q','research/qoi-next/qnc3-spec16/qnc3_decode.py'); m=importlib.util.module_from_spec(so); so.loader.exec_module(m)
for name,data in [('badmagic5',b'XXXXX'),('badmagic4',b'XXXX'),('goodmagic4',b'QNC3')]:
    try: m.decode(data); r='OK'
    except m.DecodeError as e: r=e.code
    print('python', name, '->', r)
PY
echo '== header-only object static writable audit =='
printf '#define QOI_NEXT_IMPLEMENTATION\n#include "qoi_next.h"\n' > "$V/header_only.c"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -c "$V/header_only.c" -o "$B/obj/header_only.o"
echo 'nm data/bss symbols from header-only object:'
nm -a "$B/obj/header_only.o" | grep -E ' [bBdD] ' || echo 'none'
echo 'const table symbols:'; nm -a "$B/obj/header_only.o" | grep -E ' [rR] ' | head
size -A "$B/obj/header_only.o" | grep -E '\.data|\.bss|\.rodata'
sha256sum research/qoi-next/qnc3-spec16/qnc3_decode.py research/qoi-next/qnc3-spec16/crosscheck_ref.py research/qoi-next/qnc3-spec16/crosscheck_results.json research/qoi-next/qnc3-spec16/validation.json research/qoi-next/qnc3-spec16/BUILD_INFO.json