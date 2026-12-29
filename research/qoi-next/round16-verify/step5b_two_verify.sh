#!/bin/bash
set -uo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16; M=research/qoi-next/perf14/manifests
for spec in 'bear_rgba rgba qoi_c qoi_c.so' 'new4_rgba rgba qoi_c qoi_c.so'; do
  set -- $spec; name=$1; fmt=$2; up=$3; upso=$4
  mkdir -p "$B/run_$name"
  timeout 600 "$B/perf_driver_own" --manifest "$M/$name.tsv" --format "$fmt" --cpu 10 --modes public --ops encode,decode --hw-counters --samples 0 --seed 1607 --out "$B/run_$name/raw.csv" --verify-out "$B/run_$name/verify.csv" --plugin "$B/plugins/qnc3_verify16.so:qnc3" --plugin "$B/plugins/$upso:$up" > "$B/run_$name/log.txt" 2>&1
  echo "$name exit=$? $(tail -1 "$B/run_$name/log.txt")"
done
ls -d $B/run_* | wc -l