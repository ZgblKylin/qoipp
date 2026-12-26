#!/usr/bin/env bash
# Build the round-8 holdout upstream-baseline tool into ignored bin/qoi-next-research/data/round8/build/.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
B="$ROOT/bin/qoi-next-research/data/round8/build"
mkdir -p "$B"
gcc -O2 -std=c99 -DNDEBUG -w -I"$ROOT/third_party" -c "$ROOT/benchmark/qoy_ref.c" -o "$B/qoy_ref.o"
g++ -O2 -std=c++14 -DNDEBUG -w -I"$ROOT/benchmark" -c "$ROOT/benchmark/qoypp_bench_image.cpp" -o "$B/qoypp_bench_image.o"
g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$ROOT/benchmark" -I"$ROOT/include" -I"$ROOT/third_party" \
    "$HERE/baseline.cpp" "$ROOT/benchmark/qoi_ref.cpp" "$B/qoy_ref.o" "$B/qoypp_bench_image.o" -lm -o "$B/holdout_baseline"
echo "[build] ok: $B/holdout_baseline"
