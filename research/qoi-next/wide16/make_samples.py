#!/usr/bin/env python3
"""Build small deterministic stratified sample manifests for NON-FINAL short screening.

Selection rule (declared before timing): for each layout and each provenance value,
pick the smallest and largest raw_bytes item (ties by id). These samples are for a
short CPU-pinned screening only and are NOT the acceptance dataset.
"""
import csv
import json
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
W = ROOT / "research/qoi-next/wide16"
OUT = W / "manifests/samples"
LAYOUTS = ["i420", "rgb24", "rgba32", "yuva420p"]


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    summary = {"selection_rule": "per provenance: min raw_bytes item + max raw_bytes item (ties by id); deterministic; NON-FINAL short screening only",
               "layouts": {}}
    for layout in LAYOUTS:
        with open(W / "manifests" / f"{layout}.tsv", encoding="utf-8", newline="") as f:
            reader = csv.DictReader(f, delimiter="\t")
            header = reader.fieldnames
            rows = list(reader)
        by_prov = defaultdict(list)
        for r in rows:
            by_prov[r["provenance"]].append(r)
        selected = {}
        for prov in sorted(by_prov):
            rs = sorted(by_prov[prov], key=lambda r: (int(r["raw_bytes"]), r["id"]))
            selected[rs[0]["id"]] = rs[0]
            if len(rs) > 1:
                selected[rs[-1]["id"]] = rs[-1]
        srows = [selected[i] for i in sorted(selected)]
        out = OUT / f"{layout}_strat.tsv"
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write("\t".join(header) + "\n")
            for r in srows:
                f.write("\t".join(r[h] for h in header) + "\n")
        summary["layouts"][layout] = {
            "manifest": out.relative_to(ROOT).as_posix(),
            "items": len(srows),
            "raw_bytes": sum(int(r["raw_bytes"]) for r in srows),
            "by_provenance": {p: sum(1 for r in srows if r["provenance"] == p) for p in sorted(by_prov)},
            "ids": [r["id"] for r in srows],
        }
        print(layout, len(srows), "items", summary["layouts"][layout]["raw_bytes"], "raw bytes", summary["layouts"][layout]["by_provenance"])
    (OUT / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
