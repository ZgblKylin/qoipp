#!/usr/bin/env bash
# Compile the current eng15/qoi_next.h into an isolated temp plugin and check byte equality vs ref.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-eng15
mkdir -p "$B/exp"
gcc -std=c99 -O2 -Wall -Wextra -Wshadow -Werror -fPIC -shared -DP14_NO_INTO -Iresearch/qoi-next/eng15 -Iresearch/qoi-next/perf14/plugins -DP14_NAME='"eng2"' research/qoi-next/perf14/plugins/perf_qn_plugin.c -o "$B/exp/eng2.so" || exit 1
for pair in new4_rgba:rgba new4_i420:i420 new4_yuva:yuva rgb_strat:rgb rgba_strat:rgba i420_strat:i420 yuva_strat:yuva
do
  m=${pair%%:*}
  fmt=${pair##*:}
  man=research/qoi-next/perf14/manifests/$m.tsv
  [ -f "$man" ] || man=research/qoi-next/perf13/manifests/$m.tsv
  rm -rf "$B/exp/dump"
  "$B/driver" --manifest "$man" --format "$fmt" --samples 0 --modes public --cross-decoder ref --cross-labels eng2 --dump-dir "$B/exp/dump" --dump-labels ref,eng2 --verify-out "$B/exp/v_$m.csv" --plugin "$B/plugins/ref.so:ref" --plugin "$B/exp/eng2.so:eng2" > "$B/exp/log_$m.txt" 2>&1
  rc=$?
  python3 -B -c "import pathlib; d=pathlib.Path('$B/exp/dump'); ids=[p.stem for p in (d/'ref').glob('*.stream')]; bad=[i for i in ids if (d/'eng2'/(i+'.stream')).read_bytes()!=(d/'ref'/(i+'.stream')).read_bytes()]; print('$m', 'rc=$rc', 'items', len(ids), 'mismatch', len(bad), bad[:3])"
done
