#!/usr/bin/env bash
# Build the QOI Next candidate benchmark (C++14) against the prototype C99 library.
set -euo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build/bench-b
mkdir -p "$B" research/qoi-next/bench/results
gcc -std=c99 -O2 -DNDEBUG -Wall -Wextra -Iresearch/qoi-next/prototype \
  -c research/qoi-next/prototype/qoi_next_proto.c -o "$B/qoi_next_proto.o"
g++ -std=c++14 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -pthread \
  -Iresearch/qoi-next/prototype -Iinclude -Ibenchmark -isystem third_party \
  research/qoi-next/bench/src/qoi_next_bench.cpp \
  benchmark/bench_image.cpp benchmark/qoypp_bench_image.cpp \
  "$B/qoi_next_proto.o" -llz4 -o "$B/qoi_next_bench"
sha256sum research/qoi-next/prototype/qoi_next_proto.c research/qoi-next/prototype/qoi_next_proto.h \
  "$B/qoi_next_bench" "$B/qoi_next_proto.o" | tee research/qoi-next/bench/results/proto_and_binary.sha256
