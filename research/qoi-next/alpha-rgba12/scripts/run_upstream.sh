#!/usr/bin/env bash
# alpha-rgba12: upstream QOI RGBA32 actual streams for r11a10/r11a23 via read-only benchmark/qoi_ref + third_party/qoi.h.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
cd "$ROOT"
B=bin/qoi-next-research/build-alpha-rgba12
RAW=bin/qoi-next-research/build-round11-newdata/raw
mkdir -p "$B/bin" "$B/streams/r11a10" "$B/streams/r11a23" "$B/tmp/r11a10" "$B/tmp/r11a23" "$B/logs"
g++ -std=c++17 -O2 -DNDEBUG -I benchmark -I third_party research/qoi-next/alpha-rgba12/scripts/qoi_upstream_tool.cpp benchmark/qoi_ref.cpp -o "$B/bin/qoi_upstream_tool"
for id in r11a10 r11a23; do
  if [ "$id" = r11a10 ]; then W=80; H=80; else W=96; H=96; fi
  "$B/bin/qoi_upstream_tool" "$RAW/$id/rgba32.raw" "$W" "$H" "$B/streams/$id/$id.qoi" "$B/tmp/$id/$id.qoi.dec.raw" | tee "$B/logs/$id.qoi.encode.json"
  cmp -s "$RAW/$id/rgba32.raw" "$B/tmp/$id/$id.qoi.dec.raw" && echo "$id qoi roundtrip_exact=1"
  sha256sum "$B/streams/$id/$id.qoi" >> "$B/logs/$id.sha256.txt"
done
echo done