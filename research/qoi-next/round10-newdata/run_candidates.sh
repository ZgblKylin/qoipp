#!/usr/bin/env bash
# Run frozen rgba10 and yuva10 CLIs on the 74 new holdout raw inputs: actual encode -> verify -> decode; record all logs/status.
set -u -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
cd "$ROOT"
B="$ROOT/bin/qoi-next-research/build-round10-newdata"
TSV="$B/newdata_wsl.tsv"
mkdir -p "$B/bin" "$B/candidate_streams/rgba10" "$B/candidate_streams/yuva10" "$B/candidate_decoded" "$B/candidate_logs"
if [ ! -x "$B/bin/rgba10_tool_frozen" ]; then cp "$ROOT/bin/qoi-next-research/build-rgba10/rgba10_tool" "$B/bin/rgba10_tool_frozen"; chmod +x "$B/bin/rgba10_tool_frozen"; fi
if [ ! -x "$B/bin/yuva10_tool_frozen" ]; then cp "$ROOT/bin/qoi-next-research/build-yuva10/yuva10_tool" "$B/bin/yuva10_tool_frozen"; chmod +x "$B/bin/yuva10_tool_frozen"; fi
{ echo '# frozen candidate tool metadata'; sha256sum "$B/bin/rgba10_tool_frozen" "$B/bin/yuva10_tool_frozen"; sha256sum "$ROOT/research/qoi-next/rgba10/qn_rgba10.hpp" "$ROOT/research/qoi-next/rgba10/qn_qna9_v2_common.hpp" "$ROOT/research/qoi-next/rgba10/FORMAT.md" "$ROOT/research/qoi-next/yuva10/qn_yuva10.hpp" "$ROOT/research/qoi-next/yuva10/qn_yuva10_common.hpp" "$ROOT/research/qoi-next/yuva10/FORMAT.md"; date -Is; g++ --version | head -1; } > "$B/candidate_tools.txt"
RGBA="$B/bin/rgba10_tool_frozen"; YUVA="$B/bin/yuva10_tool_frozen"
printf 'id\twidth\theight\trgba_encode_rc\trgba_verify_rc\trgba_decode_rc\trgba_decoded_eq_raw\tyuva_encode_rc\tyuva_verify_rc\tyuva_decode_rc\tyuva_decoded_eq_raw\trgba_bytes\tyuva_bytes\n' > "$B/candidate_status.tsv"
while IFS=$'\t' read -r id set group w h px rgba i420 yuva; do
  [ -n "$id" ] || continue
  rs="$B/candidate_streams/rgba10/$id.qna9v2"; ys="$B/candidate_streams/yuva10/$id.qna9v2"
  rd="$B/candidate_decoded/${id}_rgba32.dec.raw"; yd="$B/candidate_decoded/${id}_yuva420p.dec.raw"
  "$RGBA" encode --id "$id" --width "$w" --height "$h" --raw "$rgba" --out "$rs" > "$B/candidate_logs/${id}_rgba10_encode.json" 2> "$B/candidate_logs/${id}_rgba10_encode.err"; rce=$?
  "$RGBA" verify --id "$id" --width "$w" --height "$h" --raw "$rgba" --stream "$rs" --stats > "$B/candidate_logs/${id}_rgba10_verify.json" 2> "$B/candidate_logs/${id}_rgba10_verify.err"; rcv=$?
  "$RGBA" decode --id "$id" --stream "$rs" --out "$rd" --expect "$rgba" > "$B/candidate_logs/${id}_rgba10_decode.json" 2> "$B/candidate_logs/${id}_rgba10_decode.err"; rcd=$?
  eq=0; if [ -f "$rd" ] && [ "$(sha256sum "$rd" | cut -d' ' -f1)" = "$(sha256sum "$rgba" | cut -d' ' -f1)" ]; then eq=1; fi
  "$YUVA" encode --width "$w" --height "$h" --raw "$yuva" --out "$ys" > "$B/candidate_logs/${id}_yuva10_encode.json" 2> "$B/candidate_logs/${id}_yuva10_encode.err"; yce=$?
  "$YUVA" verify --width "$w" --height "$h" --raw "$yuva" --stream "$ys" --stats > "$B/candidate_logs/${id}_yuva10_verify.json" 2> "$B/candidate_logs/${id}_yuva10_verify.err"; ycv=$?
  "$YUVA" decode --stream "$ys" --out "$yd" --expect "$yuva" > "$B/candidate_logs/${id}_yuva10_decode.json" 2> "$B/candidate_logs/${id}_yuva10_decode.err"; ycd=$?
  yeq=0; if [ -f "$yd" ] && [ "$(sha256sum "$yd" | cut -d' ' -f1)" = "$(sha256sum "$yuva" | cut -d' ' -f1)" ]; then yeq=1; fi
  rsz=0; ysz=0; [ -f "$rs" ] && rsz=$(stat -c %s "$rs"); [ -f "$ys" ] && ysz=$(stat -c %s "$ys")
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$id" "$w" "$h" "$rce" "$rcv" "$rcd" "$eq" "$yce" "$ycv" "$ycd" "$yeq" "$rsz" "$ysz" >> "$B/candidate_status.tsv"
  printf '[%s] rgba rc=%s/%s/%s eq=%s bytes=%s ; yuva rc=%s/%s/%s eq=%s bytes=%s\n' "$id" "$rce" "$rcv" "$rcd" "$eq" "$rsz" "$yce" "$ycv" "$ycd" "$yeq" "$ysz"
done < "$TSV" > "$B/candidate_run.stdout" 2> "$B/candidate_run.stderr"
echo 'candidate runs finished'
