#!/usr/bin/env python3
"""Round-7 holdout (task-36) W8/GW8 actual-vs-estimate reconciliation.

Reads the actual measurement CSV (holdout_actual.csv), the ignored holdout
index streams.tsv, holdout est_summary.json / upstream_baseline.csv, and
optionally hashes raw + encoded streams. Writes holdout_summary.json,
holdout_summary_groups.csv, holdout_tables.md and holdout_stream_sha256.csv.
"""
import argparse
import csv
import hashlib
import json
import os
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
MODES = ("W8", "GW8")


def block(rows):
    out = {
        "streams": len(rows),
        "pixels": sum(int(r["pixels"]) for r in rows),
        "upstream_bytes": sum(int(r["upstream_bytes"]) for r in rows),
    }
    for mode, tag in (("W8", "w8"), ("GW8", "gw8")):
        b = sum(int(r[tag + "_bytes"]) for r in rows)
        up = out["upstream_bytes"]
        out[mode] = {
            "streams": len(rows),
            "pixels": out["pixels"],
            "upstream_bytes": up,
            "candidate_bytes": b,
            "upstream_bpp": (8.0 * up / out["pixels"]) if out["pixels"] else None,
            "candidate_bpp": (8.0 * b / out["pixels"]) if out["pixels"] else None,
            "delta_bytes": b - up,
            "delta_pct": (100.0 * (b - up) / up) if up else None,
            "strict_smaller": sum(1 for r in rows if r[tag + "_cmp_ref"] == "<"),
            "equal": sum(1 for r in rows if r[tag + "_cmp_ref"] == "="),
            "strict_larger": sum(1 for r in rows if r[tag + "_cmp_ref"] == ">"),
        }
    return out


def compare_block(got, exp, label, diffs):
    for f in ("streams", "pixels", "upstream_bytes"):
        if f in exp:
            expv = exp[f]
        elif "W8" in exp and f in exp["W8"]:
            expv = exp["W8"][f]  # all()/dedup entries carry pixels/bytes only inside W8/GW8
        else:
            continue
        if got.get(f) != expv:
            diffs.append("%s.%s got=%r exp=%r" % (label, f, got.get(f), expv))
    for m in MODES:
        for f in ("streams", "pixels", "upstream_bytes", "candidate_bytes",
                  "strict_smaller", "equal", "strict_larger"):
            if got[m].get(f) != exp[m].get(f):
                diffs.append("%s.%s.%s got=%r exp=%r" % (label, m, f, got[m].get(f), exp[m].get(f)))
        for f in ("delta_pct", "candidate_bpp", "upstream_bpp"):
            if abs((got[m].get(f) or 0.0) - (exp[m].get(f) or 0.0)) > 1e-4:
                diffs.append("%s.%s.%s got=%r exp=%r" % (label, m, f, got[m].get(f), exp[m].get(f)))


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            b = f.read(1 << 20)
            if not b:
                break
            h.update(b)
    return h.hexdigest()


