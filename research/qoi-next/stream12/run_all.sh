#!/usr/bin/env bash
# stream12: build + reproduce all unit/actual verification. All binaries, reference
# streams, shard work and logs go to ignored bin/qoi-next-research/build-stream12/.
# Tracked outputs: research/qoi-next/stream12/results/*.csv|json only.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
B="$ROOT/bin/qoi-next-research/build-stream12"
R="$HERE/results"
mkdir -p "$B" "$R"
cd "$ROOT"
echo "[build] core header strict-warning check"
printf '#include "stream12_codec.hpp"\nint main(){return (int)sizeof(stream12::RowEncoder);}\n' > "$B/header_check.cpp"
g++ -std=c++14 -O2 -Wall -Wextra -Wpedantic -Iresearch/qoi-next/stream12 "$B/header_check.cpp" -o "$B/header_check"
echo "[build] CLI, test harness, reference helper, C99 qnref"
g++ -std=c++14 -O2 -Wall -Wextra -Wpedantic -Iresearch/qoi-next/stream12 research/qoi-next/stream12/stream12_cli.cpp -o "$B/stream12_cli"
g++ -std=c++14 -O2 -Wall -Wextra -Wpedantic -Wno-mismatched-new-delete -Wno-unused-parameter -Iresearch/qoi-next/stream12 research/qoi-next/stream12/stream12_test.cpp -o "$B/stream12_test"
g++ -std=c++17 -O2 -w research/qoi-next/stream12/refgen_yuva11.cpp -o "$B/refgen_yuva11"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror research/qoi-next/c99ref11/qnref.c -o "$B/qnref"
echo "[ref] regenerate read-only reference streams from restored raw (YUVA 119 + I420 320 + 0x0D control)"
python3 -B "$HERE/prepare_actual.py"
python3 -B "$HERE/make_i420_subset.py"
echo "[unit] synthetic / negative / workspace / allocation audit"
"$B/stream12_test" unit --result-dir "$R"
echo "[actual] YUVA11 0x15 119 full (9 chunk x 2 output modes, all negatives)"
"$B/stream12_test" actual --manifest "$B/actual_yuva.tsv" --out "$R/actual_yuva.csv" --suite yuva --mode full
echo "[actual] I420 0x01 320 encode staged+replay byte-exact"
python3 -B "$HERE/run_actual_shards.py" "$B/actual_i420.tsv" i420 encode 12 "$R/actual_i420_encode_all.csv" "$B/shards_i420_encode"
echo "[actual] I420 0x01 320 whole-feed decode in both output modes"
python3 -B "$HERE/run_actual_shards.py" "$B/actual_i420.tsv" i420 single 8 "$R/actual_i420_single.csv" "$B/shards_i420_single"
echo "[actual] I420 0x01 30-item stratified subset full (all chunk patterns + negatives)"
python3 -B "$HERE/run_actual_shards.py" "$B/actual_i420_full_subset.tsv" i420_full full 8 "$R/actual_i420_full.csv" "$B/shards_i420_full_subset"
echo "[actual] optional 0x0D control: 119 encode staged+replay byte-exact vs ref"
python3 -B "$HERE/run_actual_shards.py" "$B/actual_yuva_0d.tsv" yuva0d encode 4 "$R/actual_yuva_0d.csv" "$B/shards_yuva_0d"
echo "[summary]"
python3 -B "$HERE/summarize.py" > "$B/summary.log"
tail -n 3 "$B/summary.log" >/dev/null
echo "stream12 run_all complete; results in $R"
