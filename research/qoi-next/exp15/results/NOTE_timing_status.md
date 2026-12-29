# EX15 timing status (non-final screening only)

- All EX15 timing files in this directory are **screening, NOT gate/final acceptance evidence**.
- `timing_v9screen.json`: CPU9, 2 rounds, 40 ms target; non-exclusive window (other agents active on CPU6); loadavg 3.49→3.85.
- `timing_v9clean.json`: CPU9, 3 rounds, 60 ms target; non-exclusive window; loadavg 3.17→3.34.
- `timing_v9quiet.json`: CPU6, 3 rounds, 60 ms target, run 04:17:31–04:17:46 in a short window approved by lead; before the run CPU6 was idle, bench.lock free, no other perf_driver; loadavg 1.34→1.27. After completion, lead cancelled this retest window and ordered immediate gate15 final quiet window; no further EX15 timing was started. The EX15 process had already exited (driver.log has `measurement done rows=24 jobs=8 samples=3 target_ms=60 warmup_ms=20 seed=1595`; pgrep for exp15/bench.py and build-exp15/driver showed no processes). Retained only as screening / window-cancelled record; not gate evidence.
- Final EX15 verification (bytes/roundtrip) is `verify_final.json`: 8 labels × 25 items, failures=[].
