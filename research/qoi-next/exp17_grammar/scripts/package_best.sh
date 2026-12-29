#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
cd "$ROOT"
G=research/qoi-next/exp17_grammar
cp "$G/variants/v2_B_b2r_open.h" "$G/qoi_next_v2_B_b2r_open.h"
cp "$G/variants/v2_B.h" "$G/qoi_next_v2_B.h"
diff -u --label a/research/qoi-next/c99ref16/qoi_next.h --label b/research/qoi-next/exp17_grammar/qoi_next_v2_B_b2r_open.h research/qoi-next/c99ref16/qoi_next.h "$G/qoi_next_v2_B_b2r_open.h" > "$G/qoi_next_v2_B_b2r_open.patch" || true
diff -u --label a/research/qoi-next/c99ref16/qoi_next.h --label b/research/qoi-next/exp17_grammar/qoi_next_v2_B.h research/qoi-next/c99ref16/qoi_next.h "$G/qoi_next_v2_B.h" > "$G/qoi_next_v2_B.patch" || true
rm -rf /tmp/qn17best
mkdir -p /tmp/qn17best/research/qoi-next/c99ref16
cp research/qoi-next/c99ref16/qoi_next.h /tmp/qn17best/research/qoi-next/c99ref16/qoi_next.h
cp "$G/qoi_next_v2_B_b2r_open.patch" /tmp/qn17best/p.patch
(cd /tmp/qn17best && patch -p1 < p.patch >/dev/null)
cmp /tmp/qn17best/research/qoi-next/c99ref16/qoi_next.h "$G/qoi_next_v2_B_b2r_open.h"
echo PATCH_OK
printf '#define QOI_NEXT_IMPLEMENTATION\n#include "research/qoi-next/exp17_grammar/qoi_next_v2_B_b2r_open.h"\nint main(void){return 0;}\n' > bin/qoi-next-research/build-exp17-grammar/smoke_best.c
gcc -O2 -std=c99 -Wall -Wextra -Wshadow -Werror bin/qoi-next-research/build-exp17-grammar/smoke_best.c -o bin/qoi-next-research/build-exp17-grammar/smoke_best
echo STRICT_OK
sha256sum "$G/qoi_next_v2_B_b2r_open.h" "$G/qoi_next_v2_B_b2r_open.patch" "$G/qoi_next_v2_B.h" "$G/qoi_next_v2_B.patch" "$G/variants/v2_D1.h"