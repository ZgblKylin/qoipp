#!/usr/bin/env bash
# Round11 newdata: actual candidate streams for the 25 frozen items using frozen implementer tools.
# Primary final candidate profiles per lead: RGBA QNC2 layoutflags 0x24 (b8 second 256-slot table); YUVA 0x15 (ROW_RUN + gap8).
# RGBA b6/b10 are diagnostic actual streams only (same implementer tool); not mixed into primary totals.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
cd "$ROOT"
B="$ROOT/bin/qoi-next-research/build-round11-newdata"
C="$B/candidate"
RG="$B/bin/rgba11_tool_frozen"; YV="$B/bin/yuva11_tool_frozen"
tail -n +2 "$B/newdata_anon.tsv" | while IFS=$'\t' read -r id bucket stype w h px K rgba i420 alpha yuva srcsha; do
  for prof in b8 b6 b10; do
    d="$C/rgba11/$prof"; mkdir -p "$d/streams" "$d/decoded" "$d/logs"
    "$RG" encode --profile "$prof" --raw "$ROOT/$rgba" --width "$w" --height "$h" --out "$d/streams/$id.qnc" > "$d/logs/$id.encode.json"
    "$RG" decode --in "$d/streams/$id.qnc" --out "$d/decoded/$id.raw" --expect "$prof" > "$d/logs/$id.decode.json"
    cmp -s "$ROOT/$rgba" "$d/decoded/$id.raw" || { echo "RGBA decode mismatch $id $prof"; exit 1; }
    flg=$(od -An -tu1 -j4 -N1 "$d/streams/$id.qnc" | tr -d ' ')
    case "$prof" in b6) exp=28;; b8) exp=36;; b10) exp=44;; esac
    [ "$flg" = "$exp" ] || { echo "RGBA flags mismatch $id $prof $flg"; exit 1; }
  done
  d="$C/yuva11/gap8"; mkdir -p "$d/streams" "$d/decoded" "$d/decoded_chunk" "$d/logs"
  "$YV" encode --mode gap8 --w "$w" --h "$h" --raw "$ROOT/$yuva" --stream "$d/streams/$id.qnc" --stats > "$d/logs/$id.encode.txt"
  "$YV" verify --mode gap8 --w "$w" --h "$h" --raw "$ROOT/$yuva" > "$d/logs/$id.verify.txt"
  "$YV" decode --stream "$d/streams/$id.qnc" --out "$d/decoded/$id.raw" > "$d/logs/$id.decode.txt"
  cmp -s "$ROOT/$yuva" "$d/decoded/$id.raw" || { echo "YUVA decode mismatch $id"; exit 1; }
  "$YV" decode --stream "$d/streams/$id.qnc" --out "$d/decoded_chunk/$id.raw" --chunk 4096 > "$d/logs/$id.chunk.json"
  cmp -s "$ROOT/$yuva" "$d/decoded_chunk/$id.raw" || { echo "YUVA chunk decode mismatch $id"; exit 1; }
  flg=$(od -An -tu1 -j4 -N1 "$d/streams/$id.qnc" | tr -d ' ')
  [ "$flg" = "21" ] || { echo "YUVA flags mismatch $id $flg"; exit 1; }
  echo "[candidate] $id $bucket rgba b8/b6/b10 + yuva gap8 actual streams roundtrip OK"
done
echo "[done] RGBA streams b8=$(ls "$C/rgba11/b8/streams" | wc -l) b6=$(ls "$C/rgba11/b6/streams" | wc -l) b10=$(ls "$C/rgba11/b10/streams" | wc -l); yuva gap8=$(ls "$C/yuva11/gap8/streams" | wc -l)"
