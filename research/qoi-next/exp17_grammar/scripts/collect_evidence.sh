#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
cd "$ROOT"
R=research/qoi-next/exp17_grammar/results
B=bin/qoi-next-research/build-exp17-grammar
./"$B/tests_v2" > "$R/tests_o2.log" 2>&1
./"$B/tests_v2_san" > "$R/tests_san.log" 2>&1
python3 -B research/qoi-next/exp17_grammar/scripts/validate_tsv.py "$R/bench" "$R/bench_san" > "$R/tsv_validation.log" 2>&1
python3 -B research/qoi-next/exp17_grammar/scripts/count_stats.py research/qoi-next/c99ref16/qoi_next.h research/qoi-next/exp17_grammar/qoi_next_v2.h > "$R/count_stats.log" 2>&1
(cd research/qoi-next/exp17_grammar/scripts && python3 -B fn_delta.py ../../c99ref16/qoi_next.h ../qoi_next_v2.h) > "$R/fn_delta.log" 2>&1 || true
echo OLD_16x1_ALL5: > "$R/b2r_probe.log"
"$B/b2r_old" >> "$R/b2r_probe.log" 2>&1
echo NEW_16x1_ALL5: >> "$R/b2r_probe.log"
"$B/b2r_clean" >> "$R/b2r_probe.log" 2>&1
sha256sum research/qoi-next/exp17_grammar/qoi_next_v2.h research/qoi-next/exp17_grammar/qoi_next_v2.patch research/qoi-next/exp17_grammar/tests/tests_v2.c research/qoi-next/exp17_grammar/tests/bench_v2.c research/qoi-next/exp17_grammar/scripts/*.py research/qoi-next/exp17_grammar/scripts/*.sh > "$R/sha256_inputs.txt"
cat "$R/tests_o2.log" "$R/tests_san.log" "$R/b2r_probe.log"
tail -3 "$R/tsv_validation.log"
cat "$R/count_stats.log"
cat "$R/fn_delta.log"