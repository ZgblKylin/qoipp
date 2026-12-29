#!/usr/bin/env python3
import json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
W = ROOT / "research/qoi-next/wide16"
s = json.loads((W / "results/wide_summary.json").read_text(encoding="utf-8"))
ov = json.loads((W / "results/perf14_overlap.json").read_text(encoding="utf-8"))
ms = json.loads((W / "results/manifest_summary.json").read_text(encoding="utf-8"))
for lay, r in s["layouts"].items():
    print("===", lay, "items", r["items"], "wins", r["wins"], "ties", r["ties"], "losses", r["losses"],
          "failures", len(r["failures"]), "pct", r["pct_vs_upstream"])
    for l in r["loss_items"]:
        print("  LOSS", l)
    if lay in ov["layouts"]:
        b = ov["layouts"][lay]["baseline_full"]
        u = ov["layouts"][lay]["union_of_all_fixed_sets"]
        lossids = {l["id"] for l in r["loss_items"]}
        print("  losses_in_baseline_wide_only:", sorted(lossids & set(b["wide_only_ids"])))
        print("  losses_in_full_set:", sorted(lossids - set(b["wide_only_ids"])))
        print("  baseline_wide_only:", b["wide_only_count"], "by_prov", b["by_provenance"], "by_era", b["by_era"])
        print("  union_wide_only:", u["wide_only_count"], "by_prov", u["by_provenance"], "by_era", u["by_era"])
print("--- duplicate groups")
for g in ms["checks"]["duplicate_content_groups_detail"]:
    print([f["id"] + "/" + f["layout"] for f in g["files"]], g["sha256"][:12])
print("--- checks", ms["checks"]["file_check_counts"], "groups", ms["checks"]["duplicate_content_groups"])
print("--- per-layout stats")
for lay, v in ms["layout_info"].items():
    print(lay, v["items"], v["raw_bytes_total"], v["width_height_min_max"], v["by_provenance"])
