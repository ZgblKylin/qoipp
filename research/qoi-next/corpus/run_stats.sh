#!/usr/bin/env bash
# Build and run the round-3 corpus baseline statistics (WSL/Linux gcc/g++).
# Writes build artifacts only under bin/qoi-next-research/data/round3/_build
# and tracked JSON results under research/qoi-next/corpus/results/.
# Run from anywhere: bash research/qoi-next/corpus/run_stats.sh
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
data="$root/bin/qoi-next-research/data/round3"
build="$data/_build"
results="$here/results"
mkdir -p "$build" "$results"

for f in dataset.tsv validation_real.tsv; do
  if [ ! -f "$data/$f" ]; then
    echo "missing $data/$f -- run: python research/qoi-next/corpus/build_corpus.py on Windows first" >&2
    exit 2
  fi
done

gcc -std=c11 -O2 -DNDEBUG -I "$root/benchmark" -I "$root/third_party" \
  -c "$root/benchmark/qoy_ref.c" -o "$build/qoy_ref.o"
g++ -std=c++17 -O2 -DNDEBUG -Wall -Wextra \
  -I "$root/benchmark" -I "$root/third_party" -I "$root/include" \
  "$here/corpus_stats.cpp" \
  "$root/benchmark/qoypp_bench_image.cpp" \
  "$root/benchmark/qoi_ref.cpp" \
  "$build/qoy_ref.o" \
  -o "$build/corpus_stats"

"$build/corpus_stats" "$data/dataset.tsv" "$results/corpus_stats.json" 2> "$build/corpus_stats.log"
"$build/corpus_stats" "$data/validation_real.tsv" "$results/validation_real_stats.json" 2> "$build/validation_real_stats.log"
echo "corpus_stats: wrote results/corpus_stats.json + results/validation_real_stats.json"

python3 -B "$here/validate_against_stats_tool.py"
python3 -B "$here/summarize_corpus.py"

{
  echo "gcc: $(gcc --version | head -1)"
  echo "g++: $(g++ --version | head -1)"
  echo "python: $(python3 --version 2>&1)"
  echo "kernel: $(uname -srmo)"
  echo "--- sha256 of corpus results ---"
  (cd "$results" && sha256sum *.json *.csv summary.md 2>/dev/null || true)
} > "$build/last_run_meta.txt"
cat "$build/last_run_meta.txt"