#!/usr/bin/env bash
# Decode 7 H.265 dashcam camera streams into per-frame I420 raws (ignored bin/ only).
set -euo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
R6=bin/qoi-next-research/data/round6
SRC=bin/2026-11-03-10-02-00_fovs_1s
mkdir -p "$R6/raw/auto" "$R6/tmp/auto"
names=(FC_FAR FC FL FR RC RL RR)
: > "$R6/auto_probe.tsv"
for i in "${!names[@]}"; do
  cam=$(printf 'cam%02d' "$i")
  name=${names[$i]}
  f="$SRC/2026-11-03-10-02-00_fovs_${name}_vision_cc.h265"
  w=$(ffprobe -v error -select_streams v:0 -show_entries stream=width -of csv=p=0 "$f")
  h=$(ffprobe -v error -select_streams v:0 -show_entries stream=height -of csv=p=0 "$f")
  n=$(ffprobe -v error -select_streams v:0 -count_frames -show_entries stream=nb_read_frames -of csv=p=0 "$f")
  pf=$(ffprobe -v error -select_streams v:0 -show_entries stream=pix_fmt -of csv=p=0 "$f")
  printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$cam" "$name" "$w" "$h" "$n" "$pf" >> "$R6/auto_probe.tsv"
  full="$R6/tmp/auto/${cam}.raw"
  ffmpeg -v error -y -i "$f" -f rawvideo -pix_fmt yuvj420p "$full"
  fsize=$((w*h*3/2))
  actual=$(stat -c %s "$full")
  expect=$((fsize*n))
  if [ "$actual" != "$expect" ]; then echo "size mismatch $cam actual=$actual expect=$expect" >&2; exit 1; fi
  split -b "$fsize" -d -a 2 --additional-suffix=_i420.raw "$full" "$R6/raw/auto/${cam}_f"
  # rename camXX_fNN_i420.raw stays as-is; cam prefix already includes 'cam'
  rm -f "$full"
  echo "[auto] $cam ${w}x${h} frames=$n"
done
cat "$R6/auto_probe.tsv"
ls "$R6/raw/auto" | head -5
ls "$R6/raw/auto" | wc -l
