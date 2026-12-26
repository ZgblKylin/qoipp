#!/usr/bin/env bash
# Reproduce RGBA10 tests, 45-item actual streams, independent CLI decode/verify, summary.
# Run inside WSL/Linux from the worktree. Raw files must exist at manifest paths.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
cd "$ROOT"
SRC="research/qoi-next/rgba10"
BUILD="${RGBA10_BUILD_DIR:-bin/qoi-next-research/build-rgba10}"
mkdir -p "$BUILD/streams" "$BUILD/decoded" "$BUILD/logs" "$SRC/results"
bash "$SRC/build.sh" > "$BUILD/logs/build.log" 2>&1
"$BUILD/rgba10_test" --out "$SRC/results/test.json" > "$BUILD/logs/test.log" 2>&1
cp "$BUILD/logs/test.log" "$SRC/results/test.log"
"$BUILD/rgba10_compare" --root . --items "$SRC/items_rgba10.tsv" --results "$SRC/results" --dump "$BUILD/streams" > "$BUILD/logs/compare.log" 2>&1
cp "$BUILD/logs/compare.log" "$SRC/results/compare.log"
: > "$SRC/results/verify_streams.jsonl"
tail -n +2 "$SRC/items_rgba10.tsv" | while IFS=$'\t' read -r id set w h pixels estimate review_qoi raw legacy; do
  "$BUILD/rgba10_tool" decode --id "$id" --stream "$BUILD/streams/rgba10/$id.qna9v2-rgba" --out "$BUILD/decoded/$id.rgba32.raw" --expect "$raw" >> "$SRC/results/verify_streams.jsonl"
  "$BUILD/rgba10_tool" verify --id "$id" --width "$w" --height "$h" --raw "$raw" --stream "$BUILD/streams/rgba10/$id.qna9v2-rgba" --stats >> "$SRC/results/verify_streams.jsonl"
done
python3 "$SRC/summarize_rgba10.py" --root . --src "$SRC"
echo "[run-rgba10] done"
