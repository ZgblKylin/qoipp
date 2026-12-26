#!/usr/bin/env bash
# Rebuild, test, measure all 105 RGB24 streams, and summarize under
# research/qoi-next/rgb8/results/.  Raw/intermediate data stays in ignored bin/.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_RGB8_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-rgb8}"
CPU="${QN_RGB8_CPU:-1}"
cd "$ROOT"
bash "$SCRIPT_DIR/build.sh" "${1:--O2}"
echo "[run] unit tests"
taskset -c "$CPU" "$BUILD/rgb8_test" | tee "$BUILD/rgb8_test.log"
echo "[run] unit tests under ASan/UBSan"
g++ -g -O1 -std=c++17 -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wno-unused-parameter "$SCRIPT_DIR/rgb8_test.cpp" -o "$BUILD/rgb8_test_asan"
ASAN_OPTIONS=abort_on_error=0:halt_on_error=0 taskset -c "$CPU" "$BUILD/rgb8_test_asan" | tee "$BUILD/rgb8_test_asan.log"
echo "[run] reference estimator (rgb.ps1 maskUp transcription)"
taskset -c "$CPU" "$BUILD/rgb8_ref" \
  bin/qoi-next-research/review-rate7/rgb.csv \
  research/qoi-next/rate8/results/streams.csv \
  research/qoi-next/rate8/results/holdout_actual.csv \
  "$BUILD/rgb8_ref_raw.csv" \
  bin/qoi-next-research/data/round6/raw \
  bin/qoi-next-research/data/round7/raw | tee "$BUILD/rgb8_ref.log"
echo "[run] full 105-stream encode/decode measurement (CPU $CPU)"
taskset -c "$CPU" "$BUILD/rgb8_measure" \
  bin/qoi-next-research/review-rate7/rgb.csv \
  research/qoi-next/rate8/results/streams.csv \
  research/qoi-next/rate8/results/holdout_actual.csv \
  "$BUILD/rgb8_measure_raw.csv" \
  bin/qoi-next-research/data/round6/raw \
  bin/qoi-next-research/data/round7/raw | tee "$BUILD/rgb8_measure.log"
echo "[run] CLI smoke (streaming encode / decode / info / roundtrip)"
python3 "$SCRIPT_DIR/make_examples.py" "$BUILD/examples"
"$BUILD/rgb8_cli" encode 3 1 "$BUILD/examples/tiny3x1.raw" "$BUILD/examples/tiny3x1.rgb8" > "$BUILD/examples/tiny3x1.encode.json"
"$BUILD/rgb8_cli" info "$BUILD/examples/tiny3x1.rgb8" > "$BUILD/examples/tiny3x1.info.json"
"$BUILD/rgb8_cli" decode "$BUILD/examples/tiny3x1.rgb8" "$BUILD/examples/tiny3x1.out.raw" > "$BUILD/examples/tiny3x1.decode.json"
cmp "$BUILD/examples/tiny3x1.raw" "$BUILD/examples/tiny3x1.out.raw"
"$BUILD/rgb8_cli" encode 8 1 "$BUILD/examples/black8x1.raw" "$BUILD/examples/black8x1.rgb8" > "$BUILD/examples/black8x1.encode.json"
"$BUILD/rgb8_cli" roundtrip 8 1 "$BUILD/examples/black8x1.raw" "$BUILD/examples/black8x1.rt.rgb8" > "$BUILD/examples/black8x1.roundtrip.json"
echo "[run] merge + summarize into research/qoi-next/rgb8/results"
python3 "$SCRIPT_DIR/summarize.py" \
  --rgb-csv bin/qoi-next-research/review-rate7/rgb.csv \
  --measure-csv "$BUILD/rgb8_measure_raw.csv" \
  --ref-csv "$BUILD/rgb8_ref_raw.csv" \
  --out-dir research/qoi-next/rgb8/results \
  --test-log "$BUILD/rgb8_test.log" \
  --asan-log "$BUILD/rgb8_test_asan.log" \
  --measure-log "$BUILD/rgb8_measure.log" \
  --ref-log "$BUILD/rgb8_ref.log" | tee "$BUILD/rgb8_summarize.log"
if [[ -f research/qoi-next/round8-holdout/results/dataset_items.csv && -f research/qoi-next/round8-holdout/results/upstream_baseline.csv && -f research/qoi-next/round8-holdout/results/est_review_rate7.csv && -d bin/qoi-next-research/data/round8/raw ]]; then
  echo "[run] round8 new holdout (59 items): prepare, measure, independent ref, summarize"
  python3 "$SCRIPT_DIR/prepare_round8.py" \
    --dataset research/qoi-next/round8-holdout/results/dataset_items.csv \
    --baseline research/qoi-next/round8-holdout/results/upstream_baseline.csv \
    --est research/qoi-next/round8-holdout/results/est_review_rate7.csv \
    --raw-dir bin/qoi-next-research/data/round8/raw \
    --out-dir "$BUILD/round8_inputs" | tee "$BUILD/rgb8_round8_prepare.log"
  QN_RGB8_EXPECT_ROWS=59 taskset -c "$CPU" "$BUILD/rgb8_measure" \
    "$BUILD/round8_inputs/round8_rgb.csv" "$BUILD/round8_inputs/round8_meta.csv" "$BUILD/round8_inputs/round8_meta.csv" \
    "$BUILD/rgb8_round8_measure_raw.csv" bin/qoi-next-research/data/round8/raw \
    | tee "$BUILD/rgb8_round8_measure.log"
  QN_RGB8_EXPECT_ROWS=59 taskset -c "$CPU" "$BUILD/rgb8_ref" \
    "$BUILD/round8_inputs/round8_rgb.csv" "$BUILD/round8_inputs/round8_meta.csv" "$BUILD/round8_inputs/round8_meta.csv" \
    "$BUILD/rgb8_round8_ref_raw.csv" bin/qoi-next-research/data/round8/raw \
    | tee "$BUILD/rgb8_round8_ref.log"
  python3 "$SCRIPT_DIR/summarize_round8.py" \
    --rgb-csv "$BUILD/round8_inputs/round8_rgb.csv" \
    --measure-csv "$BUILD/rgb8_round8_measure_raw.csv" \
    --ref-csv "$BUILD/rgb8_round8_ref_raw.csv" \
    --out-dir research/qoi-next/rgb8/results \
    --measure-log "$BUILD/rgb8_round8_measure.log" \
    --ref-log "$BUILD/rgb8_round8_ref.log" | tee "$BUILD/rgb8_round8_summarize.log"
else
  echo "[run] round8 holdout inputs not present; skipped optional round8 block"
fi
echo "[run] done"
