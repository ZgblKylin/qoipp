#!/usr/bin/env bash
# Cross-check implementer primary streams against a read-only snapshot of c99ref11 qnref.
# Snapshot is optional evidence only; c99ref11 owner may still update the source/build.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; ROOT="$(cd "$HERE/../../.." && pwd)"; cd "$ROOT"
B="$ROOT/bin/qoi-next-research/build-round11-newdata"; SNAP="$B/bin/qnref11_snapshot"
mkdir -p "$B/c99xref"; printf 'id\trgba_0x24_stream_equal\tyuva_0x15_stream_equal\n' > "$B/c99xref/compare.tsv"
while IFS=$'\t' read -r id bucket stype w h px K rgba i420 alpha yuva srcsha; do
  "$SNAP" encode rgba "$w" "$h" "$ROOT/$rgba" "$B/c99xref/$id.rgba.qnc" > "$B/c99xref/$id.rgba.log"
  "$SNAP" encode yuva "$w" "$h" "$ROOT/$yuva" "$B/c99xref/$id.yuva.qnc" > "$B/c99xref/$id.yuva.log"
  if cmp -s "$B/c99xref/$id.rgba.qnc" "$B/candidate/rgba11/b8/streams/$id.qnc"; then req=1; else req=0; fi
  if cmp -s "$B/c99xref/$id.yuva.qnc" "$B/candidate/yuva11/gap8/streams/$id.qnc"; then yeq=1; else yeq=0; fi
  printf '%s\t%d\t%d\n' "$id" "$req" "$yeq" >> "$B/c99xref/compare.tsv"
  echo "[c99xref] $id rgba_equal=$req yuva_equal=$yeq"
done < <(tail -n +2 "$B/newdata_anon.tsv")
ok=$(awk -F'\t' 'NR>1 && $2==1 && $3==1 {n++} END{print n+0}' "$B/c99xref/compare.tsv")
total=$(awk 'NR>1{n++} END{print n+0}' "$B/c99xref/compare.tsv")
echo "[c99xref done] both_equal=$ok of $total"
test "$ok" = 25 && test "$total" = 25
