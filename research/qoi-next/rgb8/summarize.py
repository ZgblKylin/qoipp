#!/usr/bin/env python3
"""Merge round-8 RGB8 actual measurements with the independent maskUp estimator,
validate every invariant, and write final per-stream CSV + summaries.

Inputs are CSV/JSON text only; raw streams remain in ignored bin/.
"""
import argparse
import csv
import json
import os
import re
import statistics
from collections import OrderedDict


def read_csv(path):
    with open(path, "r", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def read_text(path):
    if not path or not os.path.exists(path):
        return ""
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        return f.read()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rgb-csv", required=True)
    ap.add_argument("--measure-csv", required=True)
    ap.add_argument("--ref-csv", required=True)
    ap.add_argument("--out-dir", required=True)
    ap.add_argument("--test-log", default="")
    ap.add_argument("--asan-log", default="")
    ap.add_argument("--measure-log", default="")
    ap.add_argument("--ref-log", default="")
    args = ap.parse_args()
    os.makedirs(args.out_dir, exist_ok=True)

    rgb_rows = read_csv(args.rgb_csv)
    meas_rows = read_csv(args.measure_csv)
    ref_rows = read_csv(args.ref_csv)
    assert len(rgb_rows) == 105, f"rgb.csv must have 105 rows, got {len(rgb_rows)}"
    meas = OrderedDict((r["id"], r) for r in meas_rows)
    refs = OrderedDict((r["id"], r) for r in ref_rows)
    assert len(meas) == 105 and len(refs) == 105, (len(meas), len(refs))
    ids = [r["id"] for r in rgb_rows]
    assert set(ids) == set(meas) == set(refs), "id set mismatch"

    failures = []

    def require(ok, msg):
        if not ok:
            failures.append(msg)

    final_rows = []
    for r in rgb_rows:
        id_ = r["id"]
        m = meas[id_]
        rf = refs[id_]
        px = int(r["px"])
        ref_b = int(r["ref"])
        mask_b = int(r["maskUp"])
        w = int(m["width"])
        h = int(m["height"])
        actual = int(m["actual_bytes"])
        bits = int(m["payload_bits"])
        est_bits = int(rf["maskup_bits_est"])
        checks = {
            "px": px == w * h == int(m["pixels"]),
            "raw_bytes": int(m["raw_bytes"]) == px * 3,
            "ref": ref_b == int(m["ref_bytes"]) == int(rf["ref_bytes"]),
            "maskup": mask_b == int(m["maskup_bytes"]) == int(rf["maskup_bytes"]) == actual,
            "bytes_formula": actual == 32 + (bits + 7) // 8,
            "bits_equal_est": bits == est_bits,
            "bits_sum_modes": bits == sum(int(m[k]) for k in ("gw8_bits", "run_bits", "mask_bits", "copy_up_bits", "tail_bits")),
            "win": actual < ref_b and int(m["win_vs_ref"]) == 1,
            "roundtrip": m["roundtrip"] == "exact",
            "stats_match": int(m["stats_match"]) == 1,
            "mode_bits_match": int(m["mode_bits_match"]) == 1,
            "ref_bytes_equal": int(rf["bytes_equal"]) == 1,
            "pad_bits": int(m["pad_bits"]) == (bits + 7) // 8 * 8 - bits,
            "payload_bytes": int(m["payload_bytes"]) == (bits + 7) // 8,
        }
        mode_pairs = [
            ("groups", "est_groups"), ("gw8_groups", "est_gw8_groups"),
            ("run_groups", "est_run_groups"), ("mask_groups", "est_mask_groups"),
            ("copy_up_groups", "est_copy_up_groups"), ("flat_groups", "est_flat_groups"),
            ("run_codes", "est_run_codes"), ("changed_pixels", "est_changed_pixels"),
            ("raw_tail_pixels", "est_raw_tail_pixels"), ("qoi_index", "est_qoi_index"),
            ("qoi_diff", "est_qoi_diff"), ("qoi_luma", "est_qoi_luma"), ("qoi_rgb", "est_qoi_rgb"),
            ("gw8_bits", "est_gw8_bits"), ("run_bits", "est_run_bits"),
            ("mask_bits", "est_mask_bits"), ("copy_up_bits", "est_copy_up_bits"),
            ("tail_bits", "est_tail_bits"),
        ]
        for a, b in mode_pairs:
            checks["mode_" + a] = int(m[a]) == int(rf[b])
        bad = [k for k, v in checks.items() if not v]
        if bad:
            require(False, f"{id_}: failed {bad}")
        delta_ref = actual - ref_b
        save = ref_b - actual
        margin_pct = save / ref_b * 100.0
        final_rows.append({
            "id": id_,
            "split": m["split"],
            "family": m["family"],
            "category": m["category"] or m["family"],
            "group": m["group"],
            "width": w,
            "height": h,
            "pixels": px,
            "raw_bytes": px * 3,
            "ref_bytes": ref_b,
            "maskup_bytes": mask_b,
            "actual_bytes": actual,
            "payload_bits": bits,
            "payload_bytes": int(m["payload_bytes"]),
            "pad_bits": int(m["pad_bits"]),
            "delta_vs_ref": delta_ref,
            "save_vs_ref": save,
            "ratio_vs_ref": f"{actual / ref_b:.6f}",
            "save_pct_vs_ref": f"{margin_pct:.6f}",
            "margin_vs_ref_pct": f"{margin_pct:.6f}",
            "win_vs_ref": 1 if actual < ref_b else 0,
            "delta_vs_maskup": actual - mask_b,
            "maskup_equal": 1 if actual == mask_b else 0,
            "est_maskup_bits": est_bits,
            "est_delta_bits": bits - est_bits,
            "est_bytes": int(rf["bytes_est"]),
            "roundtrip": m["roundtrip"],
            "stats_match": int(m["stats_match"]),
            "mode_bits_match": int(m["mode_bits_match"]),
            "payload_crc32": m["payload_crc32"],
            "header_crc32": m["header_crc32"],
            "groups": int(m["groups"]),
            "gw8_groups": int(m["gw8_groups"]),
            "run_groups": int(m["run_groups"]),
            "mask_groups": int(m["mask_groups"]),
            "copy_up_groups": int(m["copy_up_groups"]),
            "flat_groups": int(m["flat_groups"]),
            "run_codes": int(m["run_codes"]),
            "changed_pixels": int(m["changed_pixels"]),
            "raw_tail_pixels": int(m["raw_tail_pixels"]),
            "qoi_index": int(m["qoi_index"]),
            "qoi_diff": int(m["qoi_diff"]),
            "qoi_luma": int(m["qoi_luma"]),
            "qoi_rgb": int(m["qoi_rgb"]),
            "gw8_bits": int(m["gw8_bits"]),
            "run_bits": int(m["run_bits"]),
            "mask_bits": int(m["mask_bits"]),
            "copy_up_bits": int(m["copy_up_bits"]),
            "tail_bits": int(m["tail_bits"]),
            "encode_us": int(m["encode_us"]),
            "decode_us": int(m["decode_us"]),
            "est_ties_gw8_mask": int(rf["est_ties_gw8_mask"]),
        })

    cols = list(final_rows[0].keys())
    with open(os.path.join(args.out_dir, "rgb8_streams.csv"), "w", encoding="utf-8", newline="") as f:
        wtr = csv.DictWriter(f, fieldnames=cols)
        wtr.writeheader()
        wtr.writerows(final_rows)

    n = len(final_rows)
    wins = sum(1 for r in final_rows if r["actual_bytes"] < r["ref_bytes"])
    ties = sum(1 for r in final_rows if r["actual_bytes"] == r["ref_bytes"])
    losses = n - wins - ties
    actual_total = sum(r["actual_bytes"] for r in final_rows)
    ref_total = sum(r["ref_bytes"] for r in final_rows)
    maskup_total = sum(r["maskup_bytes"] for r in final_rows)
    save_total = ref_total - actual_total
    save_pct = save_total / ref_total * 100.0
    total_bits = sum(r["payload_bits"] for r in final_rows)
    total_pixels = sum(r["pixels"] for r in final_rows)
    total_raw = sum(r["raw_bytes"] for r in final_rows)
    mask_equal = sum(1 for r in final_rows if r["maskup_equal"] == 1)
    bits_equal = sum(1 for r in final_rows if r["est_delta_bits"] == 0)
    exact = sum(1 for r in final_rows if r["roundtrip"] == "exact")
    stats_ok = sum(r["stats_match"] for r in final_rows)
    mode_ok = sum(r["mode_bits_match"] for r in final_rows)
    mode_fields = [
        ("groups", "est_groups"), ("gw8_groups", "est_gw8_groups"), ("run_groups", "est_run_groups"),
        ("mask_groups", "est_mask_groups"), ("copy_up_groups", "est_copy_up_groups"),
        ("flat_groups", "est_flat_groups"), ("run_codes", "est_run_codes"),
        ("changed_pixels", "est_changed_pixels"), ("raw_tail_pixels", "est_raw_tail_pixels"),
        ("qoi_index", "est_qoi_index"), ("qoi_diff", "est_qoi_diff"),
        ("qoi_luma", "est_qoi_luma"), ("qoi_rgb", "est_qoi_rgb"),
        ("gw8_bits", "est_gw8_bits"), ("run_bits", "est_run_bits"),
        ("mask_bits", "est_mask_bits"), ("copy_up_bits", "est_copy_up_bits"), ("tail_bits", "est_tail_bits"),
    ]
    mode_counts_equal = sum(
        1 for r in final_rows
        if all(int(meas[r["id"]][a]) == int(refs[r["id"]][b]) for a, b in mode_fields)
    )
    worst = min(final_rows, key=lambda r: float(r["margin_vs_ref_pct"]))
    best = max(final_rows, key=lambda r: float(r["margin_vs_ref_pct"]))
    min_abs = min(final_rows, key=lambda r: r["save_vs_ref"])
    max_abs = max(final_rows, key=lambda r: r["save_vs_ref"])

    families = OrderedDict()
    for r in final_rows:
        families.setdefault(r["family"], []).append(r)
    fam_order = ["win", "game", "photo", "hwin", "hscreen", "hgame", "hphoto"]
    fam_keys = [k for k in fam_order if k in families] + [k for k in families if k not in fam_order]
    by_family = []
    for k in fam_keys:
        rs = families[k]
        ref_s = sum(x["ref_bytes"] for x in rs)
        act_s = sum(x["actual_bytes"] for x in rs)
        by_family.append({
            "family": k, "streams": len(rs), "wins": sum(1 for x in rs if x["win_vs_ref"]),
            "maskup_equal": sum(x["maskup_equal"] for x in rs),
            "ref_bytes": ref_s, "actual_bytes": act_s, "save_bytes": ref_s - act_s,
            "save_pct": round((ref_s - act_s) / ref_s * 100.0, 6),
            "worst_margin_pct": min(float(x["margin_vs_ref_pct"]) for x in rs),
            "worst_id": min(rs, key=lambda x: float(x["margin_vs_ref_pct"]))["id"],
        })
    by_split = []
    for sp in ["main", "holdout"]:
        rs = [x for x in final_rows if x["split"] == sp]
        ref_s = sum(x["ref_bytes"] for x in rs)
        act_s = sum(x["actual_bytes"] for x in rs)
        by_split.append({
            "split": sp, "streams": len(rs), "wins": sum(1 for x in rs if x["win_vs_ref"]),
            "ref_bytes": ref_s, "actual_bytes": act_s, "save_bytes": ref_s - act_s,
            "save_pct": round((ref_s - act_s) / ref_s * 100.0, 6),
            "worst_margin_pct": min(float(x["margin_vs_ref_pct"]) for x in rs),
            "worst_id": min(rs, key=lambda x: float(x["margin_vs_ref_pct"]))["id"],
        })

    closest = sorted(final_rows, key=lambda x: float(x["margin_vs_ref_pct"]))[:10]
    closest_out = [{
        "id": x["id"], "family": x["family"], "split": x["split"], "ref_bytes": x["ref_bytes"],
        "actual_bytes": x["actual_bytes"], "save_bytes": x["save_vs_ref"],
        "margin_pct": float(x["margin_vs_ref_pct"]),
    } for x in closest]

    mode_keys = ["groups", "gw8_groups", "run_groups", "mask_groups", "copy_up_groups",
                 "flat_groups", "run_codes", "changed_pixels", "raw_tail_pixels",
                 "qoi_index", "qoi_diff", "qoi_luma", "qoi_rgb",
                 "gw8_bits", "run_bits", "mask_bits", "copy_up_bits", "tail_bits"]
    mode_totals = {k: sum(r[k] for r in final_rows) for k in mode_keys}
    mode_totals["copyup_row_budget_bytes"] = 49152
    mode_totals["est_ties_gw8_mask"] = sum(r["est_ties_gw8_mask"] for r in final_rows)

    ref_csv_ref = sum(int(r["ref"]) for r in rgb_rows)
    ref_csv_mask = sum(int(r["maskUp"]) for r in rgb_rows)
    require(ref_csv_ref == ref_total and ref_csv_mask == maskup_total, "rgb.csv totals mismatch")
    require(wins == n and ties == 0 and losses == 0, f"wins/ties/losses {wins}/{ties}/{losses}")
    require(mask_equal == n and bits_equal == n, "maskUp equality not 105")
    require(exact == n and stats_ok == n and mode_ok == n and mode_counts_equal == n,
            "roundtrip/stats/mode equality not 105")

    test_txt = read_text(args.test_log)
    asan_txt = read_text(args.asan_log)
    meas_txt = read_text(args.measure_log)
    ref_txt = read_text(args.ref_log)
    test_checks = test_failures = None
    mm = re.search(r"checks=(\d+) failures=(\d+)", test_txt)
    if mm:
        test_checks, test_failures = int(mm.group(1)), int(mm.group(2))
    asan_checks = asan_failures = None
    ma = re.search(r"checks=(\d+) failures=(\d+)", asan_txt)
    if ma:
        asan_checks, asan_failures = int(ma.group(1)), int(ma.group(2))
    ref_rows_n = ref_equal_n = None
    mr = re.search(r"ref rows=(\d+) maskup_equal=(\d+) bits_sum_ok=(\d+) missing=(\d+)", ref_txt)
    if mr:
        ref_rows_n, ref_equal_n = int(mr.group(1)), int(mr.group(2))
    meas_win_n = meas_round_n = None
    mm2 = re.search(r"win_vs_ref=(\d+) maskup_equal=(\d+) roundtrip_exact=(\d+)", meas_txt)
    if mm2:
        meas_win_n, meas_round_n = int(mm2.group(1)), int(mm2.group(3))

    enc_s = sum(r["encode_us"] for r in final_rows) / 1e6
    dec_s = sum(r["decode_us"] for r in final_rows) / 1e6
    enc_mbps_agg = total_raw / enc_s / 1e6
    dec_mbps_agg = total_raw / dec_s / 1e6
    enc_mbps_med = statistics.median(r["raw_bytes"] / (r["encode_us"] / 1e6) / 1e6 for r in final_rows)
    dec_mbps_med = statistics.median(r["raw_bytes"] / (r["decode_us"] / 1e6) / 1e6 for r in final_rows)

    summary = {
        "codec": "QNRG v1 RGB24 8-pixel four-mode (GW8 / long RUN / MASK+QOI / COPY_UP)",
        "round": "rate8",
        "format": {"magic": "QNRG", "version": 1, "header_bytes": 20, "tail_bytes": 12,
                   "fixed_overhead_bytes": 32, "copyup_history_budget_bytes": 49152,
                   "run_max_groups": 256},
        "corpus": {"streams": n, "main": sum(1 for r in final_rows if r["split"] == "main"),
                   "holdout": sum(1 for r in final_rows if r["split"] == "holdout"),
                   "pixels": total_pixels, "raw_bytes": total_raw},
        "comparison": {
            "win_vs_ref": wins, "tie_vs_ref": ties, "lose_vs_ref": losses,
            "ref_bytes": ref_total, "actual_bytes": actual_total, "maskup_target_bytes": maskup_total,
            "saved_bytes": save_total, "saved_pct": round(save_pct, 6),
            "worst_margin_pct": float(worst["margin_vs_ref_pct"]), "worst_margin_id": worst["id"],
            "worst_margin_ref_bytes": worst["ref_bytes"], "worst_margin_actual_bytes": worst["actual_bytes"],
            "worst_margin_saved_bytes": worst["save_vs_ref"],
            "best_margin_pct": float(best["margin_vs_ref_pct"]), "best_margin_id": best["id"],
            "min_abs_saving_id": min_abs["id"], "min_abs_saving_bytes": min_abs["save_vs_ref"],
            "max_abs_saving_id": max_abs["id"], "max_abs_saving_bytes": max_abs["save_vs_ref"],
        },
        "maskup": {"equal_streams": mask_equal, "bit_equal_streams": bits_equal,
                   "est_total_bits": sum(r["est_maskup_bits"] for r in final_rows),
                   "actual_total_bits": total_bits, "bit_delta_total": total_bits - sum(r["est_maskup_bits"] for r in final_rows)},
        "roundtrip": {"exact_streams": exact, "stats_match_streams": stats_ok,
                      "mode_bits_match_streams": mode_ok, "mode_counts_match_streams": mode_counts_equal},
        "modes": mode_totals,
        "timing": {
            "note": "single-run scalar baseline on CPU1; in-memory encode/decode, excludes file I/O; not a SIMD result",
            "encode_seconds_total": round(enc_s, 6), "decode_seconds_total": round(dec_s, 6),
            "encode_raw_MBps_aggregate": round(enc_mbps_agg, 3),
            "decode_raw_MBps_aggregate": round(dec_mbps_agg, 3),
            "encode_raw_MBps_median_stream": round(enc_mbps_med, 3),
            "decode_raw_MBps_median_stream": round(dec_mbps_med, 3),
            "cpu": 1,
        },
        "by_family": by_family,
        "by_split": by_split,
        "closest_wins": closest_out,
        "verification": {
            "unit_test_checks_O2": test_checks, "unit_test_failures_O2": test_failures,
            "unit_test_pass_O2": "RESULT: PASS" in test_txt,
            "unit_test_checks_asan": asan_checks, "unit_test_failures_asan": asan_failures,
            "unit_test_pass_asan": "RESULT: PASS" in asan_txt,
            "ref_rows": ref_rows_n, "ref_maskup_equal": ref_equal_n,
            "measure_log_win_vs_ref": meas_win_n, "measure_log_roundtrip_exact": meas_round_n,
        },
        "limitations": [
            "同一批 105 条 RGB24 流（round6/round7 的 48 main + 57 holdout）；没有新增独立留出素材。",
            "只实现了标量参考实现；速度数字仅作简单基线，未做 AVX2/NEON/CUDA 或纯性能优化。",
            "COPY_UP 仅在一行宽度*3 <= 49152 B 时可用，且只允许整组 8 像素复制正上方同位置一行；不做多行历史检索。",
            "32 B 固定头尾开销；尾随/截断错误分类依赖文法解码回退路径，畸形码流可能先命中其他语义错误码。",
        ],
    }
    with open(os.path.join(args.out_dir, "summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, ensure_ascii=False, indent=2)
        f.write("\n")
    verification = {
        "expected_streams": 105,
        "final_stream_rows": len(final_rows),
        "maskup_byte_equal": mask_equal,
        "maskup_bit_equal": bits_equal,
        "win_vs_ref": wins, "tie_vs_ref": ties, "lose_vs_ref": losses,
        "roundtrip_exact": exact,
        "stats_match": stats_ok,
        "mode_bits_match": mode_ok,
        "mode_counts_match": mode_counts_equal,
        "ref_maskup_bytes_equal_to_rgb_csv": ref_equal_n,
        "unit_test_checks_O2": test_checks, "unit_test_failures_O2": test_failures,
        "unit_test_checks_asan": asan_checks, "unit_test_failures_asan": asan_failures,
        "failures": failures,
    }
    with open(os.path.join(args.out_dir, "verification.json"), "w", encoding="utf-8") as f:
        json.dump(verification, f, ensure_ascii=False, indent=2)
        f.write("\n")

    L = []
    L.append("# 第八轮 RGB8 实测汇总表（由 summarize.py 生成）\n")
    L.append("单位：字节。actual 为完整无损 QNRG v1 码流实际大小（含 32 B 头尾）；maskUp 为 review-rate7 估算目标；ref 为上游 QOI。\n")
    L.append("## 全局\n")
    L.append(f"- 流数：{n}（main {summary['corpus']['main']}，holdout {summary['corpus']['holdout']}）；像素合计 {total_pixels:,}；原始 RGB24 {total_raw:,} B。")
    L.append(f"- 实际字节 = maskUp：{mask_equal}/{n}；实际 payload bits = 独立估算：{bits_equal}/{n}；总 payload bits：{total_bits:,}。")
    L.append(f"- 对上游 QOI ref：胜 {wins} / 平 {ties} / 负 {losses}；actual {actual_total:,} B / ref {ref_total:,} B，节省 {save_total:,} B = {save_pct:.6f}%。")
    L.append(f"- 解码逐字节回环 exact：{exact}/{n}；编码/解码模式统计一致：{stats_ok}/{n}；模式位数与独立估算一致：{mode_ok}/{n}。")
    L.append(f"- 最差余量：{worst['id']} ref {worst['ref_bytes']:,} → actual {worst['actual_bytes']:,}（节省 {worst['save_vs_ref']:,} B，余量 {worst['margin_vs_ref_pct']}%）。")
    L.append("")
    L.append("## 按 family\n")
    L.append("| family | 流数 | 对 ref 胜 | ref 字节 | actual 字节 | 节省字节 | 节省% | 最差余量% | 最差 id |")
    L.append("|---|---:|---:|---:|---:|---:|---:|---:|---|")
    for x in by_family:
        L.append(f"| {x['family']} | {x['streams']} | {x['wins']} | {x['ref_bytes']:,} | {x['actual_bytes']:,} | {x['save_bytes']:,} | {x['save_pct']:.4f}% | {x['worst_margin_pct']:.4f}% | {x['worst_id']} |")
    L.append("")
    L.append("## 按 split\n")
    L.append("| split | 流数 | 对 ref 胜 | ref 字节 | actual 字节 | 节省字节 | 节省% | 最差余量% | 最差 id |")
    L.append("|---|---:|---:|---:|---:|---:|---:|---:|---|")
    for x in by_split:
        L.append(f"| {x['split']} | {x['streams']} | {x['wins']} | {x['ref_bytes']:,} | {x['actual_bytes']:,} | {x['save_bytes']:,} | {x['save_pct']:.4f}% | {x['worst_margin_pct']:.4f}% | {x['worst_id']} |")
    L.append("")
    L.append("## 余量最小的 10 条胜出\n")
    L.append("| id | family | split | ref 字节 | actual 字节 | 节省字节 | 余量% |")
    L.append("|---|---|---|---:|---:|---:|---:|")
    for x in closest_out:
        L.append(f"| {x['id']} | {x['family']} | {x['split']} | {x['ref_bytes']:,} | {x['actual_bytes']:,} | {x['save_bytes']:,} | {x['margin_pct']:.4f}% |")
    L.append("")
    L.append("## 模式分布（105 条合计）\n")
    g = mode_totals["groups"]
    L.append("| 项目 | 数值 | 占完整组比例 |")
    L.append("|---|---:|---:|")
    for key, label in [("groups", "完整 8 像素组"), ("gw8_groups", "GW8 (0)"), ("run_groups", "RUN (10)"),
                       ("mask_groups", "MASK+QOI (110)"), ("copy_up_groups", "COPY_UP (111)"),
                       ("flat_groups", "全同前像素组（RUN 覆盖）"), ("run_codes", "RUN 码字个数"),
                       ("qoi_index", "MASK 内 QOI INDEX"), ("qoi_diff", "MASK 内 QOI DIFF"),
                       ("qoi_luma", "MASK 内 QOI LUMA"), ("qoi_rgb", "MASK 内 QOI RGB")]:
        pct = f"{mode_totals[key] / g * 100:.3f}%" if key in ("gw8_groups", "run_groups", "mask_groups", "copy_up_groups", "flat_groups") else "—"
        L.append(f"| {label} | {mode_totals[key]:,} | {pct} |")
    L.append(f"| 原始短尾像素 | {mode_totals['raw_tail_pixels']:,} | — |")
    L.append(f"| 变化像素（含所有模式/短尾的状态更新） | {mode_totals['changed_pixels']:,} | — |")
    L.append(f"| GW8 位数 | {mode_totals['gw8_bits']:,} | — |")
    L.append(f"| RUN 位数 | {mode_totals['run_bits']:,} | — |")
    L.append(f"| MASK 位数 | {mode_totals['mask_bits']:,} | — |")
    L.append(f"| COPY_UP 位数 | {mode_totals['copy_up_bits']:,} | — |")
    L.append(f"| 短尾位数 | {mode_totals['tail_bits']:,} | — |")
    L.append("")
    L.append("## 简单标量基线耗时（单次、CPU1、内存内，不含文件 I/O）\n")
    L.append(f"- 编码合计 {enc_s:.3f} s，原始吞吐 {enc_mbps_agg:.2f} MB/s（逐流中位 {enc_mbps_med:.2f} MB/s）。")
    L.append(f"- 解码合计 {dec_s:.3f} s，原始吞吐 {dec_mbps_agg:.2f} MB/s（逐流中位 {dec_mbps_med:.2f} MB/s）。")
    L.append("- 仅参考基线，未做 SIMD/性能优化；非稳定基准，不可作为产品性能结论。")
    L.append("")
    L.append("## 校验\n")
    L.append(f"- unit O2: checks={test_checks}, failures={test_failures}, PASS={'RESULT: PASS' in test_txt}")
    L.append(f"- unit ASan/UBSan: checks={asan_checks}, failures={asan_failures}, PASS={'RESULT: PASS' in asan_txt}")
    L.append(f"- ref estimator: rows={ref_rows_n}, maskup_equal={ref_equal_n}")
    with open(os.path.join(args.out_dir, "summary_tables.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(L) + "\n")

    print(f"streams={n} wins={wins} ties={ties} losses={losses} maskup_equal={mask_equal} bits_equal={bits_equal} roundtrip_exact={exact}")
    print(f"actual_total={actual_total} ref_total={ref_total} saved={save_total} saved_pct={save_pct:.6f} worst={worst['id']}:{worst['margin_vs_ref_pct']}%")
    print(f"modes: groups={g} gw8={mode_totals['gw8_groups']} run={mode_totals['run_groups']} mask={mode_totals['mask_groups']} copyup={mode_totals['copy_up_groups']} raw_tail={mode_totals['raw_tail_pixels']}")
    print(f"timing: encode={enc_s:.3f}s {enc_mbps_agg:.2f}MB/s decode={dec_s:.3f}s {dec_mbps_agg:.2f}MB/s")
    if failures:
        print("FAILURES:")
        for x in failures:
            print("  ", x)
        raise SystemExit(1)


if __name__ == "__main__":
    main()
