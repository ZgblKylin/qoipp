#!/usr/bin/env bash
# Regenerate actual YUV9 flags=7 streams for the existing new14 video frames (not part of 306)
# and verify with the independent round9-verify parser/decoder/re-encoder.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
cd "$ROOT"
B=bin/qoi-next-research/build-round10-newdata
R=research/qoi-next
mkdir -p "$B/bin" "$B/streams/round9_newdata_flags7" "$B/decoded_video14" "$B/results" "$R/round10-newdata/results"
if [ ! -x "$B/bin/yuv9_tool" ]; then
  g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow -o "$B/bin/yuv9_tool" "$R/yuv9/src/yuv9_tool.cpp" > "$B/yuv9_compile.log" 2>&1
fi
if [ ! -x "$B/bin/stream_verify_yuv9_independent" ]; then
  g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow -o "$B/bin/stream_verify_yuv9_independent" "$R/round9-verify/stream_verify_yuv9_independent.cpp" > "$B/verify_compile.log" 2>&1
fi
python3 - "$B" "$R" <<'PY'
import csv, os, sys
B, R = sys.argv[1], sys.argv[2]
def read(p): return list(csv.DictReader(open(p, encoding='utf-8-sig', newline='')))
items = read(os.path.join(R, 'round9-newdata/results/video_items.csv'))
rec = {r['id']: r for r in read(os.path.join(R, 'yuv9/results/round9_newdata_flags7.csv'))}
rawdir = os.path.join('bin', 'qoi-next-research', 'data', 'round9', 'video')
lines = []
for it in items:
    id = it['id']
    r = rec[id]
    lines.append('\t'.join([id, it['width'], it['height'], os.path.join(rawdir, id + '_i420.raw'), r['encoded_bytes'], r['qoy_ref']]))
open(os.path.join(B, 'video14_expected.tsv'), 'w', encoding='utf-8', newline='').write('\n'.join(lines) + '\n')
PY
: > "$B/video14_regen_manifest.tsv"
: > "$B/video14_sha.tsv"
while IFS=$'\t' read -r id w h raw exp qoy; do
  stream="$B/streams/round9_newdata_flags7/$id.yuv9"
  dec="$B/decoded_video14/$id.raw"
  "$B/bin/yuv9_tool" encode --raw "$raw" --width "$w" --height "$h" --flags 7 --out "$stream" > "$B/decoded_video14/$id.encode.txt"
  "$B/bin/yuv9_tool" decode --stream "$stream" --out "$dec" > "$B/decoded_video14/$id.decode.txt"
  a=$(sha256sum "$raw" | cut -d' ' -f1)
  b=$(sha256sum "$dec" | cut -d' ' -f1)
  sz=$(stat -c %s "$stream")
  [ "$a" = "$b" ] || { echo "DECODE MISMATCH $id" >&2; exit 1; }
  [ "$sz" = "$exp" ] || { echo "BYTE MISMATCH $id got $sz expected $exp" >&2; exit 1; }
  printf '7\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$id" "$w" "$h" "$raw" "$stream" "$exp" "$qoy" >> "$B/video14_regen_manifest.tsv"
  printf '%s\t%s\t%s\t%s\n' "$id" "$sz" "$(sha256sum "$stream" | cut -d' ' -f1)" "$a" >> "$B/video14_sha.tsv"
done < "$B/video14_expected.tsv"
"$B/bin/stream_verify_yuv9_independent" "$B/video14_regen_manifest.tsv" > "$B/video14_independent.csv"
echo 'regenerated and independently verified 14 streams'
