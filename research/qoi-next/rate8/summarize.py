#!/usr/bin/env python3
"""Round-7 W8/GW8 196-stream summary, reconciliation and provenance checks.

Reads only aggregated CSV/JSON written by rate8_measure / rate8_test and the
anonymous realset result files; optionally hashes the ignored bin/ streams.
Writes summary.json, summary_groups.csv, summary_buckets.csv, summary_tables.md
and (with --streams-dir) stream_sha256.csv into --out-dir.
"""
import argparse
import csv
import hashlib
import json
import os
import statistics
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
TAG_WIDTHS = [0, 2, 3, 4, 5, 6, 7, 8]

# Expected strict-win counts copied from bin/qoi-next-research/review-rate6/REVIEW.md
# (the user estimating round): key -> (label, total, w8_win, gw8_win)
GROUPS = [
    ("auto_i420", "车载 I420", 70, 70, 70),
    ("photo_i420", "照片 I420", 16, 12, 12),
    ("photo_rgb24", "照片 RGB24", 16, 2, 16),
    ("game_i420", "游戏 I420", 16, 12, 12),
    ("game_rgb24", "游戏 RGB24", 16, 7, 11),
    ("window_i420", "窗口 I420", 16, 4, 4),
    ("window_rgb24", "窗口 RGB24", 16, 0, 6),
    ("non_nv12", "不重复计 NV12", 166, 107, 131),
    ("nv12", "NV12 复核", 30, 26, 26),
    ("all", "全部布局", 196, 133, 157),
]


def category_of(row):
    return row["bucket"].split("_")[0]


def group_pred(key):
    if key == "all":
        return lambda r: True
    if key == "nv12":
        return lambda r: r["layout"] == "nv12"
    if key == "non_nv12":
        return lambda r: r["layout"] != "nv12"
    cat, layout = key.split("_", 1)
    return lambda r: category_of(r) == cat and r["layout"] == layout


def mode_stats(rows, mode):
    """Strict comparison against the upstream reference bytes (ref column)."""
    total = len(rows)
    lt = sum(1 for r in rows if r[f"{mode}_cmp_ref"] == "<")
    eq = sum(1 for r in rows if r[f"{mode}_cmp_ref"] == "=")
    gt = sum(1 for r in rows if r[f"{mode}_cmp_ref"] == ">")
    ratios = []
    for r in rows:
        b = int(r[f"{mode}_bytes"])
        ref = int(r["ref"])
        ratios.append(b / ref)
    total_bytes = sum(int(r[f"{mode}_bytes"]) for r in rows)
    total_ref = sum(int(r["ref"]) for r in rows)
    out = {
        "total": total,
        "lt": lt,
        "eq": eq,
        "gt": gt,
        "bytes": total_bytes,
        "ref": total_ref,
        "total_ratio": total_bytes / total_ref if total_ref else None,
        "saving_bytes": total_ref - total_bytes,
        "saving_pct": 100.0 * (total_ref - total_bytes) / total_ref if total_ref else None,
        "median_ratio": statistics.median(ratios) if ratios else None,
        "min_ratio": min(ratios) if ratios else None,
        "max_ratio": max(ratios) if ratios else None,
    }
    if rows:
        mn = min(rows, key=lambda r: int(r[f"{mode}_bytes"]) / int(r["ref"]))
        mx = max(rows, key=lambda r: int(r[f"{mode}_bytes"]) / int(r["ref"]))
        out["min_ratio_key"] = mn["item"] + "/" + mn["layout"]
        out["max_ratio_key"] = mx["item"] + "/" + mx["layout"]
    return out


def fmt_ratio(x):
    return "%.4f" % x


