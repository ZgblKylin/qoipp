#!/usr/bin/env bash
# Wait for a lower-load window (1-min loadavg < QUIET_LOAD_THRESHOLD, default 2.0), then run quiet_retest.sh.
# Bounded by QUIET_MAX_WAIT_S (default 720 s); logs to build-corpus-hot/quiet_wait.log.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
build="$root/bin/qoi-next-research/build-corpus-hot"
threshold="${QUIET_LOAD_THRESHOLD:-2.0}"
maxwait="${QUIET_MAX_WAIT_S:-720}"
start=$(date +%s)
while :; do
  la=$(cat /proc/loadavg)
  l1=${la%% *}
  now=$(date +%s)
  elapsed=$((now - start))
  printf '%s loadavg=%s elapsed=%ss threshold=%s\n' "$(date -u +%Y-%m-%dT%H:%M:%SZ)" "$la" "$elapsed" "$threshold" | tee -a "$build/quiet_wait.log"
  if awk -v a="$l1" -v t="$threshold" 'BEGIN { exit !(a < t) }'; then
    echo "[quiet_wait] threshold reached after ${elapsed}s; launching quiet_retest" | tee -a "$build/quiet_wait.log"
    break
  fi
  if [ "$elapsed" -ge "$maxwait" ]; then
    echo "[quiet_wait] timeout after ${elapsed}s; no low-load window, not running quiet retest" | tee -a "$build/quiet_wait.log"
    exit 0
  fi
  sleep 15
done
bash "$here/quiet_retest.sh" | tee -a "$build/quiet_wait.log"
