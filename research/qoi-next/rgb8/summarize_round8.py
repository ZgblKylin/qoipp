#!/usr/bin/env python3
"""Merge round-8 holdout actual measurements, independent estimator, and verify."""
import argparse
import csv
import json
import os
import re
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
    ap.add_argument("--measure-log", default="")
    ap.add_argument("--ref-log", default="")
    args = ap.parse_args()
    os.makedirs(args.out_dir, exist_ok=True)
    rgb = read_csv(args.rgb_csv)
    meas = OrderedDict((r["id"], r) for r in read_csv(args.measure_csv))
    refs = OrderedDict((r["id"], r) for r in read_csv(args.ref_csv))
    assert len(rgb) == 59 and len(meas) == 59 and len(refs) == 59, (len(rgb), len(meas), len(refs))
    assert set(r["id"] for r in rgb) == set(meas) == set(refs)
    failures = []
    rows = []
    for r in rgb:
        id_ = r["id"]
        m = meas[id_]
        rf = refs[id_]
        ref_b = int(m["ref_bytes"])
        mask_b = int(m["maskup_bytes"])
        actual = int(m["actual_bytes"])
        bits = int(m["payload_bits"])
        est_bits = int(rf["maskup_bits_est"])
        assert ref_b == int(r["ref"]) and mask_b == int(r["maskUp"]) == int(rf["maskup_bytes"]) == int(rf["bytes_est"])
        checks = [actual == mask_b, actual == 32 + (bits + 7) // 8, bits == est_bits, actual < ref_b,
                  m["roundtrip"] == "exact", int(m["stats_match"]) == 1, int(m["mode_bits_match"]) == 1,
                  len(m["stream_sha256"]) == 64]
        mode_pairs = [
            ("groups", "est_groups"), ("gw8_groups", "est_gw8_groups"), ("run_groups", "est_run_groups"),
            ("mask_groups", "est_mask_groups"), ("copy_up_groups", "est_copy_up_groups"),
            ("flat_groups", "est_flat_groups"), ("run_codes", "est_run_codes"),
            ("changed_pixels", "est_changed_pixels"), ("raw_tail_pixels", "est_raw_tail_pixels"),
            ("qoi_index", "est_qoi_index"), ("qoi_diff", "est_qoi_diff"), ("qoi_luma", "est_qoi_luma"),
            ("qoi_rgb", "est_qoi_rgb"), ("gw8_bits", "est_gw8_bits"), ("run_bits", "est_run_bits"),
            ("mask_bits", "est_mask_bits"), ("copy_up_bits", "est_copy_up_bits"), ("tail_bits", "est_tail_bits"),
        ]
        for a, b in mode_pairs:
            checks.append(int(m[a]) == int(rf[b]))
        if not all(checks):
            failures.append(id_)
        save = ref_b - actual
        margin = save / ref_b * 100.0
        rows.append({
            "id": id_, "split": "round8_holdout", "family": m["family"], "category": m["category"],
            "group": m["group"], "width": int(m["width"]), "height": int(m["height"]),
            "pixels": int(m["pixels"]), "raw_bytes": int(m["raw_bytes"]), "ref_bytes": ref_b,
            "maskup_bytes": mask_b, "actual_bytes": actual, "payload_bits": bits,
            "payload_bytes": int(m["payload_bytes"]), "pad_bits": int(m["pad_bits"]),
            "delta_vs_ref": actual - ref_b, "save_vs_ref": save,
            "ratio_vs_ref": f"{actual / ref_b:.6f}", "save_pct_vs_ref": f"{margin:.6f}",
            "margin_vs_ref_pct": f"{margin:.6f}", "win_vs_ref": 1 if actual < ref_b else 0,
            "delta_vs_maskup": actual - mask_b, "maskup_equal": 1 if actual == mask_b else 0,
            "est_maskup_bits": est_bits, "est_bytes": int(rf["bytes_est"]),
            "est_delta_bits": bits - est_bits, "roundtrip": m["roundtrip"],
            "stats_match": int(m["stats_match"]), "mode_bits_match": int(m["mode_bits_match"]),
            "payload_crc32": m["payload_crc32"], "header_crc32": m["header_crc32"],
            "stream_sha256": m["stream_sha256"],
            "groups": int(m["groups"]), "gw8_groups": int(m["gw8_groups"]), "run_groups": int(m["run_groups"]),
            "mask_groups": int(m["mask_groups"]), "copy_up_groups": int(m["copy_up_groups"]),
            "flat_groups": int(m["flat_groups"]), "run_codes": int(m["run_codes"]),
            "changed_pixels": int(m["changed_pixels"]), "raw_tail_pixels": int(m["raw_tail_pixels"]),
            "qoi_index": int(m["qoi_index"]), "qoi_diff": int(m["qoi_diff"]), "qoi_luma": int(m["qoi_luma"]),
            "qoi_rgb": int(m["qoi_rgb"]), "gw8_bits": int(m["gw8_bits"]), "run_bits": int(m["run_bits"]),
            "mask_bits": int(m["mask_bits"]), "copy_up_bits": int(m["copy_up_bits"]),
            "tail_bits": int(m["tail_bits"]), "encode_us": int(m["encode_us"]),
            "decode_us": int(m["decode_us"]), "est_ties_gw8_mask": int(rf["est_ties_gw8_mask"]),
        })
    with open(os.path.join(args.out_dir, "rgb8_round8_holdout_streams.csv"), "w", encoding="utf-8", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        wr.writeheader(); wr.writerows(rows)
    n = len(rows)
    wins = sum(r["win_vs_ref"] for r in rows)
    actual_total = sum(r["actual_bytes"] for r in rows)
    ref_total = sum(r["ref_bytes"] for r in rows)
    mask_total = sum(r["maskup_bytes"] for r in rows)
    save = ref_total - actual_total
    worst = min(rows, key=lambda x: float(x["margin_vs_ref_pct"]))
    best = max(rows, key=lambda x: float(x["margin_vs_ref_pct"]))
    families = OrderedDict()
    for r in rows:
        families.setdefault(r["family"], []).append(r)
    order = ["r8win", "r8screen", "r8game", "r8photo"]
    by_family = []
    for k in [x for x in order if x in families] + [x for x in families if x not in order]:
        rs = families[k]
        rb = sum(x["ref_bytes"] for x in rs); ab = sum(x["actual_bytes"] for x in rs)
        by_family.append({"family": k, "streams": len(rs), "wins": sum(x["win_vs_ref"] for x in rs),
                          "ref_bytes": rb, "actual_bytes": ab, "save_bytes": rb - ab,
                          "save_pct": round((rb - ab) / rb * 100.0, 6),
                          "worst_margin_pct": min(float(x["margin_vs_ref_pct"]) for x in rs),
                          "worst_id": min(rs, key=lambda x: float(x["margin_vs_ref_pct"]))["id"]})
    mode_keys = ["groups", "gw8_groups", "run_groups", "mask_groups", "copy_up_groups", "flat_groups",
                 "run_codes", "changed_pixels", "raw_tail_pixels", "qoi_index", "qoi_diff", "qoi_luma",
                 "qoi_rgb", "gw8_bits", "run_bits", "mask_bits", "copy_up_bits", "tail_bits"]
    modes = {k: sum(r[k] for r in rows) for k in mode_keys}
    modes["est_ties_gw8_mask"] = sum(r["est_ties_gw8_mask"] for r in rows)
    closest = sorted(rows, key=lambda x: float(x["margin_vs_ref_pct"]))[:10]
    closest_out = [{"id": x["id"], "family": x["family"], "ref_bytes": x["ref_bytes"],
                    "actual_bytes": x["actual_bytes"], "save_bytes": x["save_vs_ref"],
                    "margin_pct": float(x["margin_vs_ref_pct"])} for x in closest]
    mt = read_text(args.measure_log); rt = read_text(args.ref_log)
    mm = re.search(r"win_vs_ref=(\d+) maskup_equal=(\d+) roundtrip_exact=(\d+)", mt)
    mr = re.search(r"ref rows=(\d+) maskup_equal=(\d+) bits_sum_ok=(\d+) missing=(\d+)", rt)
    summary = {
        "codec": "QNRG v1 RGB24 8-pixel four-mode (same codec as main 105)",
        "corpus": {"name": "round8 holdout", "streams": n,
                   "pixels": sum(r["pixels"] for r in rows), "raw_bytes": sum(r["raw_bytes"] for r in rows),
                   "families": {k: len(v) for k, v in families.items()}},
        "comparison": {"win_vs_ref": wins, "tie_vs_ref": n - wins, "lose_vs_ref": 0,
                       "ref_bytes": ref_total, "actual_bytes": actual_total,
                       "maskup_target_bytes": mask_total, "saved_bytes": save,
                       "saved_pct": round(save / ref_total * 100.0, 6),
                       "worst_margin_pct": float(worst["margin_vs_ref_pct"]), "worst_margin_id": worst["id"],
                       "worst_margin_ref_bytes": worst["ref_bytes"],
                       "worst_margin_actual_bytes": worst["actual_bytes"],
                       "best_margin_pct": float(best["margin_vs_ref_pct"]), "best_margin_id": best["id"]},
        "maskup": {"equal_streams": sum(r["maskup_equal"] for r in rows),
                   "bit_equal_streams": sum(1 for r in rows if r["est_delta_bits"] == 0),
                   "actual_total_bits": sum(r["payload_bits"] for r in rows),
                   "est_total_bits": sum(r["est_maskup_bits"] for r in rows)},
        "roundtrip": {"exact_streams": sum(1 for r in rows if r["roundtrip"] == "exact"),
                      "stats_match_streams": sum(r["stats_match"] for r in rows),
                      "mode_bits_match_streams": sum(r["mode_bits_match"] for r in rows)},
        "modes": modes,
        "by_family": by_family,
        "closest_wins": closest_out,
        "sha256_streams": sum(1 for r in rows if len(r["stream_sha256"]) == 64),
        "timing_note": "round8 timing ran on CPU2 concurrently with main stream export; not used as baseline",
        "source": {"dataset_items": "research/qoi-next/round8-holdout/results/dataset_items.csv",
                   "upstream_baseline": "research/qoi-next/round8-holdout/results/upstream_baseline.csv",
                   "est_review_rate7": "research/qoi-next/round8-holdout/results/est_review_rate7.csv"},
        "verification": {"measure_log": mm.groups() if mm else None,
                         "ref_log": mr.groups() if mr else None,
                         "failures": failures},
    }
    with open(os.path.join(args.out_dir, "round8_holdout_summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, ensure_ascii=False, indent=2); f.write("\n")
    ver = {"expected_streams": 59, "rows": n, "maskup_equal": summary["maskup"]["equal_streams"],
           "bits_equal": summary["maskup"]["bit_equal_streams"], "win_vs_ref": wins,
           "roundtrip_exact": summary["roundtrip"]["exact_streams"],
           "stats_match": summary["roundtrip"]["stats_match_streams"],
           "mode_bits_match": summary["roundtrip"]["mode_bits_match_streams"],
           "stream_sha256_count": summary["sha256_streams"], "failures": failures}
    with open(os.path.join(args.out_dir, "round8_holdout_verification.json"), "w", encoding="utf-8") as f:
        json.dump(ver, f, ensure_ascii=False, indent=2); f.write("\n")
    L = []
    L.append("# 第八轮新留出集（round8，59 条 RGB24）实测汇总表\n")
    L.append("单位：字节。actual 为 QNRG v1 完整无损码流实际大小（含 32 B 头尾）；maskUp 为 est_review_rate7.csv 的 rgb_maskUp；ref 为 upstream_baseline.csv 的 QOI 实际/基线字节。\n")
    L.append(f"- 流数 {n}；像素 {summary['corpus']['pixels']:,}；原始 RGB24 {summary['corpus']['raw_bytes']:,} B。")
    L.append(f"- 实际字节 = maskUp：{summary['maskup']['equal_streams']}/{n}；payload bits = 独立估算：{summary['maskup']['bit_equal_streams']}/{n}；总 bits {summary['maskup']['actual_total_bits']:,}。")
    L.append(f"- 对 QOI：胜 {wins} / 平 {n - wins} / 负 0；actual {actual_total:,} B / ref {ref_total:,} B，节省 {save:,} B = {save / ref_total * 100.0:.6f}%。")
    L.append(f"- 回环 exact {summary['roundtrip']['exact_streams']}/{n}；模式统计一致 {summary['roundtrip']['stats_match_streams']}/{n}；模式位数一致 {summary['roundtrip']['mode_bits_match_streams']}/{n}；带 64 位 hex SHA-256 的流 {summary['sha256_streams']}/{n}。")
    L.append(f"- 最差余量：{worst['id']} ref {worst['ref_bytes']:,} -> actual {worst['actual_bytes']:,}，节省 {worst['save_vs_ref']:,} B，余量 {worst['margin_vs_ref_pct']}%。")
    L.append("")
    L.append("## 按 family\n")
    L.append("| family | 流数 | 对 ref 胜 | ref 字节 | actual 字节 | 节省字节 | 节省% | 最差余量% | 最差 id |")
    L.append("|---|---:|---:|---:|---:|---:|---:|---:|---|")
    for x in by_family:
        L.append(f"| {x['family']} | {x['streams']} | {x['wins']} | {x['ref_bytes']:,} | {x['actual_bytes']:,} | {x['save_bytes']:,} | {x['save_pct']:.4f}% | {x['worst_margin_pct']:.4f}% | {x['worst_id']} |")
    L.append("")
    L.append("## 余量最小的 10 条胜出\n")
    L.append("| id | family | ref 字节 | actual 字节 | 节省字节 | 余量% |")
    L.append("|---|---|---:|---:|---:|---:|")
    for x in closest_out:
        L.append(f"| {x['id']} | {x['family']} | {x['ref_bytes']:,} | {x['actual_bytes']:,} | {x['save_bytes']:,} | {x['margin_pct']:.4f}% |")
    L.append("")
    L.append("## 模式分布（59 条合计）\n")
    g = modes["groups"]
    L.append("| 项目 | 数值 | 占完整组比例 |")
    L.append("|---|---:|---:|")
    for key, label in [("groups", "完整 8 像素组"), ("gw8_groups", "GW8"), ("run_groups", "RUN"),
                       ("mask_groups", "MASK+QOI"), ("copy_up_groups", "COPY_UP"),
                       ("flat_groups", "全同前像素组"), ("run_codes", "RUN 码字"),
                       ("qoi_index", "MASK 内 INDEX"), ("qoi_diff", "MASK 内 DIFF"),
                       ("qoi_luma", "MASK 内 LUMA"), ("qoi_rgb", "MASK 内 RGB")]:
        pct = f"{modes[key] / g * 100:.3f}%" if key in ("gw8_groups", "run_groups", "mask_groups", "copy_up_groups", "flat_groups") else "-"
        L.append(f"| {label} | {modes[key]:,} | {pct} |")
    L.append(f"| 原始短尾像素 | {modes['raw_tail_pixels']:,} | - |")
    L.append(f"| 变化像素 | {modes['changed_pixels']:,} | - |")
    L.append(f"| GW8 位数 | {modes['gw8_bits']:,} | - |")
    L.append(f"| RUN 位数 | {modes['run_bits']:,} | - |")
    L.append(f"| MASK 位数 | {modes['mask_bits']:,} | - |")
    L.append(f"| COPY_UP 位数 | {modes['copy_up_bits']:,} | - |")
    L.append(f"| 短尾位数 | {modes['tail_bits']:,} | - |")
    with open(os.path.join(args.out_dir, "round8_holdout_tables.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(L) + "\n")
    print(f"round8 rows={n} wins={wins} maskup_equal={summary['maskup']['equal_streams']} bits_equal={summary['maskup']['bit_equal_streams']} exact={summary['roundtrip']['exact_streams']} sha={summary['sha256_streams']}")
    print(f"round8 actual_total={actual_total} ref_total={ref_total} saved={save} saved_pct={save/ref_total*100:.6f} worst={worst['id']}:{worst['margin_vs_ref_pct']}%")
    if failures:
        print("FAILURES", failures)
        raise SystemExit(1)


if __name__ == "__main__":
    main()