def fmt_pct(x):
    return "%+.2f%%" % x


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--streams", default=os.path.join(HERE, "results", "streams.csv"))
    ap.add_argument("--sizes", default=os.path.join(ROOT, "bin", "qoi-next-research", "review-rate6", "sizes.csv"))
    ap.add_argument("--all-streams", default=os.path.join(ROOT, "research", "qoi-next", "realset", "results", "all_streams.csv"))
    ap.add_argument("--screen", default=os.path.join(ROOT, "research", "qoi-next", "realset", "results", "screen.json"))
    ap.add_argument("--test-summary", default=os.path.join(HERE, "results", "test_summary.json"))
    ap.add_argument("--streams-dir", default="")
    ap.add_argument("--out-dir", default=os.path.join(HERE, "results"))
    args = ap.parse_args()
    os.makedirs(args.out_dir, exist_ok=True)

    with open(args.streams, newline="", encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    if len(rows) != 196:
        raise SystemExit("expected 196 streams, got %d" % len(rows))

    checks = {}

    # --- measured == sizes.csv estimates ---
    with open(args.sizes, newline="", encoding="utf-8") as f:
        sizes_rows = list(csv.DictReader(f))
    sizes_by_key = {(r["item"], r["layout"]): r for r in sizes_rows}
    checks["sizes_rows"] = len(sizes_rows)
    eq_w8 = sum(1 for r in rows if int(r["w8_bytes"]) == int(r["est_w8"]))
    eq_gw8 = sum(1 for r in rows if int(r["gw8_bytes"]) == int(r["est_gw8"]))
    checks["w8_measured_equals_estimate"] = eq_w8
    checks["gw8_measured_equals_estimate"] = eq_gw8
    checks["w8_measured_equals_sizes_W8"] = sum(
        1 for r in rows if int(r["w8_bytes"]) == int(sizes_by_key[(r["item"], r["layout"])]["W8"]))
    checks["gw8_measured_equals_sizes_GW8"] = sum(
        1 for r in rows if int(r["gw8_bytes"]) == int(sizes_by_key[(r["item"], r["layout"])]["GW8"]))
    checks["est_columns_match_sizes_csv"] = sum(
        1 for r in rows
        if int(r["est_w8"]) == int(sizes_by_key[(r["item"], r["layout"])]["W8"])
        and int(r["est_gw8"]) == int(sizes_by_key[(r["item"], r["layout"])]["GW8"]))

    # --- lossless roundtrip and bit accounting ---
    checks["w8_roundtrip_exact"] = sum(1 for r in rows if r["w8_roundtrip"] == "exact")
    checks["gw8_roundtrip_exact"] = sum(1 for r in rows if r["gw8_roundtrip"] == "exact")
    checks["w8_stats_match"] = sum(1 for r in rows if r["w8_stats_match"] == "1")
    checks["gw8_stats_match"] = sum(1 for r in rows if r["gw8_stats_match"] == "1")

    bit_fail = 0
    for r in rows:
        for mode in ("w8", "gw8"):
            calc = sum(int(r["%s_w%d" % (mode, w)]) * (3 + 8 * w) for w in TAG_WIDTHS)
            calc += 8 * int(r["%s_raw_tail" % mode])
            bits = int(r["%s_payload_bits" % mode])
            pbytes = (bits + 7) // 8
            nblocks = sum(int(r["%s_w%d" % (mode, w)]) for w in TAG_WIDTHS)
            if calc != bits:
                bit_fail += 1
            if nblocks != int(r["%s_blocks" % mode]):
                bit_fail += 1
            if int(r["%s_payload_bytes" % mode]) != pbytes:
                bit_fail += 1
            if int(r["%s_bytes" % mode]) != 32 + pbytes:
                bit_fail += 1
            if int(r["%s_pad_bits" % mode]) != pbytes * 8 - bits:
                bit_fail += 1
    checks["bit_accounting_streams_checked"] = 392
    checks["bit_accounting_failures"] = bit_fail

    # --- ref provenance: screen.json exact stream_bytes + alt_bpp rounding ---
    with open(args.all_streams, newline="", encoding="utf-8") as f:
        all_rows = {(r["item"], r["layout"]): r for r in csv.DictReader(f)}
    alt_ok = 0
    alt_bad = []
    for r in rows:
        a = all_rows[(r["item"], r["layout"])]
        ref = int(r["ref"])
        pixels = int(r["pixels"])
        if abs(ref * 8.0 / pixels - float(a["alt_bpp"])) <= 0.00000051:
            alt_ok += 1
        else:
            alt_bad.append(r["item"] + "/" + r["layout"])
    checks["ref_alt_bpp_within_tolerance"] = alt_ok
    checks["ref_alt_bpp_bad"] = alt_bad
    checks["ref_alt_codec_matches_layout"] = sum(
        1 for r in rows
        if (r["alt_codec"] == ("qoi" if r["layout"] == "rgb24" else "qoy")))
    checks["sizes_base_equals_all_streams_bytes_2_4_5"] = sum(
        1 for r in rows
        if int(sizes_by_key[(r["item"], r["layout"])]["base"]) == int(all_rows[(r["item"], r["layout"])]["bytes_2_4_5"]))
    screen_exact = None
    if os.path.exists(args.screen):
        with open(args.screen, encoding="utf-8") as f:
            screen = json.load(f)
        ref_map = {}
        for sr in screen.get("rows", []):
            if sr.get("op") in ("qoy-enc", "qoi-enc"):
                ref_map[(sr["item"], sr["layout"])] = int(sr["stream_bytes"])
        screen_exact = sum(1 for r in rows if ref_map.get((r["item"], r["layout"])) == int(r["ref"]))
        checks["ref_screen_json_exact"] = screen_exact
        checks["ref_screen_json_entries"] = len(ref_map)

    # --- groups / buckets / layouts ---
    groups = []
    confirmed_all = True
    for key, label, exp_total, exp_w8, exp_gw8 in GROUPS:
        sub = [r for r in rows if group_pred(key)(r)]
        w8s = mode_stats(sub, "w8")
        gws = mode_stats(sub, "gw8")
        ok = (len(sub) == exp_total and w8s["lt"] == exp_w8 and gws["lt"] == exp_gw8)
        confirmed_all = confirmed_all and ok
        groups.append({
            "key": key, "label": label, "total": len(sub),
            "expected": {"total": exp_total, "w8_lt": exp_w8, "gw8_lt": exp_gw8},
            "confirmed": ok,
            "w8": w8s, "gw8": gws,
        })
    checks["review_table_confirmed_all_groups"] = confirmed_all

    buckets = []
    bucket_keys = sorted(set((r["bucket"], r["layout"]) for r in rows))
    for bucket, layout in bucket_keys:
        sub = [r for r in rows if r["bucket"] == bucket and r["layout"] == layout]
        buckets.append({"bucket": bucket, "layout": layout, "total": len(sub),
                        "w8": mode_stats(sub, "w8"), "gw8": mode_stats(sub, "gw8")})

    layouts = []
    for layout in ("i420", "nv12", "rgb24"):
        sub = [r for r in rows if r["layout"] == layout]
        layouts.append({"layout": layout, "total": len(sub),
                        "w8": mode_stats(sub, "w8"), "gw8": mode_stats(sub, "gw8")})

    # --- tag histograms / padding ---
    tags = {}
    padding = {}
    for mode in ("w8", "gw8"):
        tagcount = {str(w): sum(int(r["%s_w%d" % (mode, w)]) for r in rows) for w in TAG_WIDTHS}
        blocks = sum(tagcount.values())
        tails = sum(int(r["%s_raw_tail" % mode]) for r in rows)
        payload_bytes = sum(int(r["%s_payload_bytes" % mode]) for r in rows)
        tags[mode] = {
            "tag_counts_by_width": tagcount,
            "blocks": blocks,
            "raw_tail_samples": tails,
            "payload_bits": sum(int(r["%s_payload_bits" % mode]) for r in rows),
            "payload_bytes": payload_bytes,
            "tag_share_of_blocks": {k: v / blocks if blocks else 0.0 for k, v in tagcount.items()},
        }
        pad_hist = {str(i): 0 for i in range(8)}
        for r in rows:
            pad_hist[str(int(r["%s_pad_bits" % mode]))] += 1
        padding[mode] = pad_hist

    # --- optional stream hashing ---
    streams_hash = None
    if args.streams_dir:
        hash_rows = []
        missing = []
        size_bad = []
        for r in rows:
            base = r["item"][5:] if r["item"].startswith("auto_") else r["item"]
            for mode in ("w8", "gw8"):
                fn = "%s_%s.%s.qn8" % (base, r["layout"], mode)
                p = os.path.join(args.streams_dir, fn)
                if not os.path.exists(p):
                    missing.append(fn)
                    continue
                h = hashlib.sha256()
                with open(p, "rb") as f:
                    while True:
                        b = f.read(1 << 20)
                        if not b:
                            break
                        h.update(b)
                sz = os.path.getsize(p)
                if sz != int(r["%s_bytes" % mode]):
                    size_bad.append(fn)
                hash_rows.append({"item": r["item"], "bucket": r["bucket"], "layout": r["layout"],
                                  "mode": mode, "file": fn, "bytes": sz, "sha256": h.hexdigest()})
        with open(os.path.join(args.out_dir, "stream_sha256.csv"), "w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=["item", "bucket", "layout", "mode", "file", "bytes", "sha256"])
            w.writeheader()
            w.writerows(hash_rows)
        streams_hash = {"files": len(hash_rows), "missing": missing, "size_mismatch": size_bad}
        checks["stream_files_hashed"] = len(hash_rows)
        checks["stream_files_missing"] = len(missing)
        checks["stream_files_size_mismatch"] = len(size_bad)
        # YUV GW8 must be byte-identical to W8 (transform only applies to RGB24)
        yuv = [r for r in rows if r["layout"] != "rgb24"]
        checks["yuv_gw8_equals_w8"] = sum(1 for r in yuv if int(r["gw8_bytes"]) == int(r["w8_bytes"]))
        checks["yuv_streams"] = len(yuv)
        by_file = {h["file"]: h for h in hash_rows}
        same_hash = 0
        for r in yuv:
            base = r["item"][5:] if r["item"].startswith("auto_") else r["item"]
            a = by_file.get("%s_%s.w8.qn8" % (base, r["layout"]))
            b = by_file.get("%s_%s.gw8.qn8" % (base, r["layout"]))
            if a and b and a["sha256"] == b["sha256"]:
                same_hash += 1
        checks["yuv_gw8_w8_same_sha256"] = same_hash

    tests = None
    if os.path.exists(args.test_summary):
        with open(args.test_summary, encoding="utf-8") as f:
            t = json.load(f)
        tests = {"total": t.get("total"), "pass": t.get("pass"), "fail": t.get("fail"),
                 "checks": [c["name"] + ("" if c["ok"] else " FAIL") for c in t.get("checks", [])]}

    summary = {
        "schema": "qoi-next-rate8-summary-v1",
        "generated_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "streams_csv": os.path.relpath(args.streams, ROOT),
        "counts": checks,
        "bytes": {
            "ref_total": sum(int(r["ref"]) for r in rows),
            "w8_total": sum(int(r["w8_bytes"]) for r in rows),
            "gw8_total": sum(int(r["gw8_bytes"]) for r in rows),
            "w8_est_total": sum(int(r["est_w8"]) for r in rows),
            "gw8_est_total": sum(int(r["est_gw8"]) for r in rows),
        },
        "overall": {"w8": mode_stats(rows, "w8"), "gw8": mode_stats(rows, "gw8")},
        "groups": groups,
        "buckets": buckets,
        "layouts": layouts,
        "tags": tags,
        "padding_hist": padding,
        "stream_hashes": streams_hash,
        "tests": tests,
    }
    summary["bytes"]["w8_saving_bytes"] = summary["bytes"]["ref_total"] - summary["bytes"]["w8_total"]
    summary["bytes"]["gw8_saving_bytes"] = summary["bytes"]["ref_total"] - summary["bytes"]["gw8_total"]
    summary["bytes"]["w8_total_ratio"] = summary["bytes"]["w8_total"] / summary["bytes"]["ref_total"]
    summary["bytes"]["gw8_total_ratio"] = summary["bytes"]["gw8_total"] / summary["bytes"]["ref_total"]
    summary["bytes"]["w8_saving_pct"] = 100.0 * summary["bytes"]["w8_saving_bytes"] / summary["bytes"]["ref_total"]
    summary["bytes"]["gw8_saving_pct"] = 100.0 * summary["bytes"]["gw8_saving_bytes"] / summary["bytes"]["ref_total"]

    with open(os.path.join(args.out_dir, "summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, indent=2, ensure_ascii=False)
        f.write("\n")

    # groups csv
    with open(os.path.join(args.out_dir, "summary_groups.csv"), "w", newline="", encoding="utf-8") as f:
        cols = ["group", "label", "total", "expected_total", "confirmed"]
        for m in ("w8", "gw8"):
            cols += [m + "_lt", m + "_eq", m + "_gt", m + "_bytes", m + "_ref", m + "_total_ratio",
                     m + "_median", m + "_min", m + "_max", m + "_exp_lt"]
        w = csv.writer(f)
        w.writerow(cols)
        for g in groups:
            row = [g["key"], g["label"], g["total"], g["expected"]["total"], int(g["confirmed"])]
            for m in ("w8", "gw8"):
                s = g[m]
                row += [s["lt"], s["eq"], s["gt"], s["bytes"], s["ref"], "%.6f" % s["total_ratio"],
                        "%.6f" % s["median_ratio"], "%.6f" % s["min_ratio"], "%.6f" % s["max_ratio"],
                        g["expected"][m + "_lt"]]
            w.writerow(row)

    # buckets csv
    with open(os.path.join(args.out_dir, "summary_buckets.csv"), "w", newline="", encoding="utf-8") as f:
        cols = ["bucket", "layout", "total"]
        for m in ("w8", "gw8"):
            cols += [m + "_lt", m + "_eq", m + "_gt", m + "_bytes", m + "_ref", m + "_total_ratio",
                     m + "_median", m + "_min", m + "_max"]
        w = csv.writer(f)
        w.writerow(cols)
        for b in buckets:
            row = [b["bucket"], b["layout"], b["total"]]
            for m in ("w8", "gw8"):
                s = b[m]
                row += [s["lt"], s["eq"], s["gt"], s["bytes"], s["ref"], "%.6f" % s["total_ratio"],
                        "%.6f" % s["median_ratio"], "%.6f" % s["min_ratio"], "%.6f" % s["max_ratio"]]
            w.writerow(row)

    # markdown tables
    md = []
    md.append("## W8/GW8 实测逐类结果（尺寸硬约束口径：完整字节 vs 上游）\n")
    md.append("| 分组 | 总数 | W8 < / = / > | W8 总字节比 | W8 中位 | W8 最小–最大 | GW8 < / = / > | GW8 总字节比 | GW8 中位 | GW8 最小–最大 | 估算确认 |")
    md.append("|---|---:|---|---:|---:|---|---:|---:|---:|---|---|")
    for g in groups:
        a, b = g["w8"], g["gw8"]
        md.append("| %s | %d | %d / %d / %d | %.4f | %.4f | %.4f–%.4f | %d / %d / %d | %.4f | %.4f | %.4f–%.4f | %s |" % (
            g["label"], g["total"], a["lt"], a["eq"], a["gt"], a["total_ratio"], a["median_ratio"],
            a["min_ratio"], a["max_ratio"], b["lt"], b["eq"], b["gt"], b["total_ratio"], b["median_ratio"],
            b["min_ratio"], b["max_ratio"], "是" if g["confirmed"] else "否"))
    md.append("")
    md.append("## 按 bucket × layout\n")
    md.append("| bucket | layout | 总数 | W8 小/等/大 | W8 总字节比 | GW8 小/等/大 | GW8 总字节比 |")
    md.append("|---|---|---:|---|---:|---|---:|")
    for b in buckets:
        md.append("| %s | %s | %d | %d / %d / %d | %.4f | %d / %d / %d | %.4f |" % (
            b["bucket"], b["layout"], b["total"], b["w8"]["lt"], b["w8"]["eq"], b["w8"]["gt"], b["w8"]["total_ratio"],
            b["gw8"]["lt"], b["gw8"]["eq"], b["gw8"]["gt"], b["gw8"]["total_ratio"]))
    md.append("")
    md.append("## 标签/尾部统计（全部 196 流合计）\n")
    md.append("| profile | blocks | raw tail samples | w0 | w2 | w3 | w4 | w5 | w6 | w7 | w8 | payload bits | payload bytes |")
    md.append("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for m, name in (("w8", "W8"), ("gw8", "GW8")):
        t = tags[m]
        tc = t["tag_counts_by_width"]
        md.append("| %s | %d | %d | %s | %d | %d |" % (
            name, t["blocks"], t["raw_tail_samples"], " | ".join(str(tc[str(w)]) for w in TAG_WIDTHS),
            t["payload_bits"], t["payload_bytes"]))
    md.append("")
    md.append("## 对账检查\n")
    for k in ("w8_measured_equals_estimate", "gw8_measured_equals_estimate", "w8_roundtrip_exact",
              "gw8_roundtrip_exact", "w8_stats_match", "gw8_stats_match", "bit_accounting_failures",
              "ref_alt_bpp_within_tolerance", "ref_screen_json_exact", "review_table_confirmed_all_groups"):
        if k in checks:
            md.append("- %s = %s" % (k, checks[k]))
    with open(os.path.join(args.out_dir, "summary_tables.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(md) + "\n")
    print("\n".join(md))
    print("\nSUMMARY written to", os.path.join(args.out_dir, "summary.json"))


if __name__ == "__main__":
    main()

