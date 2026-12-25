#!/usr/bin/env bash
# Wait for a genuinely idle window, then run a second (quiet) set of rounds.
# A window requires QN_ISA_QUIET_THRESHOLD (default 1.2) 1-min loadavg, no
# cc1plus, and no other benchmark/test process under bin/qoi-next-research/build-*.
# Bounded by QN_ISA_QUIET_MAX_WAIT_S (default 1500 s); logs quiet_wait.log.
set -uo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
OUT="$ROOT/research/qoi-next/isa-opt/results"
LOG="$OUT/quiet_wait.log"
THRESH="${QN_ISA_QUIET_THRESHOLD:-1.2}"
MAXWAIT="${QN_ISA_QUIET_MAX_WAIT_S:-1500}"
VARIANTS="${QN_ISA_QUIET_VARIANTS:-base_sse2 mavx2_flags opt_ssse3 opt_avx2 opt_avx2_nt opt_avx2_nt_all}"
ROUNDS="${QN_ISA_QUIET_ROUNDS:-4 5 6}"
PREFIX="${QN_ISA_QUIET_PREFIX:-quiet_round}"
start=$(date +%s)
quiet_streak=0
while :; do
  la=$(cat /proc/loadavg)
  l1=${la%% *}
  busy=$(ps -eo args | grep -E "bin/qoi-next-research/build-[A-Za-z0-9_-]+/[^ ]+" | grep -v grep | grep -vc "quiet_when_idle" || true)
  cc=$(ps -eo comm | grep -cE "^cc1plus$" || true)
  now=$(date +%s); elapsed=$((now - start))
  printf "%s loadavg=%s busy_bench=%s cc1plus=%s elapsed=%ss threshold=%s\n" "$(date -u +%Y-%m-%dT%H:%M:%SZ)" "$la" "$busy" "$cc" "$elapsed" "$THRESH" | tee -a "$LOG"
  if awk -v a="$l1" -v t="$THRESH" "BEGIN { exit !(a < t) }" && [ "$busy" -eq 0 ] && [ "$cc" -eq 0 ]; then
    quiet_streak=$((quiet_streak + 1))
  else
    quiet_streak=0
  fi
  if [ "$quiet_streak" -ge 2 ]; then
    echo "[quiet_wait] idle window reached after ${elapsed}s; launching quiet benchmark" | tee -a "$LOG"
    break
  fi
  if [ "$elapsed" -ge "$MAXWAIT" ]; then
    echo "[quiet_wait] timeout after ${elapsed}s; no idle window, not running quiet retest" | tee -a "$LOG"
    exit 0
  fi
  sleep 10
done
QN_ISA_BENCH_VARIANTS="$VARIANTS" QN_ISA_ROUNDS="$ROUNDS" QN_ISA_ROUND_PREFIX="$PREFIX" QN_ISA_SAMPLES=25 bash "$SCRIPT_DIR/run_bench.sh" | tee -a "$LOG"
