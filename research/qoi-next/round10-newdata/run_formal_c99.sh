#!/usr/bin/env bash
# Run frozen formal C99 qnref CLI on all 74 new items for rgba(QNC2 0x04), yuva(QNC2 0x05), yuvar(QNC2 0x0D ROWRUN).
# Actual roundtrip writes streams; separate decode writes raw and SHA is compared; header parsed by CLI.
set -u -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
cd "$ROOT"
B="$ROOT/bin/qoi-next-research/build-round10-newdata"
TSV="$B/newdata_wsl.tsv"
F="$B/formal"
mkdir -p "$B/bin" "$F/streams/rgba" "$F/streams/yuva" "$F/streams/yuvar" "$F/decoded" "$F/logs"
if [ ! -f "$B/bin/qnref_frozen" ]; then cp "$ROOT/bin/qoi-next-research/build-c99ref10/qnref" "$B/bin/qnref_frozen"; fi
{ echo '# frozen formal C99 qnref tool metadata'; sha256sum "$B/bin/qnref_frozen"; sha256sum "$ROOT/research/qoi-next/c99ref10/qnref.c" "$ROOT/research/qoi-next/c99ref10/qoi_next.h"; date -Is; gcc --version | head -1; } > "$B/formal_tools.txt"
TOOL="$B/bin/qnref_frozen"
printf 'id\twidth\theight\tfmt\troundtrip_rc\tdecode_rc\tdecoded_eq_raw\theader_rc\tbytes\tstream_sha256\n' > "$B/formal_status.tsv"
for fmt in rgba yuva yuvar; do
  while IFS=$'\t' read -r id set group w h px rgba i420 yuva; do
    [ -n "$id" ] || continue
    raw="$rgba"; [ "$fmt" = "rgba" ] || raw="$yuva"
    stream="$F/streams/$fmt/$id.qnc2"; dec="$F/decoded/${id}_${fmt}.raw"
    "$TOOL" roundtrip "$fmt" "$w" "$h" "$raw" "$stream" > "$F/logs/${id}_${fmt}_roundtrip.txt" 2> "$F/logs/${id}_${fmt}_roundtrip.err"; rrc=$?
    "$TOOL" decode "$stream" "$dec" > "$F/logs/${id}_${fmt}_decode.txt" 2> "$F/logs/${id}_${fmt}_decode.err"; drc=$?
    "$TOOL" header "$stream" > "$F/logs/${id}_${fmt}_header.txt" 2> "$F/logs/${id}_${fmt}_header.err"; hrc=$?
    eq=0; if [ -f "$dec" ] && [ "$(sha256sum "$dec" | cut -d' ' -f1)" = "$(sha256sum "$raw" | cut -d' ' -f1)" ]; then eq=1; fi
    sz=0; sh=''; if [ -f "$stream" ]; then sz=$(stat -c %s "$stream"); sh=$(sha256sum "$stream" | cut -d' ' -f1); fi
    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$id" "$w" "$h" "$fmt" "$rrc" "$drc" "$eq" "$hrc" "$sz" "$sh" >> "$B/formal_status.tsv"
    printf '[%s/%s] roundtrip/decode/header rc=%s/%s/%s eq=%s bytes=%s\n' "$id" "$fmt" "$rrc" "$drc" "$hrc" "$eq" "$sz" >> "$B/formal_progress.log"
  done < "$TSV"
done
echo 'formal C99 runs finished'
