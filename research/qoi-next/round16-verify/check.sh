#!/bin/bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/bin/qoi-next-research/build-verify16
pgrep -af 'perf_driver_own|step5_all_verify' || true
ls -d run_* 2>/dev/null
for d in run_*; do echo "$d $(tail -1 $d/log.txt 2>/dev/null)"; done