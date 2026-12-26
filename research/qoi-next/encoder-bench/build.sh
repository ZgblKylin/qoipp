#!/usr/bin/env bash
# Build the round-6 encoder-bench: dict-tiers none encoder + lean-hot encoder +
# LZ4 Frame level 0 reference, in one process.  Writes only to
# bin/qoi-next-research/build-encoder-bench/.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
build="${QNE_BUILD_DIR:-$root/bin/qoi-next-research/build-encoder-bench}"
opt="${QNE_OPT:--O2}"
cxx="${CXX:-g++}"
mkdir -p "$build"
{
  echo "date_utc: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "uname: $(uname -a)"
  echo "g++: $($cxx --version | head -1)"
  echo "cpu: $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ *//')"
  echo "nproc: $(nproc)"
  echo "build: $opt -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter (SSE2 baseline)"
  echo "lz4_header: $(grep -m1 '#define LZ4_VERSION_STRING' /usr/include/lz4.h | tr -s ' ')"
  echo "sources_sha256:"
  sha256sum "$here/encoder_bench.cpp" \
    "$root/research/qoi-next/dict-tiers/qn_dt_encode.hpp" \
    "$root/research/qoi-next/dict-tiers/qn_dt_decode.hpp" \
    "$root/research/qoi-next/dict-tiers/qn_dt_hash.hpp" \
    "$root/research/qoi-next/lean-hot/qn_lean_encode.hpp" \
    "$root/research/qoi-next/lean-hot/qn_lean_decode.hpp"
} > "$build/meta.txt"
FLAGSTR="$opt -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter (SSE2 baseline; dict-tiers none + lean-hot + LZ4 Frame level 0)"
"$cxx" $opt -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter \
  -I "$root/research/qoi-next/lean-hot" -I "$root/research/qoi-next/dict-tiers" \
  -I "$root/benchmark" -I "$root/include" \
  -DQNE_BUILD_FLAGS="\"$FLAGSTR\"" \
  "$here/encoder_bench.cpp" "$root/benchmark/bench_image.cpp" "$root/benchmark/qoypp_bench_image.cpp" \
  -llz4 -lm -o "$build/encoder_bench" 2>&1 | tee "$build/compile.log"
echo "build: $build/encoder_bench ($(sha256sum "$build/encoder_bench" | cut -d' ' -f1))" | tee -a "$build/compile.log"