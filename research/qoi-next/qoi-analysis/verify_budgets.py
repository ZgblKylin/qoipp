"""全量复核 W8/GW8 预算：与 round6 probe/sizes.csv 逐字节对账。"""
from __future__ import annotations
import csv, json, sys, time
from pathlib import Path
import numpy as np
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE))
import budget_w8
ROWS = list(csv.DictReader(open(ROOT / "bin/qoi-next-research/review-rate6/sizes.csv", encoding="utf-8-sig", newline="")))
ITEMS = {r["id"]: r for r in csv.DictReader(open(ROOT / "research/qoi-next/realset/results/dataset_items.csv", encoding="utf-8-sig", newline=""))}
RAW = ROOT / "bin/qoi-next-research/data/round6/raw"
start = time.time(); mismatches = []; checks = 0; raw_files = 0
for r in ROWS:
    if r["layout"] == "nv12":
        src = next(x for x in ROWS if x["item"] == r["item"] and x["layout"] == "i420")
        for col in ("ref","base","noTags","full","W16","H16","W8","H8","GW16","GH16","GW8","GH8"):
            if r[col] != src[col]: mismatches.append([r["item"], "nv12", col, r[col], src[col]])
        checks += 1
        continue
    it = ITEMS[r["item"]]
    folder = {"window":"windows","game":"games","photo":"photos","auto":"auto"}[it["category"]]
    stem = r["item"][5:] if it["category"] == "auto" else r["item"]
    raw = np.fromfile(RAW / folder / (stem + "_" + r["layout"] + ".raw"), dtype=np.uint8)
    raw_files += 1
    w, h = int(it["width"]), int(it["height"])
    if r["layout"] == "rgb24":
        for col, green in (("W8", False), ("GW8", True)):
            b = budget_w8.budget_rgb24(raw, w, h, green=green)
            checks += 1
            if b["total_bytes"] != int(r[col]):
                mismatches.append([r["item"], r["layout"], col, b["total_bytes"], r[col]])
    else:
        b = budget_w8.budget_i420(raw, w, h)
        for col in ("W8", "GW8"):
            checks += 1
            if b["total_bytes"] != int(r[col]):
                mismatches.append([r["item"], r["layout"], col, b["total_bytes"], r[col]])
result = {"sizes_rows": len(ROWS), "raw_files_read": raw_files, "w8_gw8_budget_checks": checks,
          "mismatch_count": len(mismatches), "mismatches": mismatches[:30],
          "non_nv12_rows": raw_files, "nv12_rows_equal_to_i420_checked": 30,
          "scope": "全部 196 行；166 个非 NV12 raw 分别复算 W8 与 GW8（I420 二者相等），30 个 NV12 对比同项 I420 的 12 列。",
          "seconds": round(time.time() - start, 2)}
json.dump(result, open(HERE / "verification.json", "w", encoding="utf-8"), ensure_ascii=False, indent=2)
print(json.dumps(result, ensure_ascii=False, indent=2))
