#!/usr/bin/env bash
# Run frozen container10 qnc2_tool on all 74 new items in base (SYNTAX=0) and rowrun (SYNTAX=1) modes.
# Actual encode -> verify -> decode (also streaming chunk decode); all outputs only in ignored build-round10-newdata.
set -u -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
cd "$ROOT"
B="$ROOT/bin/qoi-next-research/build-round10-newdata"
TSV="$B/newdata_wsl.tsv"
QDIR="$B/qnc2"
mkdir -p "$B/bin" "$QDIR/streams/base" "$QDIR/streams/rowrun" "$QDIR/decoded" "$QDIR/logs"
if [ ! -f "$B/bin/qnc2_tool_frozen" ]; then cp "$ROOT/bin/qoi-next-research/build-container10/qnc2_tool" "$B/bin/qnc2_tool_frozen"; fi
{ echo '# frozen container10 QNC2 tool metadata'; sha256sum "$B/bin/qnc2_tool_frozen"; sha256sum "$ROOT/research/qoi-next/container10/qnc2.hpp" "$ROOT/research/qoi-next/container10/FORMAT.md" "$ROOT/research/qoi-next/container10/qnc2_tool.cpp"; date -Is; g++ --version | head -1; } > "$B/qnc2_tools.txt"
TOOL="$B/bin/qnc2_tool_frozen"
for mode in base rowrun; do
  printf 'id\twidth\theight\tencode_rc\tverify_rc\tdecode_rc\tdecoded_eq_raw\tchunk_decode_rc\tchunk_decoded_eq_raw\tbytes\tstream_sha256\n' > "$B/qnc2_status_${mode}.tsv"
  while IFS=$'\t' read -r id set group w h px rgba i420 yuva; do
    [ -n "$id" ] || continue
    stream="$QDIR/streams/$mode/$id.qnc2"
    dec="$QDIR/decoded/${id}_${mode}.raw"; decchunk="$QDIR/decoded/${id}_${mode}_chunk.raw"
    "$TOOL" encode --mode "$mode" --w "$w" --h "$h" --raw "$yuva" --stream "$stream" --stats > "$QDIR/logs/${id}_${mode}_encode.txt" 2> "$QDIR/logs/${id}_${mode}_encode.err"; erc=$?
    "$TOOL" verify --mode "$mode" --w "$w" --h "$h" --raw "$yuva" > "$QDIR/logs/${id}_${mode}_verify.txt" 2> "$QDIR/logs/${id}_${mode}_verify.err"; vrc=$?
    "$TOOL" decode --stream "$stream" --out "$dec" > "$QDIR/logs/${id}_${mode}_decode.txt" 2> "$QDIR/logs/${id}_${mode}_decode.err"; drc=$?
    "$TOOL" decode --stream "$stream" --out "$decchunk" --chunk 4096 > "$QDIR/logs/${id}_${mode}_chunk_decode.txt" 2> "$QDIR/logs/${id}_${mode}_chunk_decode.err"; crc=$?
    eq=0; if [ -f "$dec" ] && [ "$(sha256sum "$dec" | cut -d' ' -f1)" = "$(sha256sum "$yuva" | cut -d' ' -f1)" ]; then eq=1; fi
    ceq=0; if [ -f "$decchunk" ] && [ "$(sha256sum "$decchunk" | cut -d' ' -f1)" = "$(sha256sum "$yuva" | cut -d' ' -f1)" ]; then ceq=1; fi
    sz=0; sh=''; if [ -f "$stream" ]; then sz=$(stat -c %s "$stream"); sh=$(sha256sum "$stream" | cut -d' ' -f1); fi
    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$id" "$w" "$h" "$erc" "$vrc" "$drc" "$eq" "$crc" "$ceq" "$sz" "$sh" >> "$B/qnc2_status_${mode}.tsv"
    printf '[%s/%s] enc/ver/dec/chunk rc=%s/%s/%s/%s eq=%s/%s bytes=%s\n' "$id" "$mode" "$erc" "$vrc" "$drc" "$crc" "$eq" "$ceq" "$sz" >> "$B/qnc2_progress.log"
  done < "$TSV"
done
echo 'qnc2 base+rowrun runs finished'
