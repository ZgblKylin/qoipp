#!/usr/bin/env bash
# alpha-rgba12: rebuild actual b6/b8/b10/base streams using the unmodified rgba11_tool.
# Reads only ignored restored raws and tracked rgba11 sources; writes only owned ignored build dir.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
cd "$ROOT"
B=bin/qoi-next-research/build-alpha-rgba12
TOOL=$B/bin/rgba11_tool
RAW=bin/qoi-next-research/build-round11-newdata/raw
if [ ! -x "$TOOL" ]; then
  mkdir -p "$B/bin"
  g++ -std=c++17 -O2 -I research/qoi-next/rgba11 research/qoi-next/rgba11/rgba11_tool.cpp -o "$TOOL"
fi
mkdir -p "$B/streams" "$B/logs" "$B/tmp"
for id in r11a10 r11a23; do
  if [ "$id" = r11a10 ]; then W=80; H=80; else W=96; H=96; fi
  mkdir -p "$B/streams/$id" "$B/tmp/$id"
  for p in b6 b8 b10 base; do
    "$TOOL" encode --profile "$p" --raw "$RAW/$id/rgba32.raw" --width "$W" --height "$H" --out "$B/streams/$id/$id.$p.qnc2" > "$B/logs/$id.$p.encode.json"
    "$TOOL" decode --expect "$p" --in "$B/streams/$id/$id.$p.qnc2" --out "$B/tmp/$id/$id.$p.dec.raw" > "$B/logs/$id.$p.decode.json"
    if cmp -s "$RAW/$id/rgba32.raw" "$B/tmp/$id/$id.$p.dec.raw"; then echo "$id $p roundtrip_exact=1"; else echo "$id $p roundtrip_exact=0"; exit 1; fi
  done
  "$TOOL" decode --in "$B/streams/$id/$id.b8.qnc2" --out "$B/tmp/$id/$id.b8.auto.dec.raw" > "$B/logs/$id.b8.auto.decode.json"
  cmp -s "$RAW/$id/rgba32.raw" "$B/tmp/$id/$id.b8.auto.dec.raw" && echo "$id b8 auto roundtrip_exact=1"
  sha256sum "$RAW/$id/rgba32.raw" "$B"/streams/$id/*.qnc2 > "$B/logs/$id.sha256.txt"
done
echo done