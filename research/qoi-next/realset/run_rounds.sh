#!/usr/bin/env bash
# Representative subset: 39 items (9 auto, 16 windows, 6 games, 8 photos), 84 item-layout pairs per round, 25 samples x 3 rounds, CPU5.
set -euo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-realset/realset_bench
R=research/qoi-next/realset/results
IDS='auto_cam00_f00,auto_cam00_f05,auto_cam01_f00,auto_cam01_f05,auto_cam02_f00,auto_cam03_f00,auto_cam04_f00,auto_cam05_f00,auto_cam06_f00,win00,win01,win02,win03,win04,win05,win06,win07,win08,win09,win10,win11,win12,win13,win14,win15,game00,game04,game07,game08,game11,game12,photo00,photo01,photo02,photo05,photo06,photo08,photo12,photo15'
mkdir -p "$R/logs"
printf '%s\n' "$IDS" > "$R/representative_ids.txt"
for r in 1 2 3; do
  echo "[round $r start] $(date -u +%FT%TZ) load=$(cat /proc/loadavg)"
  "$B" --out "$R/round${r}.json" --samples 25 --warmup 3 --cpu 5 --round "$r" --ids "$IDS" > "$R/logs/round${r}.log" 2>&1
  echo "[round $r done]  $(date -u +%FT%TZ) load=$(cat /proc/loadavg)"
  tail -2 "$R/logs/round${r}.log"
done
echo '[all rounds done]'
