#!/usr/bin/env python3
"""Final consistency check for wide16 deliverables (read-only)."""
import csv
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
W = ROOT / "research/qoi-next/wide16"
RES = W / "results"
EXPECT = {"i420": 400, "rgb24": 292, "rgba32": 157, "yuva420p": 157, "nv12": 118, "nv12a": 15}
HEADER = ["id", "layout", "stratum", "category", "width", "height", "raw_path", "raw_bytes",
          "raw_sha256", "group", "provenance"]
errors = []
summary = json.loads((RES / "wide_summary.json").read_text(encoding="utf-8"))
for layout, n in EXPECT.items():
    with open(W / "manifests" / f"{layout}.tsv", encoding="utf-8", newline="") as f:
        rd = csv.DictReader(f, delimiter="\t")
        if rd.fieldnames != HEADER:
            errors.append(f"{layout} manifest header {rd.fieldnames}")
        rows = list(rd)
    if len(rows) != n:
        errors.append(f"{layout} manifest rows {len(rows)} != {n}")
    if len({r["id"] for r in rows}) != n:
        errors.append(f"{layout} duplicate ids")
    if any(not (ROOT / r["raw_path"]).is_file() for r in rows):
        errors.append(f"{layout} missing raw path")
    if any(r["layout"] != layout for r in rows):
        errors.append(f"{layout} wrong layout column")
    rawp = RES / "raw" / f"verify_{layout}.tsv"
    with open(rawp, encoding="utf-8", newline="") as f:
        rr = list(csv.DictReader(f, delimiter="\t"))
    if len(rr) != 2 * n:
        errors.append(f"{layout} verify rows {len(rr)} != {2*n}")
    bad = [r for r in rr if r["roundtrip_ok"] != "1" or r["codec_roundtrip_ok"] != "1"
           or r["conversion_ok"] != "1" or r["encode_rc"] != "0" or r["decode_rc"] != "0"]
    if bad:
        errors.append(f"{layout} bad verify rows {len(bad)}")
    if len({r["plugin_label"] for r in rr}) != 2:
        errors.append(f"{layout} unexpected label count")
    ls = summary["layouts"][layout]
    if ls["items"] != n or ls["failures"] or not ls["correctness"]["all_roundtrip_ok"]:
        errors.append(f"{layout} summary mismatch/failures")
    if ls["wins"] + ls["ties"] + ls["losses"] != n:
        errors.append(f"{layout} wins/ties/losses sum")
    csv_p = RES / f"wide_{layout}.csv"
    with open(csv_p, encoding="utf-8", newline="") as f:
        cr = list(csv.DictReader(f))
    if len(cr) != n:
        errors.append(f"{layout} wide csv rows {len(cr)} != {n}")
    if (RES / f"wide_{layout}.json").is_file() is False:
        errors.append(f"{layout} wide json missing")
rec = json.loads((RES / "recompute_exp16.json").read_text(encoding="utf-8"))
if not rec["all_match"]:
    errors.append("recompute_exp16 all_match false")
overlap = json.loads((RES / "perf14_overlap.json").read_text(encoding="utf-8"))
for lay, ov in overlap["layouts"].items():
    if not ov["all_fixed_items_present"] or not ov["all_shared_raw_sha_match"]:
        errors.append(f"{lay} overlap flags false")
ms = json.loads((RES / "manifest_summary.json").read_text(encoding="utf-8"))
if not ms["checks"]["all_ok"] or ms["items"] != 474 or ms["included_raw_rows"] != sum(EXPECT.values()):
    errors.append("manifest_summary checks failed")
for req in ["REPORT.md", "PLAN.md", "progress.md", "results/timing_screen_wide16.json",
            "results/manifest_audit.csv"]:
    if not (W / req).is_file():
        errors.append(f"missing {req}")
print("EXPECTED_ITEMS", sum(EXPECT.values()), "raw_bytes", summary["layouts"]["i420"]["raw_bytes_total"] + 0)
print("TOTAL_EX16", sum(summary["layouts"][k]["ex16_total_stream_bytes"] for k in EXPECT),
      "TOTAL_UPSTREAM", sum(summary["layouts"][k]["upstream_total_stream_bytes"] for k in EXPECT))
print("W/T/L", sum(summary["layouts"][k]["wins"] for k in EXPECT),
      sum(summary["layouts"][k]["ties"] for k in EXPECT),
      sum(summary["layouts"][k]["losses"] for k in EXPECT))
print("recompute sets", len(rec["sets"]), "all_match", rec["all_match"])
print("VALIDATION", "OK" if not errors else "FAILED")
for e in errors:
    print("ERROR:", e)
sys.exit(0 if not errors else 1)
