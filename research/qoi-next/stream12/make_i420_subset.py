#!/usr/bin/env python3
"""Build the deterministic 30-item stratified I420 full-suite subset manifest.
14 video rows (all) + 16 review-rate8 rows sampled by reference stream size.
Design/regression set only; not a new holdout.
"""
import os
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
BUILD = os.path.join(ROOT, "bin", "qoi-next-research", "build-stream12")
src = os.path.join(BUILD, "actual_i420.tsv")
rows = [l.rstrip("\n").split("\t") for l in open(src, encoding="utf-8")][1:]
review = [r for r in rows if not r[0].startswith("r9v")]
video = [r for r in rows if r[0].startswith("r9v")]
review.sort(key=lambda r: os.path.getsize(os.path.join(ROOT, r[5])))
idx = [0, 2, 10, 30, 50, 70, 90, 120, 150, 180, 210, 240, 265, 285, 297, 303]
sel = [review[i] for i in idx] + video
out = os.path.join(BUILD, "actual_i420_full_subset.tsv")
with open(out, "w", newline="", encoding="utf-8") as f:
    f.write("id\tflags\tw\th\traw\tref\n")
    for r in sel:
        f.write("\t".join(r) + "\n")
print("subset=%d review=%d video=%d ref_bytes=%d" % (len(sel), len(idx), len(video),
      sum(os.path.getsize(os.path.join(ROOT, r[5])) for r in sel)))
