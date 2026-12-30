#!/bin/bash
# ASan/UBSan real-manifest sample roundtrip for exp20 path A.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/exp20_sampling
B=bin/qoi-next-research/build-exp20-sampling
P=research/qoi-next/perf14
mkdir -p "$B/logs" "$E/results"
gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/real_check_exp20.c" -o "$B/real_check_exp20_san"
OUT="$E/results/real_san.txt"
: > "$OUT"
run_manifest() {
    local mf=$1 yuva=$2 rows=$3
    local id layout stratum category width height raw_path raw_bytes raw_sha
    while IFS=$'\t' read -r id layout stratum category width height raw_path raw_bytes raw_sha; do
        [ -z "$id" ] && continue
        [ "$id" = "id" ] && continue
        ASAN_OPTIONS=detect_leaks=1 "$B/real_check_exp20_san" "$width" "$height" "$yuva" "$raw_path" | tee -a "$OUT"
    done < <(awk -v want="$rows" 'BEGIN { n = split(want, a, ","); for (i = 1; i <= n; i++) keep[a[i]] = 1 } keep[NR] { print }' "$mf")
}
echo "[real ASan/UBSan sample: I420 strat/bear/full320, YUVA strat]" | tee -a "$OUT"
run_manifest "$P/manifests/i420_strat.tsv" 0 "2,5,9,17"
run_manifest "$P/manifests/bear_i420.tsv" 0 "2"
run_manifest "$P/manifests/i420_full320.tsv" 0 "2,161"
run_manifest "$P/manifests/yuva_strat.tsv" 1 "2,5,11,21"
echo "[real ASan/UBSan sample complete]" | tee -a "$OUT"
