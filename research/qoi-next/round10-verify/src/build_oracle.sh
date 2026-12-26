#!/usr/bin/env bash
# Build verify10 oracle (independent Round-9 recomputation).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../../.." && pwd)"
cd "$ROOT"
B=bin/qoi-next-research/round10-verify/build
S=research/qoi-next/round10-verify/src
mkdir -p "$B"
gcc -O2 -Ibenchmark -Ithird_party -c benchmark/qoy_ref.c -o "$B/qoy_ref.o"
g++ -std=c++20 -O2 -Ibenchmark -Ithird_party -c benchmark/qoi_ref.cpp -o "$B/qoi_ref.o"
g++ -std=c++20 -O2 -Ibenchmark -Ithird_party -c benchmark/qoypp_bench_image.cpp -o "$B/qoypp_bench_image.o"
g++ -std=c++20 -O2 -Wall -Wextra -Ibenchmark -Ithird_party -o "$B/verify10_oracle" "$S/verify10_oracle.cpp" "$B/qoy_ref.o" "$B/qoi_ref.o" "$B/qoypp_bench_image.o"
echo BUILD_OK
