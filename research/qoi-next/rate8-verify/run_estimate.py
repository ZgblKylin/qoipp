#!/usr/bin/env python3
"""Independent W8/GW8 recount driver for round 7 (task-34).

Builds an explicit manifest from all_streams.csv + round6 raw files, runs the
independent C++ estimator, compares against the user sizes.csv, and writes own
per-stream and bucket CSV/JSON. Does not import or call rate8-codec/probe.ps1.
"""
import csv, json, os, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RAW = ROOT / "bin/qoi-next-research/data/round6/raw"
ALL = ROOT / "research/qoi-next/realset/results/all_streams.csv"
USER_SIZES = ROOT / "bin/qoi-next-research/review-rate6/sizes.csv"
TOOL = Path(os.environ.get("RATE8_VERIFY_TOOL", "/tmp/rate8-verify-bin/rate8_verify"))
COLS = ["base","noTags","full","W16","H16","W8","H8","GW16","GH16","GW8","GH8"]

def group_of(r):
    if r["layout"] == "nv12": return "NV12 复核"
    if r["item"].startswith("auto_"): return "车载 I420"
    if r["bucket"] == "photo": return "照片 " + r["layout"].upper()
    if r["bucket"].startswith("game"): return "游戏 " + r["layout"].upper()
    if r["bucket"].startswith("window"): return "窗口 " + r["layout"].upper()
    raise SystemExit("unmapped " + repr(r))