def pct(x):
    return "%+.2f%%" % x


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--actual", default=os.path.join(HERE, "results", "holdout_actual.csv"))
    ap.add_argument("--index", default=os.path.join(ROOT, "bin", "qoi-next-research", "data", "round7", "streams.tsv"))
    ap.add_argument("--est-summary", default=os.path.join(ROOT, "research", "qoi-next", "rate8-holdout", "results", "est_summary.json"))
    ap.add_argument("--est-csv", default=os.path.join(ROOT, "research", "qoi-next", "rate8-holdout", "results", "est_w8_gw8.csv"))
    ap.add_argument("--upstream", default=os.path.join(ROOT, "research", "qoi-next", "rate8-holdout", "results", "upstream_baseline.csv"))
    ap.add_argument("--streams-dir", default=os.path.join(ROOT, "bin", "qoi-next-research", "build-rate8", "holdout_streams"))
    ap.add_argument("--out-dir", default=os.path.join(HERE, "results"))
    args = ap.parse_args()
    os.makedirs(args.out_dir, exist_ok=True)

    with open(args.actual, newline="", encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    if len(rows) != 130:
        raise SystemExit("expected 130 holdout streams, got %d" % len(rows))
    with open(args.index, newline="", encoding="utf-8") as f:
        idx_rows = list(csv.DictReader(f, delimiter="\t"))
    with open(args.est_csv, newline="", encoding="utf-8") as f:
        est_rows = list(csv.DictReader(f))
    with open(args.est_summary, encoding="utf-8") as f:
        est_summary = json.load(f)
    with open(args.upstream, newline="", encoding="utf-8") as f:
        up_rows = list(csv.DictReader(f))

    checks = {}
    # --- per-stream reconciliation ---
    checks["actual_rows"] = len(rows)
    checks["index_rows"] = len(idx_rows)
    checks["est_rows"] = len(est_rows)
    checks["w8_actual_equals_est"] = sum(1 for r in rows if int(r["w8_bytes"]) == int(r["est_w8_bytes"]))
    checks["gw8_actual_equals_est"] = sum(1 for r in rows if int(r["gw8_bytes"]) == int(r["est_gw8_bytes"]))
    checks["w8_cmp_equals_est"] = sum(1 for r in rows if r["w8_cmp_ref"] == r["w8_est_cmp_ref"])
    checks["gw8_cmp_equals_est"] = sum(1 for r in rows if r["gw8_cmp_ref"] == r["gw8_est_cmp_ref"])
    checks["w8_roundtrip_exact"] = sum(1 for r in rows if r["w8_roundtrip"] == "exact")
    checks["gw8_roundtrip_exact"] = sum(1 for r in rows if r["gw8_roundtrip"] == "exact")
    checks["w8_stats_match"] = sum(1 for r in rows if r["w8_stats_match"] == "1")
    checks["gw8_stats_match"] = sum(1 for r in rows if r["gw8_stats_match"] == "1")
    checks["distinct_items"] = len(set(r["id"] for r in rows))
    checks["category_streams"] = {c: sum(1 for r in rows if r["category"] == c) for c in ("photo", "game", "window", "screen")}

    # bit accounting / size formula
    bits_fail = 0
    for r in rows:
        for tag in ("w8", "gw8"):
            calc = sum(int(r["%s_w%d" % (tag, w)]) * (3 + 8 * w) for w in (0, 2, 3, 4, 5, 6, 7, 8))
            calc += 8 * int(r[tag + "_raw_tail"])
            bits = int(r[tag + "_payload_bits"])
            pb = (bits + 7) // 8
            if calc != bits or int(r[tag + "_payload_bytes"]) != pb or int(r[tag + "_bytes"]) != 32 + pb:
                bits_fail += 1
            if int(r[tag + "_blocks"]) != sum(int(r["%s_w%d" % (tag, w)]) for w in (0, 2, 3, 4, 5, 6, 7, 8)):
                bits_fail += 1
            if int(r[tag + "_pad_bits"]) != pb * 8 - bits:
                bits_fail += 1
    checks["bit_accounting_failures"] = bits_fail
    checks["bit_accounting_streams_checked"] = 260

    # est CSV consistency: upstream bytes / est values vs est_summary per-row / upstream csv
    est_map = {(r["id"], r["layout"]): r for r in est_rows}
    up_map = {(r["id"], r["layout"]): r for r in up_rows}
    idx_map = {(r["id"], r["layout"]): r for r in idx_rows}
    checks["est_csv_matches_actual_est_columns"] = sum(
        1 for r in rows
        if int(r["est_w8_bytes"]) == int(est_map[(r["id"], r["layout"])]["W8_bytes"])
        and int(r["est_gw8_bytes"]) == int(est_map[(r["id"], r["layout"])]["GW8_bytes"]))
    checks["upstream_csv_matches_actual_upstream"] = sum(
        1 for r in rows
        if int(r["upstream_bytes"]) == int(up_map[(r["id"], r["layout"])]["bytes"]))
    checks["upstream_codec_matches_layout"] = sum(
        1 for r in rows
        if r["upstream"] == ("qoi" if r["layout"] == "rgb24" else "qoy")
        and up_map[(r["id"], r["layout"])]["upstream"] == r["upstream"])
    checks["index_geometry_matches"] = sum(
        1 for r in rows
        if int(idx_map[(r["id"], r["layout"])]["width"]) == int(r["width"])
        and int(idx_map[(r["id"], r["layout"])]["height"]) == int(r["height"])
        and int(idx_map[(r["id"], r["layout"])]["pixels"]) == int(r["pixels"]))

    # raw sha256 verification against streams.tsv
    raw_sha_ok = 0
    raw_size_ok = 0
    raw_bad = []
    for r in rows:
        irow = idx_map[(r["id"], r["layout"])]
        p = os.path.join(ROOT, irow["raw_path"])
        if not os.path.exists(p):
            raw_bad.append(irow["raw_path"] + " missing")
            continue
        if os.path.getsize(p) == int(irow["bytes"]):
            raw_size_ok += 1
        if sha256_file(p) == irow["sha256"]:
            raw_sha_ok += 1
        else:
            raw_bad.append(irow["raw_path"] + " sha mismatch")
    checks["raw_size_matches_index"] = raw_size_ok
    checks["raw_sha256_verified"] = raw_sha_ok
    checks["raw_sha256_bad"] = raw_bad

    # --- aggregates and comparisons with the holdout estimate summary ---
    all_b = block(rows)
    dedup_rows = [r for r in rows if r["layout"] != "nv12"]
    dedup_b = block(dedup_rows)
    cat_layout_keys = sorted(set((r["category"], r["layout"]) for r in rows))
    group_keys = sorted(set((r["category"], r["group"]) for r in rows))
    group_layout_keys = sorted(set((r["category"], r["group"], r["layout"]) for r in rows))

    by_category_all = []
    for c in ("photo", "game", "window", "screen"):
        sub = [r for r in rows if r["category"] == c]
        b = block(sub)
        b["category"] = c
        by_category_all.append(b)
    by_category_layout = []
    for c, l in cat_layout_keys:
        b = block([r for r in rows if r["category"] == c and r["layout"] == l])
        b["category"] = c
        b["layout"] = l
        by_category_layout.append(b)
    by_group = []
    for c, g in group_keys:
        b = block([r for r in rows if r["category"] == c and r["group"] == g])
        b["category"] = c
        b["group"] = g
        by_group.append(b)
    by_group_layout = []
    for c, g, l in group_layout_keys:
        b = block([r for r in rows if r["category"] == c and r["group"] == g and r["layout"] == l])
        b["category"] = c
        b["group"] = g
        b["layout"] = l
        by_group_layout.append(b)

    diffs = []
    compare_block(all_b, est_summary["all"], "all", diffs)
    compare_block(dedup_b, est_summary["dedup_no_duplicate_nv12"], "dedup", diffs)
    exp_cl = {(e["category"], e["layout"]): e for e in est_summary["by_category_layout"]}
    for e in by_category_layout:
        compare_block(e, exp_cl[(e["category"], e["layout"])], "cat_layout:%s/%s" % (e["category"], e["layout"]), diffs)
    exp_ca = {e["category"]: e for e in est_summary["by_category_all"]}
    for e in by_category_all:
        compare_block(e, exp_ca[e["category"]], "cat:%s" % e["category"], diffs)
    exp_g = {(e["category"], e["group"]): e for e in est_summary["by_group"]}
    for e in by_group:
        compare_block(e, exp_g[(e["category"], e["group"])], "group:%s/%s" % (e["category"], e["group"]), diffs)
    exp_gl = {(e["category"], e["group"], e["layout"]): e for e in est_summary["by_group_layout"]}
    for e in by_group_layout:
        compare_block(e, exp_gl[(e["category"], e["group"], e["layout"])], "group_layout:%s/%s/%s" % (e["category"], e["group"], e["layout"]), diffs)
    checks["est_summary_blocks_compared"] = 4 + len(by_category_layout) + len(by_group) + len(by_group_layout)
    checks["est_summary_diffs"] = diffs
    checks["est_summary_all_match"] = len(diffs) == 0

    # --- stream hashes (if streams dir exists) ---
    stream_checks = None
    if os.path.isdir(args.streams_dir):
        hash_rows = []
        missing = []
        size_bad = []
        for r in rows:
            for tag in ("w8", "gw8"):
                fn = "%s_%s.%s.qn8" % (r["id"], r["layout"], tag)
                p = os.path.join(args.streams_dir, fn)
                if not os.path.exists(p):
                    missing.append(fn)
                    continue
                size = os.path.getsize(p)
                if size != int(r[tag + "_bytes"]):
                    size_bad.append(fn)
                hash_rows.append({"id": r["id"], "category": r["category"], "group": r["group"],
                                  "layout": r["layout"], "mode": tag, "file": fn,
                                  "bytes": size, "sha256": sha256_file(p)})
        with open(os.path.join(args.out_dir, "holdout_stream_sha256.csv"), "w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=["id", "category", "group", "layout", "mode", "file", "bytes", "sha256"])
            w.writeheader()
            w.writerows(hash_rows)
        by_file = {h["file"]: h for h in hash_rows}
        yuv = [r for r in rows if r["layout"] != "rgb24"]
        same = 0
        for r in yuv:
            a = by_file.get("%s_%s.w8.qn8" % (r["id"], r["layout"]))
            b = by_file.get("%s_%s.gw8.qn8" % (r["id"], r["layout"]))
            if a and b and a["sha256"] == b["sha256"]:
                same += 1
        stream_checks = {"files": len(hash_rows), "missing": missing, "size_mismatch": size_bad,
                         "yuv_streams": len(yuv), "yuv_gw8_equals_w8_same_sha256": same}
        checks["stream_files_hashed"] = len(hash_rows)
        checks["stream_files_missing"] = len(missing)
        checks["stream_files_size_mismatch"] = len(size_bad)
        checks["yuv_gw8_w8_same_sha256"] = same
        checks["yuv_streams"] = len(yuv)

    summary = {
        "schema": "qoi-next-rate8-holdout-actual-v1",
        "generated_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "actual_csv": os.path.relpath(args.actual, ROOT),
        "est_summary": os.path.relpath(args.est_summary, ROOT),
        "checks": checks,
        "all_130": all_b,
        "dedup_no_duplicate_nv12": dedup_b,
        "by_category_all": by_category_all,
        "by_category_layout": by_category_layout,
        "by_group": by_group,
        "by_group_layout": by_group_layout,
        "stream_hashes": stream_checks,
    }
    with open(os.path.join(args.out_dir, "holdout_summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, indent=2, ensure_ascii=False)
        f.write("\n")

    with open(os.path.join(args.out_dir, "holdout_summary_groups.csv"), "w", newline="", encoding="utf-8") as f:
        cols = ["category", "group", "streams", "pixels", "upstream_bytes"]
        for m in MODES:
            cols += [m + "_candidate_bytes", m + "_delta_pct", m + "_strict_smaller", m + "_equal", m + "_strict_larger"]
        w = csv.writer(f)
        w.writerow(cols)
        for g in by_group:
            row = [g["category"], g["group"], g["streams"], g["pixels"], g["upstream_bytes"]]
            for m in MODES:
                row += [g[m]["candidate_bytes"], "%.4f" % g[m]["delta_pct"], g[m]["strict_smaller"], g[m]["equal"], g[m]["strict_larger"]]
            w.writerow(row)

    md = []
    md.append("## 留出集 W8/GW8 实测（130 流，全部实际码流字节）\n")
    md.append("| 口径 | 方案 | 流数 | 上游字节 | 候选字节 | 总字节 Δ | 严格更小 | 相等 | 严格更大 |")
    md.append("|---|---|---:|---:|---:|---:|---:|---:|---:|")
    for name, b in (("全部 130 流", all_b), ("去重 114 流（排除 16 条 NV12）", dedup_b)):
        for m in MODES:
            x = b[m]
            md.append("| %s | %s | %d | %d | %d | %s | %d | %d | %d |" % (
                name, m, b["streams"], b["upstream_bytes"], x["candidate_bytes"], pct(x["delta_pct"]),
                x["strict_smaller"], x["equal"], x["strict_larger"]))
    md.append("")
    md.append("## 按类别 × 布局\n")
    md.append("| 类别 | 布局 | 流数 | 上游字节 | W8 严格胜 | W8 Δ | GW8 严格胜 | GW8 Δ |")
    md.append("|---|---|---:|---:|---:|---:|---:|---:|")
    for b in by_category_layout:
        md.append("| %s | %s | %d | %d | %d | %s | %d | %s |" % (
            b["category"], b["layout"], b["streams"], b["upstream_bytes"],
            b["W8"]["strict_smaller"], pct(b["W8"]["delta_pct"]),
            b["GW8"]["strict_smaller"], pct(b["GW8"]["delta_pct"])))
    md.append("")
    md.append("## 按类别合并（含所有布局）\n")
    md.append("| 类别 | 流数 | 上游字节 | W8 严格胜 | W8 Δ | GW8 严格胜 | GW8 Δ |")
    md.append("|---|---:|---:|---:|---:|---:|---:|")
    for b in by_category_all:
        md.append("| %s | %d | %d | %d | %s | %d | %s |" % (
            b["category"], b["streams"], b["upstream_bytes"],
            b["W8"]["strict_smaller"], pct(b["W8"]["delta_pct"]),
            b["GW8"]["strict_smaller"], pct(b["GW8"]["delta_pct"])))
    md.append("")
    md.append("## 分组明细（匿名 group）\n")
    md.append("| 类别 | 分组 | 流数 | 上游字节 | W8 严格胜 | W8 Δ | GW8 严格胜 | GW8 Δ |")
    md.append("|---|---|---:|---:|---:|---:|---:|---:|")
    for b in by_group:
        md.append("| %s | %s | %d | %d | %d | %s | %d | %s |" % (
            b["category"], b["group"], b["streams"], b["upstream_bytes"],
            b["W8"]["strict_smaller"], pct(b["W8"]["delta_pct"]),
            b["GW8"]["strict_smaller"], pct(b["GW8"]["delta_pct"])))
    md.append("")
    md.append("## 对账检查\n")
    for k, v in checks.items():
        if k not in ("two", "raw_sha256_bad"):
            md.append("- %s = %s" % (k, v))
    with open(os.path.join(args.out_dir, "holdout_tables.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(md) + "\n")
    print("\n".join(md))
    print("\nHOLDOUT SUMMARY written to", os.path.join(args.out_dir, "holdout_summary.json"))


if __name__ == "__main__":
    main()

