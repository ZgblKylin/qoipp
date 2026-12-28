#!/usr/bin/env bash
# stream13: build + reproduce flags/unit/actual verification.
# Binaries, reference streams, shard work and logs go to ignored
# bin/qoi-next-research/build-stream13/. Tracked outputs:
# research/qoi-next/stream13/{results/*.csv|json|txt, REPORT.md, FORMAT.md}.
# The formal binary (stream13_test) never defines QNC2_STREAM13_CONTROLS;
# the legacy-control comparison harness is a separate binary and is never linked
# with the formal one.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
B="$ROOT/bin/qoi-next-research/build-stream13"
R="$HERE/results"
mkdir -p "$B" "$R"
cd "$ROOT"
echo "[build] strict-warning header check"
printf '#include "stream13_codec.hpp"\nint main(){return (int)sizeof(stream13::RowEncoder)+(int)sizeof(stream13::RgbRowEncoder)+(int)sizeof(stream13::RgbStreamDecoder);}\n' > "$B/header_check.cpp"
g++ -std=c++14 -O2 -Wall -Wextra -Wpedantic -Iresearch/qoi-next/stream13 "$B/header_check.cpp" -o "$B/header_check"
echo "[build] c99ref12 qnref reference CLI"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror research/qoi-next/c99ref12/qnref.c -o "$B/qnref"
echo "[build] formal flags checker, formal test, standalone legacy-control test"
g++ -std=c++14 -O2 -Wall -Wextra -Wpedantic -Iresearch/qoi-next/stream13 research/qoi-next/stream13/check_flags256.cpp -o "$B/check_flags256"
g++ -std=c++14 -O2 -Wall -Wextra -Wpedantic -Wno-mismatched-new-delete -Wno-unused-parameter -Iresearch/qoi-next/stream13 research/qoi-next/stream13/stream13_test.cpp -o "$B/stream13_test"
g++ -std=c++14 -O2 -Wall -Wextra -Wpedantic -Wno-mismatched-new-delete -Wno-unused-parameter -Iresearch/qoi-next/stream13 research/qoi-next/stream13/stream13_controls_test.cpp -o "$B/stream13_controls_test"
sha256sum research/qoi-next/stream13/stream13_codec.hpp research/qoi-next/stream13/stream13_test.cpp research/qoi-next/stream13/stream13_controls_test.cpp research/qoi-next/stream13/check_flags256.cpp | tee "$B/source_sha256.txt"
echo "[flags] 256-value formal enumeration"
"$B/check_flags256" "$R/flags256.csv" | tee "$R/flags256.txt"
echo "[unit] formal unit/synthetic/allocation tests (no controls macro)"
"$B/stream13_test" unit --result-dir "$R" | tee "$B/unit.log"
echo "[unit] standalone legacy-control comparison harness (QNC2_STREAM13_CONTROLS)"
mkdir -p "$B/controls_results"
"$B/stream13_controls_test" unit --result-dir "$B/controls_results" | tee "$B/controls_unit.log"
cp "$B/controls_results/unit_results.csv" "$R/controls_unit_results.csv"
echo "[ref] regenerate c99ref12 reference streams and audit recorded SHA/bytes"
python3 -B "$HERE/prepare_actual.py" | tee "$B/prepare_actual.log"
echo "[actual] YUVA 0x15 119 full (9 chunk x 2 modes, negatives, capacity)"
python3 -B "$HERE/run_actual_shards.py" "$B/actual_yuva.tsv" yuva full 8 "$R/actual_yuva.csv" "$B/shards_yuva_full"
echo "[actual] I420 0x01 320 full (9 chunk x 2 modes, negatives, capacity)"
python3 -B "$HERE/run_actual_shards.py" "$B/actual_i420.tsv" i420 full 8 "$R/actual_i420_full.csv" "$B/shards_i420_full"
echo "[actual] RGB59 0x00 full"
python3 -B "$HERE/run_actual_shards.py" "$B/actual_rgb.tsv" rgb59 full 8 "$R/actual_rgb.csv" "$B/shards_rgb_full"
echo "[actual] RGBA119 0x24 full"
python3 -B "$HERE/run_actual_shards.py" "$B/actual_rgba.tsv" rgba119 full 8 "$R/actual_rgba.csv" "$B/shards_rgba_full"
echo "[actual] RGBA25 0x24 full"
"$B/stream13_test" actual --manifest "$B/actual_rgba25.tsv" --out "$R/actual_rgba25.csv" --suite rgba25 --mode full
echo "[actual] round12 RGBA4 0x24 full"
"$B/stream13_test" actual --manifest "$B/actual_rgba4.tsv" --out "$R/actual_rgba4.csv" --suite rgba4 --mode full
echo "[summary]"
python3 -B "$HERE/summarize.py" > "$B/summary.log"
tail -n 3 "$B/summary.log" >/dev/null
echo "stream13 run_all complete; results in $R"
