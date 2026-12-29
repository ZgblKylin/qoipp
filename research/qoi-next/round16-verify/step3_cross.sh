#!/bin/bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16
V=research/qoi-next/round16-verify
ls "$B/dump_cross" | wc -l
python3 -B "$V/cross_py.py" "$B/dump_cross" | tee "$V/cross_python.txt"; echo "cross_exit=${PIPESTATUS[0]}" | tee -a "$V/cross_python.txt"