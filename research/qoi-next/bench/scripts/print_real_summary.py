#!/usr/bin/env python3
"""Print relative effects of the reduced variant set on the 4K real scenarios."""
import csv, sys
from pathlib import Path
root = Path(__file__).resolve().parents[1]
rows = list(csv.DictReader(open(root / "results" / "core.csv", encoding="utf-8")))
by = {(r["scenario"], r["op"]): r for r in rows}
for s in ["real/win_img0/rgb24", "real/win_img0/i420", "real/win_img0/nv12",
          "real/win_img28/rgb24", "real/win_img28/i420", "real/win_img28/nv12"]:
    b = by[(s, "proto-default")]
    print("==", s, "default bps", b["bps"])
    for op in ["proto-diff4", "proto-dict-none", "proto-dict-fifo", "proto-rgb-transform",
               "proto-pred-gradient", "proto-rawskip-8", "proto-longmatch", "proto-tag16",
               "proto-slice16", "proto-swar"]:
        a = by.get((s, op))
        if a:
            print("  %-20s bps %7.3f (%+6.2f%%) enc x%.2f dec x%.2f" % (
                op, float(a["bps"]), (float(a["bps"]) / float(b["bps"]) - 1) * 100,
                float(a["enc_mpps"]) / float(b["enc_mpps"]),
                float(a["dec_mpps"]) / float(b["dec_mpps"])))
        else:
            print("  %-20s (not measured)" % op)
