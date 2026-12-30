#!/usr/bin/env python3
"""Build small QEMU/ASan sample manifests from bin/data/manifest.csv (ignored raw data)."""
import csv, json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/exp24_unified_block"
B = ROOT / "bin/qoi-next-research/build-exp24"
B.mkdir(parents=True, exist_ok=True)
rows = []
with open(ROOT / "bin/data/manifest.csv", encoding="utf-8-sig", newline="") as f:
    rd = csv.DictReader(f)
    header = rd.fieldnames
    for r in rd:
        if r["kind"] == "raw" and r["layout"] in ("rgb24", "rgba32"):
            rows.append(r)
assert len(rows) == 449, len(rows)
def write_manifest(path, rs):
    with open(path, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=header)
        w.writeheader()
        for r in rs:
            w.writerow(r)
def summary(rs, name):
    return {"name": name, "items": len(rs), "rgb24": sum(1 for r in rs if r["layout"] == "rgb24"),
            "rgba32": sum(1 for r in rs if r["layout"] == "rgba32"),
            "pixels": sum(int(r["width"]) * int(r["height"]) for r in rs),
            "raw_bytes": sum(int(r["bytes"]) for r in rs)}
small = sorted(rows, key=lambda r: (int(r["bytes"]), r["item_id"] + r["layout"]))[:14]
small_rgba = sorted([r for r in rows if r["layout"] == "rgba32"], key=lambda r: (int(r["bytes"]), r["item_id"]))[:10]
q = small + [r for r in small_rgba if r not in small]
write_manifest(B / "qemu_sample.csv", q)
san = [rows[i] for i in range(0, len(rows), 8)] + sorted(rows, key=lambda r: int(r["bytes"]))[:4]
seen = set(); san2 = []
for r in san:
    k = r["item_id"] + "__" + r["layout"]
    if k not in seen:
        seen.add(k); san2.append(r)
write_manifest(B / "san_sample.csv", san2)
out = {"qemu": summary(q, "qemu"), "san": summary(san2, "san")}
(E / "results/subsets.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
print(json.dumps(out, indent=1))