def main():
    rows = list(csv.DictReader(ALL.open(encoding="utf-8")))
    assert len(rows) == 196, len(rows)
    index = {p.stem: p for p in RAW.rglob("*.raw")}
    assert len(index) == 196, len(index)
    manifest_lines = []
    meta = {}
    for r in rows:
        key = "%s_%s" % (r["item"][5:] if r["item"].startswith("auto_") else r["item"], r["layout"])
        p = index[key]
        w, h = int(r["width"]), int(r["height"])
        need = w*h*3 if r["layout"] == "rgb24" else w*h + 2*((w+1)//2)*((h+1)//2)
        assert p.stat().st_size == need, (key, p.stat().st_size, need)
        assert int(r["pixels"]) == w*h
        manifest_lines.append("%s\t%s\t%d\t%d\t%s" % (r["item"], r["layout"], w, h, p))
        meta[(r["item"], r["layout"])] = r
    tmpdir = Path(tempfile.mkdtemp(prefix="rate8-verify-"))
    manifest = tmpdir / "manifest.tsv"
    manifest.write_text("\n".join(manifest_lines) + "\n", encoding="utf-8")
    est_csv = HERE / "own_estimate.csv"
    subprocess.run([str(TOOL), "estimate", str(manifest), str(est_csv)], check=True)
    padded_csv = HERE / "padded_candidate.csv"
    subprocess.run([str(TOOL), "estimate-padded", str(manifest), str(padded_csv)], check=True)
    est = {(r["item"], r["layout"]): r for r in csv.DictReader(est_csv.open(encoding="utf-8"))}
    user = {(r["item"], r["layout"]): r for r in csv.DictReader(USER_SIZES.open(encoding="utf-8"))}
    assert set(est) == set(user) == set(meta), (len(est), len(user), len(meta))

    # exact equality audit for every recomputed column of sizes.csv
    cmp_rows = []
    mismatches = {}
    for key in [ (r["item"], r["layout"]) for r in rows ]:
        u, e = user[key], est[key]
        rec = {"item": key[0], "layout": key[1]}
        ok = True
        for c in COLS:
            eq = int(u[c]) == int(e[c])
            rec[c + "_user"] = u[c]
            rec[c + "_own"] = e[c]
            rec[c + "_eq"] = int(eq)
            ok = ok and eq
            if not eq: mismatches.setdefault(c, []).append((key, u[c], e[c]))
        rec["all_equal"] = int(ok)
        cmp_rows.append(rec)
    with (HERE / "sizes_column_compare.csv").open("w", newline="", encoding="utf-8") as f:
        wtr = csv.DictWriter(f, fieldnames=list(cmp_rows[0].keys())); wtr.writeheader(); wtr.writerows(cmp_rows)

    # own per-stream recount with wins and exact bit-level padding
    rec_rows = []
    for r in rows:
        key = (r["item"], r["layout"]); e = est[key]; u = user[key]
        ref = int(u["ref"])
        out = {"item": r["item"], "bucket": r["bucket"], "group": group_of(r), "layout": r["layout"],
               "width": r["width"], "height": r["height"], "pixels": r["pixels"], "ref": ref}
        for tag, bcol, bitscol in (("W8", "W8", "bits_W8"), ("GW8", "GW8", "bits_GW8")):
            b = int(e[bcol]); bits = int(e[bitscol]); pad = (8 - bits % 8) % 8
            assert b == 32 + (bits + 7)//8
            out[tag + "_bytes"] = b
            out[tag + "_bits"] = bits
            out[tag + "_payload_bits_mod8"] = bits % 8
            out[tag + "_padding_bits"] = pad
            out[tag + "_delta_bytes"] = b - ref          # negative = smaller than upstream
            out[tag + "_ratio_to_ref"] = "%.9f" % (b / ref)
            out[tag + "_saving_pct"] = "%.6f" % (100.0 * (ref - b) / ref)
            out[tag + "_bpp"] = "%.6f" % (8.0 * b / int(r["pixels"]))
            out[tag + "_win"] = "lt" if b < ref else ("eq" if b == ref else "gt")
        rec_rows.append(out)
    with (HERE / "recount_streams.csv").open("w", newline="", encoding="utf-8") as f:
        wtr = csv.DictWriter(f, fieldnames=list(rec_rows[0].keys())); wtr.writeheader(); wtr.writerows(rec_rows)

    # bucket summary (strict smaller/equal/larger counts and total byte ratios)
    GROUP_ORDER = ["车载 I420","照片 I420","照片 RGB24","游戏 I420","游戏 RGB24","窗口 I420","窗口 RGB24","NV12 复核","非重复 166","全部布局 196"]
    def members(g):
        if g == "非重复 166": return [x for x in rec_rows if x["layout"] != "nv12"]
        if g == "全部布局 196": return rec_rows
        return [x for x in rec_rows if x["group"] == g]
    summary = []
    for g in GROUP_ORDER:
        sel = members(g)
        for tag in ("W8", "GW8"):
            sums_ref = sum(int(x["ref"]) for x in sel)
            sums_cand = sum(int(x[tag + "_bytes"]) for x in sel)
            ratios = [int(x[tag + "_bytes"]) / int(x["ref"]) for x in sel]
            worst = max(sel, key=lambda x: int(x[tag + "_bytes"]) / int(x["ref"]))
            best = min(sel, key=lambda x: int(x[tag + "_bytes"]) / int(x["ref"]))
            summary.append({"group": g, "model": tag, "n": len(sel),
                            "lt": sum(x[tag + "_win"] == "lt" for x in sel),
                            "eq": sum(x[tag + "_win"] == "eq" for x in sel),
                            "gt": sum(x[tag + "_win"] == "gt" for x in sel),
                            "sum_ref": sums_ref, "sum_candidate": sums_cand,
                            "sum_delta": sums_cand - sums_ref,
                            "sum_ratio": "%.9f" % (sums_cand / sums_ref),
                            "sum_saving_pct": "%.6f" % (100.0 * (sums_ref - sums_cand) / sums_ref),
                            "min_ratio": "%.9f" % min(ratios), "max_ratio": "%.9f" % max(ratios),
                            "best_item": best["item"] + "/" + best["layout"],
                            "worst_item": worst["item"] + "/" + worst["layout"]})
    with (HERE / "bucket_summary.csv").open("w", newline="", encoding="utf-8") as f:
        wtr = csv.DictWriter(f, fieldnames=list(summary[0].keys())); wtr.writeheader(); wtr.writerows(summary)

    checks = {
        "n_streams": len(rows), "n_items": len({r["item"] for r in rows}),
        "sizes_column_mismatch_counts": {c: len(v) for c, v in mismatches.items()},
        "all_columns_equal": sum(int(x["all_equal"]) for x in cmp_rows),
        "expected": {"auto_i420_W8_lt": 70, "auto_i420_GW8_lt": 70, "photo_rgb24_W8_lt": 2, "photo_rgb24_GW8_lt": 16,
                     "all_W8_lt": 133, "all_GW8_lt": 157, "nondup166_W8_lt": 107, "nondup166_GW8_lt": 131, "nv12_W8_lt": 26, "nv12_GW8_lt": 26},
        "observed": {}, "padding_bit_histograms": {},
    }
    for tag in ("W8", "GW8"):
        hist = {}
        for x in rec_rows:
            k = str(x[tag + "_payload_bits_mod8"]); hist[k] = hist.get(k, 0) + 1
        checks["padding_bit_histograms"][tag] = hist
    smap = {(x["group"], x["model"]): x for x in summary}
    checks["observed"] = {
        "auto_i420_W8_lt": smap[("车载 I420","W8")]["lt"], "auto_i420_GW8_lt": smap[("车载 I420","GW8")]["lt"],
        "photo_rgb24_W8_lt": smap[("照片 RGB24","W8")]["lt"], "photo_rgb24_GW8_lt": smap[("照片 RGB24","GW8")]["lt"],
        "all_W8_lt": smap[("全部布局 196","W8")]["lt"], "all_GW8_lt": smap[("全部布局 196","GW8")]["lt"],
        "nondup166_W8_lt": smap[("非重复 166","W8")]["lt"], "nondup166_GW8_lt": smap[("非重复 166","GW8")]["lt"],
        "nv12_W8_lt": smap[("NV12 复核","W8")]["lt"], "nv12_GW8_lt": smap[("NV12 复核","GW8")]["lt"],
    }
    checks["expected_matches_observed"] = all(checks["expected"][k] == v for k, v in checks["observed"].items())
    (HERE / "checks.json").write_text(json.dumps(checks, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(checks, ensure_ascii=False, indent=2))
    print("\nBucket summary:")
    for x in summary:
        print("%-12s %-4s n=%3d lt=%3d eq=%2d gt=%2d sum_ref=%10d sum_cand=%10d ratio=%.6f saving=%6.3f%% worst=%s" % (
            x["group"], x["model"], x["n"], x["lt"], x["eq"], x["gt"], x["sum_ref"], x["sum_candidate"], float(x["sum_ratio"]), float(x["sum_saving_pct"]), x["worst_item"]))
    if mismatches:
        print("\nMISMATCHES:")
        for c, v in mismatches.items(): print(c, len(v), v[:3])

if __name__ == "__main__":
    main()
