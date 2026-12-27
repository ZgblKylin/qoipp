#!/usr/bin/env bash
# Round12 natural holdout: actual final candidate streams RGBA11 0x24 and YUVA11 0x15.
# Frozen simplified C99 reference qnref.c/qoi_next.h from review-rate11 (read-only); binary/streams under ignored round12 build.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
cd "$ROOT"
B="$ROOT/bin/qoi-next-research/build-round12-newdata"
mkdir -p "$B/bin" "$B/candidate"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror "$ROOT/bin/qoi-next-research/review-rate11/qnref.c" -o "$B/bin/qnref"
QN="$B/bin/qnref"
tail -n +2 "$B/newdata_anon.tsv" | while IFS=$'\t' read -r id cat fam w h px K rgba i420 alpha yuva srcsha; do
  d="$B/candidate/rgba11_0x24"; mkdir -p "$d/streams" "$d/decoded" "$d/logs"
  "$QN" encode rgba "$w" "$h" "$ROOT/$rgba" "$d/streams/$id.qnc" > "$d/logs/$id.encode.txt"
  "$QN" decode "$d/streams/$id.qnc" "$d/decoded/$id.raw" rgba > "$d/logs/$id.decode.txt"
  cmp -s "$ROOT/$rgba" "$d/decoded/$id.raw" || { echo "RGBA mismatch $id"; exit 1; }
  flg=$(od -An -tu1 -j4 -N1 "$d/streams/$id.qnc" | tr -d ' ')
  [ "$flg" = 36 ] || { echo "RGBA flags $id=$flg"; exit 1; }
  d="$B/candidate/yuva11_0x15"; mkdir -p "$d/streams" "$d/decoded" "$d/logs"
  "$QN" encode yuvar "$w" "$h" "$ROOT/$yuva" "$d/streams/$id.qnc" > "$d/logs/$id.encode.txt"
  "$QN" decode "$d/streams/$id.qnc" "$d/decoded/$id.raw" yuva > "$d/logs/$id.decode.txt"
  cmp -s "$ROOT/$yuva" "$d/decoded/$id.raw" || { echo "YUVA mismatch $id"; exit 1; }
  flg=$(od -An -tu1 -j4 -N1 "$d/streams/$id.qnc" | tr -d ' ')
  [ "$flg" = 21 ] || { echo "YUVA flags $id=$flg"; exit 1; }
  echo "[candidate] $id $cat $w x $h rgba0x24 + yuva0x15 actual encode/decode OK"
done
echo COMPLETE
