#!/usr/bin/env python3
"""Build deterministic subsets for exp23: 102-item fixed subset matching c99ref21_yuv timing_422_subset_ids,
plus small QEMU and ASan sample manifests. Source: bin/data/manifest.csv (ignored raw data)."""
import csv, json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/exp23_yuv444"
B = ROOT / "bin/qoi-next-research/build-exp23-yuv444"
B.mkdir(parents=True, exist_ok=True)
rows = []
with open(ROOT / "bin/data/manifest.csv", encoding="utf-8-sig", newline="") as f:
    rd = csv.DictReader(f)
    header = rd.fieldnames
    for r in rd:
        if r["kind"] == "raw" and r["layout"] in ("rgb24", "rgba32"):
            rows.append(r)
assert len(rows) == 449, len(rows)
by_id = {r["item_id"] + "__" + r["layout"]: r for r in rows}
ids = [x.strip() for x in (ROOT / "research/qoi-next/c99ref21_yuv/results/timing_422_subset_ids.txt").read_text().splitlines() if x.strip()]
assert len(ids) == 102 and all(i in by_id for i in ids)
def write_manifest(path, rs):
    with open(path, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=header)
        w.writeheader()
        for r in rs:
            w.writerow(r)
sub = [by_id[i] for i in ids]
write_manifest(B / "subset_102.csv", sub)
def summary(rs, name):
    return {
        "name": name, "items": len(rs),
        "rgb24": sum(1 for r in rs if r["layout"] == "rgb24"),
        "rgba32": sum(1 for r in rs if r["layout"] == "rgba32"),
        "pixels": sum(int(r["width"]) * int(r["height"]) for r in rs),
        "i444_raw_bytes": sum(3 * int(r["width"]) * int(r["height"]) for r in rs),
        "yuva444p_raw_bytes": sum(4 * int(r["width"]) * int(r["height"]) for r in rs),
        "categories": len({r["category"] for r in rs}),
        "ids": [r["item_id"] + "__" + r["layout"] for r in rs],
    }
s102 = summary(sub, "subset_102_c99ref21_422_ids")
(E / "results/subset_102.json").write_text(json.dumps(s102, indent=1), encoding="utf-8")
(E / "results/subset_102_ids.txt").write_text("\n".join(s102["ids"]) + "\n", encoding="utf-8")
# QEMU: 24 smallest items, capped at 1MB source raw so QEMU runtime stays modest; include both layouts.
small = sorted(rows, key=lambda r: (int(r["bytes"]), r["item_id"] + r["layout"]))[:14]
small_rgba = sorted([r for r in rows if r["layout"] == "rgba32"], key=lambda r: (int(r["bytes"]), r["item_id"]))[:10]
q = small + [r for r in small_rgba if r not in small]
write_manifest(B / "qemu_sample.csv", q)
# ASan: every 8th row (57) + the smallest 4 rows
san = [rows[i] for i in range(0, len(rows), 8)] + sorted(rows, key=lambda r: int(r["bytes"]))[:4]
seen = set(); san2 = []
for r in san:
    k = r["item_id"] + "__" + r["layout"]
    if k not in seen:
        seen.add(k); san2.append(r)
write_manifest(B / "san_sample.csv", san2)
print(json.dumps({"subset102": {k: v for k, v in s102.items() if k != "ids"},
                  "qemu": summary(q, "qemu"), "san": summary(san2, "san")}, indent=1))
