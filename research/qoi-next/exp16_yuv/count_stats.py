#!/usr/bin/env python3
"""Compile-free wrapper: runs the counting build over manifests and writes mode_counts JSON."""
import sys, json, subprocess as sp
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-exp16-yuv"
E = ROOT / "research/qoi-next/exp16_yuv"
RES = E / "results"
NAMES = {}
for i in range(16):
    NAMES[i] = f"enc_tag{i}_blocks"
    NAMES[16 + i] = f"enc_tag{i}_payload_bytes"
NAMES.update({32: "normal_groups", 33: "yuva_kind3_groups", 34: "yuva_A_up_groups",
              35: "yuva_A_const_groups", 36: "yuva_A_tags_groups", 37: "left_run_tokens",
              38: "up_run_tokens", 39: "left_run_groups", 40: "up_run_groups"})
tag = sys.argv[1]
manifests = sys.argv[2:]
r = sp.run([str(B / "count_stats")] + manifests, cwd=ROOT, check=True, capture_output=True, text=True)
rep = json.loads(r.stdout)
counts = rep["counters"]
rep["counters_named"] = {NAMES[i]: counts[i] for i in sorted(NAMES)}
rep["tag"] = tag
rep["manifests"] = manifests
out = RES / f"mode_counts_{tag}.json"
out.write_text(json.dumps(rep, indent=1))
print(json.dumps(rep["counters_named"], indent=1))
