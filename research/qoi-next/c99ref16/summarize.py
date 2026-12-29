#!/usr/bin/env python3
"""Aggregate QNC3 verify/timing JSONs into results/bytes_summary.{csv,json}."""
import json, csv
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
RES = ROOT / "research/qoi-next/c99ref16/results"
MANIFESTS = ["i420_strat", "i420_full320", "yuva_strat", "yuva_full119", "bear_i420", "bear_yuva",
             "new4_i420", "new4_yuva", "rgb_strat", "rgb_full59", "rgba_strat", "rgba_full148",
             "bear_rgba", "new4_rgba"]
rows = []
for m in MANIFESTS:
    p = RES / f"verify_{m}.json"
    if not p.exists():
        continue
    d = json.loads(p.read_text())
    c = d["comparisons"].get("qnc3")
    if not c:
        continue
    rows.append({"manifest": m, "format": d["format"], "items": d["items"], "failures": len(d["failures"]),
                 "qnc3_bytes": d["labels"]["qnc3"]["total_stream_bytes"], "base": c["base"],
                 "base_bytes": d["labels"][c["base"]]["total_stream_bytes"], "delta_bytes": c["vs_base_total_delta"],
                 "delta_pct": c["vs_base_pct"], "strict_smaller": c["vs_base_strict_smaller"],
                 "ties": c["vs_base_ties"], "not_smaller": c["vs_base_not_smaller_count"],
                 "not_smaller_items": [(x["item"], x["delta"]) for x in c["vs_base_not_smaller"]]})
with (RES / "bytes_summary.csv").open("w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["manifest", "format", "items", "failures", "qnc3_bytes", "base", "base_bytes", "delta_bytes", "delta_pct", "strict_smaller", "ties", "not_smaller"])
    for r in rows:
        w.writerow([r[k] for k in ["manifest", "format", "items", "failures", "qnc3_bytes", "base", "base_bytes", "delta_bytes", "delta_pct", "strict_smaller", "ties", "not_smaller"]])
(RES / "bytes_summary.json").write_text(json.dumps(rows, indent=1))
print("manifest        items  qnc3_bytes     base        base_bytes     delta_pct  wins/items  not_smaller")
for r in rows:
    print(f"{r['manifest']:15s} {r['items']:5d} {r['qnc3_bytes']:12d}  {r['base']:8s} {r['base_bytes']:12d}  {r['delta_pct']:8.3f}  {r['strict_smaller']:5d}/{r['items']:<5d} {r['not_smaller']:5d}")
    if r["not_smaller_items"]:
        print("   ", r["not_smaller_items"][:20])
