#!/usr/bin/env python3
"""Aggregate YUV9 306-stream 8-config matrix, regressions, focus items and validation."""
import csv
import json
import shutil
import statistics
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
B = ROOT / "bin/qoi-next-research/build-yuv9"
R = ROOT / "research/qoi-next"
OUT = R / "yuv9/results"
OUT.mkdir(parents=True, exist_ok=True)


def read_csv(path):
    with open(path, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def write_csv(path, rows, fields=None):
    if fields is None:
        fields = list(rows[0].keys()) if rows else []
    with open(path, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader(); w.writerows(rows)


def rnd(x, n=8):
    return round(x, n)


i420 = read_csv(ROOT / "bin/qoi-next-research/review-rate8/i420.csv")
oracle = read_csv(B / "results/oracle_bits.csv")
mat = {m: read_csv(B / f"results/matrix_flags_{m}.csv") for m in range(8)}
names = ["base", "tail", "tagOnly", "tailTag", "rowOnly", "tailRow", "tagRow", "tailTagRow"]
CSV_COLS = {"base": 0, "tail": 1, "tailTag": 3, "tailTagRow": 7, "rowOnly": 4, "tailRow": 5}
csv_by_id = {r["id"]: r for r in i420}
oracle_by_id = {r["id"]: r for r in oracle}
assert len(i420) == 306 and len(oracle) == 306
assert sum(int(r["csv_six_match"]) for r in oracle) == 306
assert sum(int(r["attr_match"]) for r in oracle) == 306
all_ids = [r["id"] for r in i420]
assert len(set(all_ids)) == 306
assert {r["id"] for r in mat[0]} == set(all_ids)

# 1. Matrix hard checks and CSV column parity.
matrix_checks = {}
for m in range(8):
    rows = mat[m]
    assert len(rows) == 306
    assert [r["id"] for r in rows] == all_ids
    for col in ["byte_match", "bits_match", "roundtrip_exact", "single_pass_ok", "decode_stats_match"]:
        assert all(r[col] == "1" for r in rows), (m, col)
    matrix_checks[names[m]] = {
        "mask": m, "cases": 306,
        "roundtrip": sum(r["roundtrip_exact"] == "1" for r in rows),
        "byte_parity": sum(r["byte_match"] == "1" for r in rows),
        "bits_parity": sum(r["bits_match"] == "1" for r in rows),
        "single_pass": sum(r["single_pass_ok"] == "1" for r in rows),
        "decode_stats": sum(r["decode_stats_match"] == "1" for r in rows),
        "bytes_total": sum(int(r["encoded_bytes"]) for r in rows),
    }
    assert matrix_checks[names[m]]["bytes_total"] == sum(int(csv_by_id[r["id"]][names[m]]) for r in rows) if names[m] in CSV_COLS else True

# Explicit parity against the six i420.csv columns.
for name, mask in CSV_COLS.items():
    for r in mat[mask]:
        assert int(r["encoded_bytes"]) == int(csv_by_id[r["id"]][name]), (name, r["id"])

# 2. Per-config summaries.
base_bytes = {r["id"]: int(r["encoded_bytes"]) for r in mat[0]}
configs = []
for m in range(8):
    rows = mat[m]
    raw = sum(int(r["raw_bytes"]) for r in rows)
    qoy = sum(int(r["qoy_ref"]) for r in rows)
    enc = sum(int(r["encoded_bytes"]) for r in rows)
    wins = [r for r in rows if int(r["encoded_bytes"]) < int(r["qoy_ref"])]
    losses = [r for r in rows if int(r["encoded_bytes"]) >= int(r["qoy_ref"])]
    regs = [r for r in rows if int(r["encoded_bytes"]) > base_bytes[r["id"]]]
    extra = sum(int(r["encoded_bytes"]) - base_bytes[r["id"]] for r in regs)
    maxreg = max(regs, key=lambda r: int(r["encoded_bytes"]) - base_bytes[r["id"]], default=None)
    # margins: positive saving = qoy - bytes
    win_margins = [(int(r["qoy_ref"]) - int(r["encoded_bytes"]), r["id"],
                    (int(r["qoy_ref"]) - int(r["encoded_bytes"])) / int(r["qoy_ref"]) * 100.0) for r in wins]
    min_abs = min(win_margins, key=lambda x: x[0]) if win_margins else None
    min_pct = min(win_margins, key=lambda x: x[2]) if win_margins else None
    if losses:
        loss_m = min(((int(r["encoded_bytes"]) - int(r["qoy_ref"]), r["id"],
                       (int(r["encoded_bytes"]) - int(r["qoy_ref"])) / int(r["qoy_ref"]) * 100.0) for r in losses), key=lambda x: x[0])
        closest_loss = {"id": loss_m[1], "excess_bytes": loss_m[0], "excess_pct": rnd(loss_m[2], 6)}
    else:
        closest_loss = None
    c = {
        "mask": m, "config": names[m], "cases": len(rows), "raw_bytes": raw,
        "qoy_total": qoy, "bytes_total": enc, "delta_bytes": enc - qoy,
        "saving_bytes": qoy - enc, "saving_pct": rnd((qoy - enc) / qoy * 100.0, 6),
        "ratio": rnd(enc / qoy, 8),
        "wins": len(wins), "losses": len(losses),
        "regressions_vs_base": len(regs),
        "equal_vs_base": sum(int(r["encoded_bytes"]) == base_bytes[r["id"]] for r in rows),
        "improved_vs_base": sum(int(r["encoded_bytes"]) < base_bytes[r["id"]] for r in rows),
        "extra_bytes_vs_base": extra,
        "max_extra_vs_base": (int(maxreg["encoded_bytes"]) - base_bytes[maxreg["id"]]) if maxreg else 0,
        "max_extra_vs_base_id": maxreg["id"] if maxreg else "",
        "min_winner_saving_bytes": {"id": min_abs[1], "saving_bytes": min_abs[0], "saving_pct": rnd(min_abs[2], 6)} if min_abs else None,
        "min_winner_saving_pct": {"id": min_pct[1], "saving_bytes": min_pct[0], "saving_pct": rnd(min_pct[2], 6)} if min_pct else None,
        "closest_loser": closest_loss,
        "csv_column": names[m] if names[m] in CSV_COLS else "",
    }
    configs.append(c)
write_csv(OUT / "ablation_summary.csv", [{k: (json.dumps(v, ensure_ascii=False) if isinstance(v, (dict, list)) else v)
                                           for k, v in c.items()} for c in configs])

# 3. Per-dataset summaries.
by_ds_rows = []
for m in range(8):
    for ds in ["main", "round8", "ui"]:
        rows = [r for r in mat[m] if r["dataset"] == ds]
        qoy = sum(int(r["qoy_ref"]) for r in rows)
        enc = sum(int(r["encoded_bytes"]) for r in rows)
        regs = [r for r in rows if int(r["encoded_bytes"]) > base_bytes[r["id"]]]
        extra = sum(int(r["encoded_bytes"]) - base_bytes[r["id"]] for r in regs)
        by_ds_rows.append({
            "mask": m, "config": names[m], "dataset": ds, "items": len(rows),
            "wins": sum(int(r["encoded_bytes"]) < int(r["qoy_ref"]) for r in rows),
            "losses": sum(int(r["encoded_bytes"]) >= int(r["qoy_ref"]) for r in rows),
            "qoy_total": qoy, "bytes_total": enc, "delta_bytes": enc - qoy,
            "saving_pct": rnd((qoy - enc) / qoy * 100.0, 6), "ratio": rnd(enc / qoy, 8),
            "regressions_vs_base": len(regs), "extra_bytes_vs_base": extra,
        })
write_csv(OUT / "ablation_by_dataset.csv", by_ds_rows)

# 4. Focus items: hphoto01 and the five windows, all eight actual configs.
focus_ids = ["hphoto01", "win07", "win08", "win09", "win10", "win12"]
by_mask_id = {m: {r["id"]: r for r in mat[m]} for m in range(8)}
focus_rows = []
for id in focus_ids:
    o = by_mask_id[7][id]
    row = {"id": id, "dataset": o["dataset"], "width": o["width"], "height": o["height"],
           "qoy": int(o["qoy_ref"])}
    for m in range(8):
        row[names[m]] = int(by_mask_id[m][id]["encoded_bytes"])
    for name in ["base", "tail", "tailTag", "tailTagRow"]:
        row["win_" + name] = int(row[name] < row["qoy"])
    focus_rows.append(row)
write_csv(OUT / "focus_transitions.csv", focus_rows)

# 5. Tail-length histogram from oracle (geometry-based, all 306, all rows).
tail_fields = [f"tail_n{n}" for n in range(1, 16)]
hist_by_ds = {}
for ds in ["main", "round8", "ui"]:
    rows = [r for r in oracle if r["dataset"] == ds]
    hist_by_ds[ds] = {n: sum(int(r[f"tail_n{n}"]) for r in rows) for n in range(1, 16)}
hist_total = {n: sum(hist_by_ds[ds][n] for ds in hist_by_ds) for n in range(1, 16)}
hist_rows = []
for n in range(1, 16):
    row = {"n": n}
    for ds in ["main", "round8", "ui"]:
        row[ds] = hist_by_ds[ds][n]
    row["total"] = hist_total[n]
    hist_rows.append(row)
write_csv(OUT / "tail_histogram.csv", hist_rows)

# 6. Regressions vs old base and QOY losers by config.
reg_rows = []
loss_rows = []
for m in range(8):
    for r in mat[m]:
        b = int(r["encoded_bytes"]); base = base_bytes[r["id"]]; qoy = int(r["qoy_ref"])
        if b > base:
            reg_rows.append({"mask": m, "config": names[m], "dataset": r["dataset"], "id": r["id"],
                             "base_bytes": base, "bytes": b, "extra_bytes": b - base,
                             "extra_pct": rnd((b - base) / base * 100.0, 6)})
        if b >= qoy:
            loss_rows.append({"mask": m, "config": names[m], "dataset": r["dataset"], "id": r["id"],
                              "qoy": qoy, "bytes": b, "delta_bytes": b - qoy,
                              "delta_pct": rnd((b - qoy) / qoy * 100.0, 6)})
write_csv(OUT / "regressions_vs_base.csv", reg_rows)
write_csv(OUT / "losses_vs_qoy.csv", loss_rows)

# 7. Validation summaries from bin results if present.
def maybe_csv(name):
    p = B / "results" / name
    if p.exists():
        return read_csv(p)
    return None

boundary = maybe_csv("boundary_summary.csv")
errors = maybe_csv("errors_summary.csv")
version = maybe_csv("version_reject.csv")
validation = {}
if boundary:
    validation["boundary"] = {"checks": sum(int(r["checks"]) for r in boundary),
                              "passed": sum(int(r["passed"]) for r in boundary),
                              "by_suite": {r["suite"]: [int(r["checks"]), int(r["passed"])] for r in boundary}}
if errors:
    validation["errors"] = {"cases": sum(int(r["cases"]) for r in errors),
                            "passed": sum(int(r["passed"]) for r in errors),
                            "by_scope_test": {r["scope"] + "/" + r["test"]: [int(r["cases"]), int(r["passed"])] for r in errors}}
if version is not None:
    validation["version_reject"] = {"cases": len(version), "passed": sum(str(r.get("pass", r.get("passed", "0"))).lower() in ("1", "true") for r in version),
                                    "rows": version}

oracle_summary = {
    "cases": len(oracle), "csv_six_match": sum(int(r["csv_six_match"]) for r in oracle),
    "attr_match": sum(int(r["attr_match"]) for r in oracle),
    "raw_tail_bytes": sum(int(r["rawTailBytes"]) for r in oracle),
    "tail_code_bits": sum(int(r["tailCodeBits"]) for r in oracle),
    "same_rows": sum(int(r["sameRows"]) for r in oracle),
    "total_rows": sum(int(r["totalRows"]) for r in oracle),
    "tail_histogram": {str(n): hist_total[n] for n in range(1, 16)},
    "tail_blocks_total": sum(hist_total.values()),
}
# 7b. Supplemental round9-newdata (14 new video I420 frames; outside the 306 total).
supp_rows = read_csv(OUT / "round9_newdata_flags7.csv")
supp_items = read_csv(R / "round9-newdata/results/video_items.csv")
assert len(supp_rows) == 14 == len(supp_items)
for r in supp_rows:
    assert r["roundtrip_exact"] == "1" and r["bits_match"] == "1" and r["single_pass_ok"] == "1"
    assert r["result"] in ("<", "=", ">")
supp_qoy = sum(int(r["qoy_ref"]) for r in supp_rows)
supp_bytes = sum(int(r["encoded_bytes"]) for r in supp_rows)
supp_raw = sum(int(r["raw_bytes"]) for r in supp_rows)
supp_groups = []
for sk in sorted({r["source_kind"] for r in supp_rows}):
    rows = [r for r in supp_rows if r["source_kind"] == sk]
    q = sum(int(r["qoy_ref"]) for r in rows); b = sum(int(r["encoded_bytes"]) for r in rows)
    supp_groups.append({"source_kind": sk, "items": len(rows),
                        "wins": sum(r["result"] == "<" for r in rows),
                        "qoy_total": q, "bytes_total": b, "delta_bytes": b - q,
                        "saving_pct": rnd((q - b) / q * 100.0, 6), "ratio": rnd(b / q, 8)})
supp_saving = [(int(r["qoy_ref"]) - int(r["encoded_bytes"]), r["id"],
                (int(r["qoy_ref"]) - int(r["encoded_bytes"])) / int(r["qoy_ref"]) * 100.0) for r in supp_rows]
supp_min = min(supp_saving, key=lambda x: x[2]); supp_max = max(supp_saving, key=lambda x: x[2])
import hashlib
supp_raw_sha = []
for it in supp_items:
    rp = ROOT / "bin/qoi-next-research/data/round9/video" / (it["id"] + "_i420.raw")
    h = hashlib.sha256(rp.read_bytes()).hexdigest()
    supp_raw_sha.append({"id": it["id"], "raw_bytes": rp.stat().st_size, "sha_match": int(h == it["i420_sha256"]),
                         "expected_sha256": it["i420_sha256"], "actual_sha256": h})
assert all(r["sha_match"] == 1 for r in supp_raw_sha)
write_csv(OUT / "round9_newdata_raw_sha_check.csv", supp_raw_sha,
          ["id", "raw_bytes", "sha_match", "expected_sha256", "actual_sha256"])
write_csv(OUT / "round9_newdata_groups.csv", supp_groups,
          ["source_kind", "items", "wins", "qoy_total", "bytes_total", "delta_bytes", "saving_pct", "ratio"])
supp_summary = {
    "note": "round9-newdata 14 new video I420 frames (8 screen_recording, 6 pelican_test_4k); independent supplement, NOT included in 306 totals",
    "cases": len(supp_rows), "roundtrip": sum(r["roundtrip_exact"] == "1" for r in supp_rows),
    "bits_parity": sum(r["bits_match"] == "1" for r in supp_rows),
    "single_pass": sum(r["single_pass_ok"] == "1" for r in supp_rows),
    "raw_bytes": supp_raw, "qoy_total": supp_qoy, "bytes_total": supp_bytes,
    "delta_bytes": supp_bytes - supp_qoy, "saving_bytes": supp_qoy - supp_bytes,
    "saving_pct": rnd((supp_qoy - supp_bytes) / supp_qoy * 100.0, 6),
    "ratio": rnd(supp_bytes / supp_qoy, 8),
    "wins": sum(r["result"] == "<" for r in supp_rows),
    "equal": sum(r["result"] == "=" for r in supp_rows),
    "losses": sum(r["result"] == ">" for r in supp_rows),
    "groups": supp_groups,
    "min_saving": {"id": supp_min[1], "saving_bytes": supp_min[0], "saving_pct": rnd(supp_min[2], 6)},
    "max_saving": {"id": supp_max[1], "saving_bytes": supp_max[0], "saving_pct": rnd(supp_max[2], 6)},
    "raw_sha256_match": sum(r["sha_match"] for r in supp_raw_sha),
    "rows": supp_rows,
}
with open(OUT / "round9_newdata_summary.json", "w", encoding="utf-8") as f:
    json.dump(supp_summary, f, ensure_ascii=False, indent=2)


summary = {
    "format": "YUV9 I420 research codec (QNY9 v2, flags 0..7; scalar single-pass)",
    "datasets": {"main": 175, "round8": 59, "ui": 72, "cases": 306},
    "raw_bytes_total": sum(int(r["raw_bytes"]) for r in mat[0]),
    "qoy_total": sum(int(r["qoy_ref"]) for r in mat[0]),
    "oracle": oracle_summary,
    "matrix_checks": matrix_checks,
    "matrix_cases_total": sum(c["cases"] for c in configs),
    "configs": configs,
    "by_dataset": by_ds_rows,
    "focus": focus_rows,
    "tail_histogram_by_dataset": hist_by_ds,
    "validation": validation,
    "round9_newdata_supplement": {k: v for k, v in supp_summary.items() if k != "rows"},
}
with open(OUT / "ablation_summary.json", "w", encoding="utf-8") as f:
    json.dump(summary, f, ensure_ascii=False, indent=2)
for fn in ["boundary_summary.csv", "errors_summary.csv"]:
    src = B / "results" / fn
    if src.exists():
        shutil.copyfile(src, OUT / fn)
if version is not None:
    shutil.copyfile(B / "results/version_reject.csv", OUT / "version_reject.csv")

# 8. Console digest.
print("oracle:", json.dumps(oracle_summary, ensure_ascii=False))
print("matrix total cases:", summary["matrix_cases_total"], "raw_total:", summary["raw_bytes_total"], "qoy_total:", summary["qoy_total"])
for c in configs:
    print(json.dumps({k: c[k] for k in ["mask", "config", "bytes_total", "saving_pct", "ratio", "wins", "losses",
                                       "regressions_vs_base", "extra_bytes_vs_base", "max_extra_vs_base_id"]}, ensure_ascii=False))
print("by_dataset:")
for r in by_ds_rows:
    if r["config"] in ["base", "tail", "tailTag", "tailTagRow", "rowOnly", "tailRow"]:
        print(json.dumps(r, ensure_ascii=False))
print("focus:")
for r in focus_rows:
    print(json.dumps(r, ensure_ascii=False))
print("validation:", json.dumps(validation, ensure_ascii=False)[:2000])
print("round9_newdata_supplement:", json.dumps({k: v for k, v in supp_summary.items() if k != "rows"}, ensure_ascii=False))
