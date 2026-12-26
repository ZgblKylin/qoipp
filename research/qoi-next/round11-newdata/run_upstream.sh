#!/usr/bin/env bash
# Round11 newdata: compile/run upstream QOI RGBA32 and QOY4 actual full-stream baselines on the 25 frozen items.
# Read-only reuse of research/qoi-next/round9-newdata/baseline_alpha.cpp and upstream benchmark sources.
# All objects, binaries, streams and logs go under ignored bin/qoi-next-research/build-round11-newdata.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
cd "$ROOT"
B="$ROOT/bin/qoi-next-research/build-round11-newdata"
R9="$ROOT/research/qoi-next/round9-newdata"
mkdir -p "$B/build" "$B/upstream_streams"
gcc -O2 -std=c99 -DNDEBUG -w -I"$ROOT/third_party" -c "$ROOT/benchmark/qoy_ref.c" -o "$B/build/qoy_ref.o"
g++ -O2 -std=c++14 -DNDEBUG -w -I"$ROOT/benchmark" -c "$ROOT/benchmark/qoypp_bench_image.cpp" -o "$B/build/qoypp_bench_image.o"
g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$ROOT/benchmark" -I"$ROOT/include" -I"$ROOT/third_party" \
    "$R9/baseline_alpha.cpp" "$ROOT/benchmark/qoi_ref.cpp" "$B/build/qoy_ref.o" "$B/build/qoypp_bench_image.o" -lm -o "$B/build/alpha_baseline"
(g++ --version | head -1; echo build='-O2 -std=c++14 / gcc -O2 -std=c99'; date -Is) > "$B/build/upstream_ENV.txt"
"$B/build/alpha_baseline" --tsv "$B/newdata_items.tsv" --out "$B/upstream_raw.csv" --stream-dir "$B/upstream_streams" > "$B/upstream_baseline.log" 2>&1
tail -3 "$B/upstream_baseline.log"
