#!/usr/bin/env bash
# fastpath15 screening runs (NOT acceptance). Run from worktree root inside WSL.
# Usage: bash research/qoi-next/fastpath15/tools/run_screening.sh <phase>
# Phases: detect | strat | yuva | full_enc | full_dec | qoy_full
set -euo pipefail
ROOT=/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
cd "$ROOT"
B=bin/qoi-next-research/build-fastpath15
V=$B/variants
D=$B/driver
MAN=research/qoi-next/perf14/manifests
phase=${1:?phase}
CPU=${FP_CPU:-8}
stamp() { date -u +%Y-%m-%dT%H:%M:%SZ; }
snap() { echo "== $1 $(stamp)"; cat /proc/loadavg; ps -eo pid,psr,pcpu,args --sort=-pcpu | head -8; }
meta() { # tag set out_csv extra
  python3 - "$1" "$2" "$3" "$4" <<'PY'
import json, sys, time, subprocess
tag, setname, out_csv, extra = sys.argv[1:5]
meta = {'tag': tag, 'set': setname, 'out_csv': out_csv, 'extra': extra, 'recorded_utc': time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())}
open('bin/qoi-next-research/build-fastpath15/meta_' + tag + '.json', 'w').write(json.dumps(meta, indent=1) + '\n')
PY
}
if [ "$phase" = detect ]; then
  snap before_detect > $B/detect_env_before.txt
  $B/detect_bench --manifest $MAN/rgb_strat.tsv --layout rgb --rounds 7 --cpu $CPU --out $B/detect_rgb_strat.csv
  $B/detect_bench --manifest $MAN/rgba_strat.tsv --layout rgba --rounds 7 --cpu $CPU --out $B/detect_rgba_strat.csv
  $B/detect_bench --manifest $MAN/i420_strat.tsv --layout i420 --rounds 7 --plans --cpu $CPU --out $B/detect_i420_strat.csv
  $B/detect_bench --manifest $MAN/yuva_strat.tsv --layout yuva --rounds 7 --plans --cpu $CPU --out $B/detect_yuva_strat.csv
  $B/detect_bench --manifest $MAN/rgb_full59.tsv --layout rgb --rounds 3 --cpu $CPU --out $B/detect_rgb_full59.csv
  $B/detect_bench --manifest $MAN/i420_full320.tsv --layout i420 --rounds 3 --cpu $CPU --out $B/detect_i420_full320.csv
  snap after_detect > $B/detect_env_after.txt
  exit 0
fi
if [ "$phase" = strat ]; then
  tag=screen_i420_strat; out=$B/screening_i420_strat.csv
  snap before_$tag > $B/env_before_$tag.txt
  $D --manifest $MAN/i420_strat.tsv --format i420 --cpu $CPU --modes public --ops encode,decode \
    --plugin $V/ref.so:ref --plugin $V/pruned.so:pruned --plugin $V/bitio.so:bitio --plugin $V/packed.so:packed --plugin $V/exact.so:exact --plugin $V/combined.so:combined --plugin $V/qoy.so:qoy \
    --samples 3 --target-ms 60 --warmup-ms 50 --seed 1515 --hw-counters \
    --cross-decoder ref --cross-labels pruned,bitio,packed,exact,combined \
    --out $out --verify-out $B/screening_i420_strat_verify.csv 2> $B/screening_i420_strat.log
  meta $tag i420_strat $out 'samples=3 target_ms=60 warmup_ms=50 seed=1515 cpu='$CPU' public; non-exclusive screening'
  snap after_$tag > $B/env_after_$tag.txt
  exit 0
fi
if [ "$phase" = yuva ]; then
  tag=screen_yuva_strat; out=$B/screening_yuva_strat.csv
  snap before_$tag > $B/env_before_$tag.txt
  $D --manifest $MAN/yuva_strat.tsv --format yuva --cpu $CPU --modes public --ops encode,decode \
    --plugin $V/ref.so:ref --plugin $V/pruned.so:pruned --plugin $V/bitio.so:bitio --plugin $V/packed.so:packed --plugin $V/exact.so:exact --plugin $V/combined.so:combined --plugin $V/qoy.so:qoy \
    --samples 3 --target-ms 60 --warmup-ms 50 --seed 1516 --hw-counters \
    --cross-decoder ref --cross-labels pruned,bitio,packed,exact,combined \
    --out $out --verify-out $B/screening_yuva_strat_verify.csv 2> $B/screening_yuva_strat.log
  meta $tag yuva_strat $out 'samples=3 target_ms=60 warmup_ms=50 seed=1516 cpu='$CPU' public; non-exclusive screening'
  snap after_$tag > $B/env_after_$tag.txt
  tag=screen_yuva_full; out=$B/screening_yuva_full.csv
  $D --manifest $MAN/yuva_full119.tsv --format yuva --cpu $CPU --modes public --ops encode,decode --no-verify \
    --plugin $V/pruned.so:pruned --plugin $V/bitio.so:bitio --plugin $V/packed.so:packed --plugin $V/exact.so:exact --plugin $V/qoy.so:qoy \
    --samples 2 --target-ms 20 --warmup-ms 0 --seed 1517 --hw-counters \
    --out $out --verify-out $B/screening_yuva_full_verify.csv 2> $B/screening_yuva_full.log
  meta $tag yuva_full119 $out 'samples=2 target_ms=20 warmup_ms=0 seed=1517 cpu=$CPU public --no-verify; non-exclusive screening'
  snap after_$tag > $B/env_after_$tag.txt
  exit 0
fi
if [ "$phase" = full_enc ] || [ "$phase" = full_dec ]; then
  op=encode; [ "$phase" = full_dec ] && op=decode
  tag=screen_i420_full_$op; out=$B/screening_i420_full_$op.csv
  snap before_$tag > $B/env_before_$tag.txt
  $D --manifest $MAN/i420_full320.tsv --format i420 --cpu $CPU --modes public --ops $op --no-verify \
    --plugin $V/pruned.so:pruned --plugin $V/bitio.so:bitio --plugin $V/packed.so:packed --plugin $V/exact.so:exact \
    --samples 1 --target-ms 1 --warmup-ms 0 --seed 1518 --hw-counters \
    --out $out 2> $B/screening_i420_full_$op.log
  meta $tag i420_full320 $out 'samples=1 target_ms=1 warmup_ms=0 seed=1518 cpu=$CPU public --no-verify; single-round non-exclusive screening'
  snap after_$tag > $B/env_after_$tag.txt
  exit 0
fi
if [ "$phase" = qoy_full ]; then
  tag=screen_i420_full_qoy; out=$B/screening_i420_full_qoy.csv
  snap before_$tag > $B/env_before_$tag.txt
  $D --manifest $MAN/i420_full320.tsv --format i420 --cpu $CPU --modes public --ops encode,decode --no-verify \
    --plugin $V/qoy.so:qoy --plugin $V/pruned.so:pruned \
    --samples 1 --target-ms 1 --warmup-ms 0 --seed 1519 --hw-counters \
    --out $out 2> $B/screening_i420_full_qoy.log
  meta $tag i420_full320 $out 'samples=1 target_ms=1 warmup_ms=0 seed=1519 cpu=$CPU public --no-verify; single-round non-exclusive screening'
  snap after_$tag > $B/env_after_$tag.txt
  exit 0
fi
echo unknown phase >&2; exit 2