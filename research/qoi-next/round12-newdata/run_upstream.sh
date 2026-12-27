#!/usr/bin/env bash
# Round12 natural holdout: actual upstream QOI RGBA32 and QOY4 baselines on the 4 frozen items.
# Read-only reuse of round9-newdata/baseline_alpha.cpp; all build/streams under ignored round12 build dir.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
cd "$ROOT"
B="$ROOT/bin/qoi-next-research/build-round12-newdata"
R9="$ROOT/research/qoi-next/round9-newdata"
mkdir -p "$B/build" "$B/upstream_streams"
gcc -O2 -std=c99 -DNDEBUG -w -I"$ROOT/third_party" -c "$ROOT/benchmark/qoy_ref.c" -o "$B/build/qoy_ref.o"
g++ -O2 -std=c++14 -DNDEBUG -w -I"$ROOT/benchmark" -c "$ROOT/benchmark/qoypp_bench_image.cpp" -o "$B/build/qoypp_bench_image.o"
g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$ROOT/benchmark" -I"$ROOT/include" -I"$ROOT/third_party" \
    "$R9/baseline_alpha.cpp" "$ROOT/benchmark/qoi_ref.cpp" "$B/build/qoy_ref.o" "$B/build/qoypp_bench_image.o" -lm -o "$B/build/alpha_baseline"
(g++ --version | head -1; echo build='-O2 -std=c++14 / gcc -O2 -std=c99'; date -Is) > "$B/build/upstream_ENV.txt"
"$B/build/alpha_baseline" --tsv "$B/newdata_items.tsv" --out "$B/upstream_raw.csv" --stream-dir "$B/upstream_streams" > "$B/upstream_baseline.log" 2>&1
cat "$B/upstream_raw.csv"
