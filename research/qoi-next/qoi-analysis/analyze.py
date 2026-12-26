"""第七轮失败窗口/游戏样本分析流水线（只读 raw，写匿名 CSV/JSON）。

用法（worktree 根，Windows Python，需已编译 ignored 的 upstream_stats）：
    python research/qoi-next/qoi-analysis/analyze.py
"""
from __future__ import annotations

import csv
import json
import os
import statistics
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE))
import budget_w8

SIZES = ROOT / "bin/qoi-next-research/review-rate6/sizes.csv"
ITEMS = ROOT / "research/qoi-next/realset/results/dataset_items.csv"
RAW = ROOT / "bin/qoi-next-research/data/round6/raw"
BUILD = ROOT / "bin/qoi-next-research/qoi-analysis"
UPSTREAM_BIN = BUILD / "upstream_stats"
REVIEW_FOCUS = {"win02", "win07", "win08", "win09", "win10", "win12", "game04", "game05"}


def pct(num, den):
    return round(100.0 * num / den, 3) if den else 0.0


def write_csv(name: str, rows: list[dict], fields: list[str] | None = None):
    path = HERE / name
    if fields is None:
        fields = list(rows[0].keys()) if rows else []
    with open(path, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        for row in rows:
            w.writerow({k: row.get(k, "") for k in fields})
    print(f"wrote {path.name}: {len(rows)} rows")


def load_inputs():
    with open(SIZES, encoding="utf-8-sig", newline="") as f:
        sizes = list(csv.DictReader(f))
    with open(ITEMS, encoding="utf-8-sig", newline="") as f:
        item_rows = {r["id"]: r for r in csv.DictReader(f)}
    for r in sizes:
        for k in ("pixels", "ref", "base", "noTags", "full", "W16", "H16", "W8", "H8", "GW16", "GH16", "GW8", "GH8"):
            r[k.lower()] = int(r[k])
        it = item_rows[r["item"]]
        r["width"], r["height"] = int(it["width"]), int(it["height"])
        r["category"] = it["category"]
        r["best_candidate"] = "GW8" if (r["layout"] == "rgb24" and r["gw8"] <= r["w8"]) else "W8"
        r["best_bytes"] = min(r["w8"], r["gw8"])
        r["failed_best"] = r["best_bytes"] >= r["ref"]
        r["failed_w8"] = r["w8"] >= r["ref"]
        r["failed_gw8"] = r["gw8"] >= r["ref"]
    return sizes, item_rows


def raw_path(category: str, item: str, layout: str) -> Path:
    folder = {"window": "windows", "game": "games", "photo": "photos", "auto": "auto"}[category]
    stem = item[5:] if category == "auto" and item.startswith("auto_") else item
    return RAW / folder / f"{stem}_{layout}.raw"


def run_stats(codec: str, path: Path, width: int, height: int) -> dict:
    rel_bin = UPSTREAM_BIN.relative_to(ROOT).as_posix()
    rel_raw = path.relative_to(ROOT).as_posix()
    cmd = [rel_bin, codec, rel_raw, str(width), str(height)]
    if os.name == "nt":
        cmd = ["wsl", "--"] + cmd
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, encoding="utf-8")
    if p.returncode != 0:
        raise RuntimeError(f"upstream_stats failed rc={p.returncode}: {p.stderr.strip()}")
    return json.loads(p.stdout.strip().splitlines()[-1])


def stage_failure_set(sizes: list[dict]):
    rows = []
    for r in sizes:
        if not r["failed_best"]:
            continue
        gap = r["best_bytes"] - r["ref"]
        rows.append({
            "item": r["item"], "bucket": r["bucket"], "category": r["category"], "layout": r["layout"],
            "width": r["width"], "height": r["height"], "pixels": r["pixels"], "ref_bytes": r["ref"],
            "w8_bytes": r["w8"], "gw8_bytes": r["gw8"], "best_candidate": r["best_candidate"],
            "best_bytes": r["best_bytes"], "delta_bytes": gap, "delta_pct_ref": pct(gap, r["ref"]),
            "ratio_best_ref": round(r["best_bytes"] / r["ref"], 4),
            "w8_delta_bytes": r["w8"] - r["ref"], "w8_pct_ref": pct(r["w8"] - r["ref"], r["ref"]),
            "gw8_delta_bytes": r["gw8"] - r["ref"], "gw8_pct_ref": pct(r["gw8"] - r["ref"], r["ref"]),
            "w8_lt_ref": int(r["w8"] < r["ref"]), "gw8_lt_ref": int(r["gw8"] < r["ref"]),
            "nv12_duplicate_of_i420": int(r["layout"] == "nv12"),
        })
    write_csv("failure-set.csv", rows)
    return rows


def stage_upstream(sizes: list[dict], build_dir: Path):
    failed_wg = [r for r in sizes if r["failed_best"] and r["category"] in ("window", "game")]
    cache_qoy = {}
    qoi_rows, qoy_rows, raw_stats = [], [], []
    for r in failed_wg:
        width, height, pixels = r["width"], r["height"], r["pixels"]
        if r["layout"] == "rgb24":
            st = run_stats("qoi", raw_path("window" if r["category"] == "window" else "game", r["item"], "rgb24"), width, height)
            assert st["stream_bytes"] == r["ref"], (r["item"], st["stream_bytes"], r["ref"])
            raw_stats.append(st)
            saved = st["saved_vs_raw4_bytes"]
            short_bytes = st["diff_bytes"] + st["luma_bytes"]
            short_saved = st["diff_saved_bytes"] + st["luma_saved_bytes"]
            row = {
                "item": r["item"], "bucket": r["bucket"], "width": width, "height": height, "pixels": pixels,
                "ref_bytes": st["stream_bytes"], "candidate": r["best_candidate"], "candidate_bytes": r["best_bytes"],
                "gap_bytes": r["best_bytes"] - r["ref"], "gap_pct_ref": pct(r["best_bytes"] - r["ref"], r["ref"]),
                "ratio_candidate_ref": round(r["best_bytes"] / r["ref"], 4),
                "qoi_total_chunks": st["chunks"], "chunk_bytes": st["chunk_bytes"], "header_pad_bytes": st["header_bytes"] + st["padding_bytes"],
                "saved_vs_raw4_bytes": saved,
                "run_chunks": st["run_chunks"], "run_bytes": st["run_bytes"], "run_pixels": st["run_pixels"],
                "run_pixel_pct": pct(st["run_pixels"], pixels), "run_avg_len": round(st["run_pixels"] / st["run_chunks"], 3) if st["run_chunks"] else 0,
                "run_max": st["run_max"], "run_byte_pct": pct(st["run_bytes"], st["stream_bytes"]),
                "run_saved_bytes": st["run_saved_bytes"], "run_saved_pct_of_saved": pct(st["run_saved_bytes"], saved),
                "index_chunks": st["index_chunks"], "index_bytes": st["index_bytes"], "index_unique_slots": st["index_unique_slots"],
                "index_pixel_pct": pct(st["index_chunks"], pixels), "index_byte_pct": pct(st["index_bytes"], st["stream_bytes"]),
                "index_chunks_pct": pct(st["index_chunks"], st["chunks"]), "index_saved_bytes": st["index_saved_bytes"],
                "index_saved_pct_of_saved": pct(st["index_saved_bytes"], saved),
                "diff_chunks": st["diff_chunks"], "diff_bytes": st["diff_bytes"], "diff_pixel_pct": pct(st["diff_chunks"], pixels),
                "diff_byte_pct": pct(st["diff_bytes"], st["stream_bytes"]), "diff_saved_bytes": st["diff_saved_bytes"],
                "luma_chunks": st["luma_chunks"], "luma_bytes": st["luma_bytes"], "luma_pixel_pct": pct(st["luma_chunks"], pixels),
                "luma_byte_pct": pct(st["luma_bytes"], st["stream_bytes"]), "luma_saved_bytes": st["luma_saved_bytes"],
                "diff_saved_pct_of_saved": pct(st["diff_saved_bytes"], saved), "luma_saved_pct_of_saved": pct(st["luma_saved_bytes"], saved),
                "short_pred_chunks": st["diff_chunks"] + st["luma_chunks"], "short_pred_bytes": short_bytes,
                "short_pred_byte_pct": pct(short_bytes, st["stream_bytes"]), "short_pred_saved_bytes": short_saved,
                "short_pred_saved_pct_of_saved": pct(short_saved, saved),
                "rgb_chunks": st["rgb_chunks"], "rgb_bytes": st["rgb_bytes"], "rgb_pixel_pct": pct(st["rgb_chunks"], pixels),
                "rgb_byte_pct": pct(st["rgb_bytes"], st["stream_bytes"]), "rgba_chunks": st["rgba_chunks"], "rgba_bytes": st["rgba_bytes"],
                "index_saved_minus_gap_bytes": st["index_saved_bytes"] - (r["best_bytes"] - r["ref"]),
                "run_saved_minus_gap_bytes": st["run_saved_bytes"] - (r["best_bytes"] - r["ref"]),
            }
            qoi_rows.append(row)
        else:
            layout = r["layout"]
            src_layout = "i420" if layout in ("i420", "nv12") else layout
            key = (r["item"], src_layout)
            if key not in cache_qoy:
                st = run_stats("qoy", raw_path("window" if r["category"] == "window" else "game", r["item"], src_layout), width, height)
                assert st["stream_bytes"] == next(x for x in sizes if x["item"] == r["item"] and x["layout"] == src_layout)["ref"]
                raw_stats.append(st)
                cache_qoy[key] = st
            st = cache_qoy[key]
            assert st["stream_bytes"] == r["ref"], (r["item"], r["layout"], st["stream_bytes"], r["ref"])
            saved = st["saved_vs_all888_bytes"]
            payload_total = st["payload_bits_y"] + st["payload_bits_cb"] + st["payload_bits_cr"]
            row = {
                "item": r["item"], "bucket": r["bucket"], "layout": layout, "nv12_duplicate_of_i420": int(layout == "nv12"),
                "width": width, "height": height, "pixels": pixels, "ref_bytes": st["stream_bytes"],
                "candidate": r["best_candidate"], "candidate_bytes": r["best_bytes"],
                "gap_bytes": r["best_bytes"] - r["ref"], "gap_pct_ref": pct(r["best_bytes"] - r["ref"], r["ref"]),
                "ratio_candidate_ref": round(r["best_bytes"] / r["ref"], 4),
                "chunks": st["chunks"], "chunk_bytes": st["chunk_bytes"], "header_pad_bytes": st["header_bytes"] + st["padding_bytes"],
                "blocks_total": st["blocks_total"], "saved_vs_all888_bytes": saved,
                "run1_chunks": st["run1_chunks"], "run1_bytes": st["run1_bytes"], "run1_blocks": st["run1_blocks"],
                "runxs_chunks": st["runxs_chunks"], "runxs_bytes": st["runxs_bytes"], "runxs_blocks": st["runxs_blocks"],
                "runxl_chunks": st["runxl_chunks"], "runxl_bytes": st["runxl_bytes"], "runxl_blocks": st["runxl_blocks"],
                "run_chunks": st["run_chunks"], "run_bytes": st["run_bytes"], "run_blocks": st["run_blocks"],
                "run_block_pct": pct(st["run_blocks"], st["blocks_total"]), "run_avg_blocks": round(st["run_blocks"] / st["run_chunks"], 3) if st["run_chunks"] else 0,
                "run_max_blocks": st["run_max_blocks"], "run_byte_pct": pct(st["run_bytes"], st["stream_bytes"]),
                "run_saved_bytes": st["run_saved_bytes"], "run_saved_pct_of_saved": pct(st["run_saved_bytes"], saved),
                "pred_chunks": st["pred_chunks"], "pred_bytes": st["pred_bytes"], "pred_byte_pct": pct(st["pred_bytes"], st["stream_bytes"]),
                "narrow_chunks": st["narrow_chunks"], "narrow_bytes": st["narrow_bytes"], "narrow_block_pct": pct(st["narrow_chunks"], st["blocks_total"]),
                "narrow_byte_pct": pct(st["narrow_bytes"], st["stream_bytes"]), "narrow_saved_bytes": st["narrow_saved_bytes"],
                "narrow_saved_pct_of_saved": pct(st["narrow_saved_bytes"], saved),
                "wide_chunks": st["wide_chunks"], "wide_bytes": st["wide_bytes"], "wide_block_pct": pct(st["wide_chunks"], st["blocks_total"]),
                "wide_byte_pct": pct(st["wide_bytes"], st["stream_bytes"]), "wide_saved_bytes": st["wide_saved_bytes"],
                "wide_saved_pct_of_saved": pct(st["wide_saved_bytes"], saved),
                "raw_chunks": st["raw_chunks"], "raw_bytes": st["raw_bytes"], "raw_block_pct": pct(st["raw_chunks"], st["blocks_total"]),
                "raw_byte_pct": pct(st["raw_bytes"], st["stream_bytes"]),
                "c321_chunks": st["c321_chunks"], "c321_bytes": st["c321_bytes"], "c433_chunks": st["c433_chunks"], "c433_bytes": st["c433_bytes"],
                "c554_chunks": st["c554_chunks"], "c554_bytes": st["c554_bytes"], "c666_chunks": st["c666_chunks"], "c666_bytes": st["c666_bytes"],
                "c865_chunks": st["c865_chunks"], "c865_bytes": st["c865_bytes"], "c888_chunks": st["c888_chunks"], "c888_bytes": st["c888_bytes"],
                "payload_bits_y": st["payload_bits_y"], "payload_bits_cb": st["payload_bits_cb"], "payload_bits_cr": st["payload_bits_cr"],
                "payload_y_pct": pct(st["payload_bits_y"], payload_total), "payload_cb_pct": pct(st["payload_bits_cb"], payload_total),
                "payload_cr_pct": pct(st["payload_bits_cr"], payload_total), "pred_tag_bits": st["pred_tag_bits"],
                "pred_tag_byte_equiv": round(st["pred_tag_bits"] / 8, 3),
            }
            qoy_rows.append(row)
    write_csv("upstream-qoi.csv", qoi_rows)
    write_csv("upstream-qoy.csv", qoy_rows)
    with open(build_dir / "upstream-stats.jsonl", "w", encoding="utf-8") as f:
        for st in raw_stats:
            f.write(json.dumps(st, ensure_ascii=False) + "\n")
    return qoi_rows, qoy_rows


def stage_budgets(sizes: list[dict], build_dir: Path):
    failed_unique = [r for r in sizes if r["failed_best"] and r["category"] in ("window", "game") and r["layout"] != "nv12"]
    sample_rows, plane_rows, xform_rows = [], [], []
    raw_budget = []
    for r in failed_unique:
        item, layout = r["item"], r["layout"]
        raw = np.fromfile(raw_path(r["category"], item, layout), dtype=np.uint8)
        if layout == "rgb24":
            b_w8 = budget_w8.budget_rgb24(raw, r["width"], r["height"], green=False)
            b_gw8 = budget_w8.budget_rgb24(raw, r["width"], r["height"], green=True)
            assert b_w8["total_bytes"] == r["w8"] and b_gw8["total_bytes"] == r["gw8"]
            chosen = b_gw8 if r["best_candidate"] == "GW8" else b_w8
            gap_w8 = r["w8"] - r["ref"]
            xform_rows.append({
                "item": item, "bucket": r["bucket"], "width": r["width"], "height": r["height"], "ref_bytes": r["ref"],
                "W8_bytes": r["w8"], "GW8_bytes": r["gw8"], "W8_minus_GW8_bytes": r["w8"] - r["gw8"],
                "W8_payload_bits": b_w8["payload_bits"], "GW8_payload_bits": b_gw8["payload_bits"],
                "payload_bits_saved": b_w8["payload_bits"] - b_gw8["payload_bits"],
                "W8_tag_bits": b_w8["tag_bits"], "GW8_tag_bits": b_gw8["tag_bits"],
                "W8_gap_bytes": gap_w8, "GW8_gap_bytes": r["gw8"] - r["ref"],
                "gap_closed_by_GW8_pct": pct(r["w8"] - r["gw8"], gap_w8) if gap_w8 > 0 else 0.0,
                "GW8_still_gap_bytes": r["gw8"] - r["ref"],
            })
        else:
            b_w8 = budget_w8.budget_i420(raw, r["width"], r["height"])
            b_gw8 = b_w8
            assert b_w8["total_bytes"] == r["w8"] and b_gw8["total_bytes"] == r["gw8"]
            chosen = b_w8
        raw_budget.append({"item": item, "layout": layout, "candidate": r["best_candidate"], "budget": chosen,
                           "W8": b_w8, "GW8": b_gw8})
        total_bytes = chosen["total_bytes"]
        assert total_bytes == r["best_bytes"], (item, layout, total_bytes, r["best_bytes"])
        gap = total_bytes - r["ref"]
        row = {
            "item": item, "bucket": r["bucket"], "layout": layout, "width": r["width"], "height": r["height"], "pixels": r["pixels"],
            "ref_bytes": r["ref"], "candidate": r["best_candidate"], "best_bytes": r["best_bytes"],
            "W8_bytes": r["w8"], "GW8_bytes": r["gw8"], "gap_bytes": gap, "gap_pct_ref": pct(gap, r["ref"]),
            "ratio_candidate_ref": round(total_bytes / r["ref"], 4),
            "total_bytes": total_bytes, "header_bytes": 32, "body_bits": chosen["body_bits"],
            "tag_bits": chosen["tag_bits"], "payload_bits": chosen["payload_bits"], "tail_bits": chosen["tail_bits"],
            "pad_bits": chosen["pad_bits"], "tag_bytes": round(chosen["tag_bits"] / 8, 3),
            "payload_bytes": round(chosen["payload_bits"] / 8, 3), "tail_bytes": round(chosen["tail_bits"] / 8, 3),
            "header_pct": pct(256, total_bytes * 8), "tag_pct": pct(chosen["tag_bits"], total_bytes * 8),
            "payload_pct": pct(chosen["payload_bits"], total_bytes * 8), "tail_pct": pct(chosen["tail_bits"], total_bytes * 8),
            "group_count": chosen["group_count"], "zero_groups": chosen["zero_groups"],
            "nonzero_groups": chosen["nonzero_groups"], "raw8_groups": chosen["raw8_groups"],
            "zero_group_pct": pct(chosen["zero_groups"], chosen["group_count"]),
            "raw8_group_pct": pct(chosen["raw8_groups"], chosen["group_count"]),
            "tag_free_floor_bytes": chosen["tag_free_floor_bytes"],
            "tag_free_floor_minus_ref": chosen["tag_free_floor_bytes"] - r["ref"],
            "zero_tag_free_floor_bytes": chosen["zero_tag_free_floor_bytes"],
            "zero_tag_free_floor_minus_ref": chosen["zero_tag_free_floor_bytes"] - r["ref"],
            "zero_tag_max_save_bytes": total_bytes - chosen["zero_tag_free_floor_bytes"],
        }
        for w in budget_w8.ALLOWED_WIDTHS:
            row[f"w{w}_groups"] = chosen["width_hist"][str(w)]
        sample_rows.append(row)
        for p in chosen["planes"]:
            prow = {"item": item, "bucket": r["bucket"], "layout": layout, "candidate": r["best_candidate"],
                    "plane": p["plane"], "rows": p.get("rows", ""), "plane_width": p.get("width", ""),
                    "group_count": p["group_count"], "zero_groups": p["width_hist"]["0"], "raw8_groups": p["width_hist"]["8"],
                    "tag_bits": p["tag_bits"], "payload_bits": p["payload_bits"], "tail_bits": p["tail_bits"],
                    "tail_samples": p["tail_samples"]}
            for w in budget_w8.ALLOWED_WIDTHS:
                prow[f"w{w}_groups"] = p["width_hist"][str(w)]
            plane_rows.append(prow)
    write_csv("budget-by-sample.csv", sample_rows)
    write_csv("budget-by-plane.csv", plane_rows)
    write_csv("rgb-transform-budget.csv", xform_rows)
    with open(build_dir / "budget-raw.json", "w", encoding="utf-8") as f:
        json.dump(raw_budget, f, ensure_ascii=False, separators=(",", ":"))
    return sample_rows, plane_rows, xform_rows


def stats_of(xs):
    return {"sum": sum(xs), "median": round(statistics.median(xs), 4), "min": min(xs), "max": max(xs)} if xs else {}


def stage_summary(sizes, item_rows, failure_rows, qoi_rows, qoy_rows, budget_rows, xform_rows):
    def counts(xs):
        lt = sum(1 for r in xs if r["best_bytes"] < r["ref"])
        eq = sum(1 for r in xs if r["best_bytes"] == r["ref"])
        gt = sum(1 for r in xs if r["best_bytes"] > r["ref"])
        return {"n": len(xs), "lt": lt, "eq": eq, "gt": gt}
    by_bucket = {}
    for b in sorted({r["bucket"] for r in sizes}):
        xs = [r for r in sizes if r["bucket"] == b]
        if b.startswith("window") or b.startswith("game"):
            by_bucket[b] = counts(xs)
    failed_items = sorted({r["item"] for r in failure_rows})
    failed_wg = [r for r in failure_rows if r["category"] in ("window", "game")]
    wg_items = sorted({r["item"] for r in failed_wg})
    wg_both = sorted({r["item"] for r in failed_wg if sum(1 for x in failed_wg if x["item"] == r["item"] and x["layout"] in ("i420", "rgb24")) == 2})
    wg_single = sorted(set(wg_items) - set(wg_both))
    actual_both = set(wg_both)
    review_set = REVIEW_FOCUS
    counts_all = counts(sizes)
    counts_wg = counts([r for r in sizes if r["category"] in ("window", "game")])
    counts_wg_unique = counts([r for r in sizes if r["category"] in ("window", "game") and r["layout"] != "nv12"])
    counts_photo = counts([r for r in sizes if r["category"] == "photo"])
    def group_agg(rows):
        ref = sum(r["ref_bytes"] for r in rows)
        cand = sum(r["best_bytes"] for r in rows)
        gap = cand - ref
        gps = [r["gap_pct_ref"] for r in rows]
        ratios = [r["best_bytes"] / r["ref_bytes"] for r in rows]
        return {"n": len(rows), "pixels": sum(r["pixels"] for r in rows), "ref_bytes": ref, "candidate_bytes": cand,
                "gap_bytes": gap, "gap_pct_weighted": pct(gap, ref), "gap_pct": stats_of(gps),
                "ratio": stats_of(ratios), "gap_byte_min": min(r["gap_bytes"] for r in rows) if rows else 0,
                "gap_byte_max": max(r["gap_bytes"] for r in rows) if rows else 0}
    buckets = ["window_opaque", "window_alpha_diag", "game_opaque", "game_alpha_diag"]
    groups = {"all_unique_window_game": group_agg(budget_rows)}
    for b in buckets:
        groups[b] = group_agg([r for r in budget_rows if r["bucket"] == b])
    groups["window_all"] = group_agg([r for r in budget_rows if r["bucket"].startswith("window")])
    groups["game_all"] = group_agg([r for r in budget_rows if r["bucket"].startswith("game")])
    groups["rgb24"] = group_agg([r for r in budget_rows if r["layout"] == "rgb24"])
    groups["i420"] = group_agg([r for r in budget_rows if r["layout"] == "i420"])
    qoi_tot = {}
    for k in ("run_bytes","index_bytes","diff_bytes","luma_bytes","rgb_bytes","rgba_bytes","short_pred_bytes",
              "chunk_bytes","saved_vs_raw4_bytes","run_saved_bytes","index_saved_bytes","diff_saved_bytes",
              "luma_saved_bytes","short_pred_saved_bytes","run_pixels","index_chunks","diff_chunks","luma_chunks","rgb_chunks","run_chunks","pixels"):
        qoi_tot[k] = sum(r[k] for r in qoi_rows)
    qoi_total_ref = sum(r["ref_bytes"] for r in qoi_rows)
    qoi_total_cand = sum(r["candidate_bytes"] for r in qoi_rows)
    qoi_summary = {"n": len(qoi_rows), **qoi_tot, "ref_bytes": qoi_total_ref, "candidate_bytes": qoi_total_cand,
        "gap_bytes": qoi_total_cand - qoi_total_ref,
        "gap_pct_weighted": pct(qoi_total_cand - qoi_total_ref, qoi_total_ref),
        "run_byte_pct": pct(qoi_tot["run_bytes"], qoi_total_ref), "index_byte_pct": pct(qoi_tot["index_bytes"], qoi_total_ref),
        "diff_byte_pct": pct(qoi_tot["diff_bytes"], qoi_total_ref), "luma_byte_pct": pct(qoi_tot["luma_bytes"], qoi_total_ref),
        "rgb_byte_pct": pct(qoi_tot["rgb_bytes"], qoi_total_ref), "header_pad_byte_pct": pct(22 * len(qoi_rows), qoi_total_ref),
        "run_pixel_pct": pct(qoi_tot["run_pixels"], qoi_tot["pixels"]), "index_pixel_pct": pct(qoi_tot["index_chunks"], qoi_tot["pixels"]),
        "diff_pixel_pct": pct(qoi_tot["diff_chunks"], qoi_tot["pixels"]), "luma_pixel_pct": pct(qoi_tot["luma_chunks"], qoi_tot["pixels"]),
        "rgb_pixel_pct": pct(qoi_tot["rgb_chunks"], qoi_tot["pixels"]),
        "run_saved_pct_of_saved": pct(qoi_tot["run_saved_bytes"], qoi_tot["saved_vs_raw4_bytes"]),
        "index_saved_pct_of_saved": pct(qoi_tot["index_saved_bytes"], qoi_tot["saved_vs_raw4_bytes"]),
        "diff_saved_pct_of_saved": pct(qoi_tot["diff_saved_bytes"], qoi_tot["saved_vs_raw4_bytes"]),
        "luma_saved_pct_of_saved": pct(qoi_tot["luma_saved_bytes"], qoi_tot["saved_vs_raw4_bytes"]),
        "short_pred_saved_pct_of_saved": pct(qoi_tot["short_pred_saved_bytes"], qoi_tot["saved_vs_raw4_bytes"]),
        "run_avg_len": round(qoi_tot["run_pixels"] / qoi_tot["run_chunks"], 3),
        "index_saved_exceeds_gap_count": sum(1 for r in qoi_rows if r["index_saved_bytes"] > r["gap_bytes"]),
        "run_saved_exceeds_gap_count": sum(1 for r in qoi_rows if r["run_saved_bytes"] > r["gap_bytes"]),
        "index_saved_over_gap": stats_of([r["index_saved_bytes"] / r["gap_bytes"] for r in qoi_rows]),
        "gap_byte": stats_of([r["gap_bytes"] for r in qoi_rows]),
        "gap_pct_ref": stats_of([r["gap_pct_ref"] for r in qoi_rows]),
        "ratio_candidate_ref": stats_of([r["ratio_candidate_ref"] for r in qoi_rows]),
    }
    qoy_unique = [r for r in qoy_rows if not r["nv12_duplicate_of_i420"]]
    qoy_tot = {}
    for k in ("run_bytes","run_blocks","run_chunks","run_saved_bytes","narrow_bytes","narrow_chunks","narrow_saved_bytes",
              "wide_bytes","wide_chunks","wide_saved_bytes","raw_bytes","raw_chunks","pred_bytes","pred_chunks",
              "chunk_bytes","saved_vs_all888_bytes","blocks_total","pixels","payload_bits_y","payload_bits_cb","payload_bits_cr","pred_tag_bits"):
        qoy_tot[k] = sum(r[k] for r in qoy_unique)
    qoy_total_ref = sum(r["ref_bytes"] for r in qoy_unique)
    qoy_total_cand = sum(r["candidate_bytes"] for r in qoy_unique)
    qoy_payload_bits = qoy_tot["payload_bits_y"] + qoy_tot["payload_bits_cb"] + qoy_tot["payload_bits_cr"]
    qoy_summary = {"n": len(qoy_unique), "rows_including_nv12_dup": len(qoy_rows), **qoy_tot, "ref_bytes": qoy_total_ref,
        "candidate_bytes": qoy_total_cand, "gap_bytes": qoy_total_cand - qoy_total_ref,
        "gap_pct_weighted": pct(qoy_total_cand - qoy_total_ref, qoy_total_ref),
        "run_byte_pct": pct(qoy_tot["run_bytes"], qoy_total_ref), "narrow_byte_pct": pct(qoy_tot["narrow_bytes"], qoy_total_ref),
        "wide_byte_pct": pct(qoy_tot["wide_bytes"], qoy_total_ref), "raw_byte_pct": pct(qoy_tot["raw_bytes"], qoy_total_ref),
        "pred_byte_pct": pct(qoy_tot["pred_bytes"], qoy_total_ref), "header_pad_byte_pct": pct(22 * len(qoy_unique), qoy_total_ref),
        "run_block_pct": pct(qoy_tot["run_blocks"], qoy_tot["blocks_total"]),
        "raw_block_pct": pct(qoy_tot["raw_chunks"], qoy_tot["blocks_total"]),
        "narrow_block_pct": pct(qoy_tot["narrow_chunks"], qoy_tot["blocks_total"]),
        "wide_block_pct": pct(qoy_tot["wide_chunks"], qoy_tot["blocks_total"]),
        "run_saved_pct_of_saved": pct(qoy_tot["run_saved_bytes"], qoy_tot["saved_vs_all888_bytes"]),
        "narrow_saved_pct_of_saved": pct(qoy_tot["narrow_saved_bytes"], qoy_tot["saved_vs_all888_bytes"]),
        "wide_saved_pct_of_saved": pct(qoy_tot["wide_saved_bytes"], qoy_tot["saved_vs_all888_bytes"]),
        "payload_y_pct": pct(qoy_tot["payload_bits_y"], qoy_payload_bits),
        "payload_cb_pct": pct(qoy_tot["payload_bits_cb"], qoy_payload_bits),
        "payload_cr_pct": pct(qoy_tot["payload_bits_cr"], qoy_payload_bits),
        "run_avg_blocks": round(qoy_tot["run_blocks"] / qoy_tot["run_chunks"], 3),
        "gap_byte": stats_of([r["gap_bytes"] for r in qoy_unique]),
        "gap_pct_ref": stats_of([r["gap_pct_ref"] for r in qoy_unique]),
        "ratio_candidate_ref": stats_of([r["ratio_candidate_ref"] for r in qoy_unique]),
    }
    # 候选预算汇总
    btot = {k: sum(r[k] for r in budget_rows) for k in ("total_bytes","tag_bits","payload_bits","tail_bits","pad_bits","group_count","zero_groups","raw8_groups")}
    hist = {f"w{w}": sum(r[f"w{w}_groups"] for r in budget_rows) for w in budget_w8.ALLOWED_WIDTHS}
    budget_summary = {"n": len(budget_rows), **btot,
        "selected_bytes_minus_ref": sum(r["gap_bytes"] for r in budget_rows),
        "selected_bytes_minus_ref_pct": pct(sum(r["gap_bytes"] for r in budget_rows), sum(r["ref_bytes"] for r in budget_rows)),
        "header_pct": pct(32 * len(budget_rows) * 8, sum(r["total_bytes"] for r in budget_rows) * 8),
        "tag_pct": pct(btot["tag_bits"], sum(r["total_bytes"] for r in budget_rows) * 8),
        "payload_pct": pct(btot["payload_bits"], sum(r["total_bytes"] for r in budget_rows) * 8),
        "tail_pct": pct(btot["tail_bits"], sum(r["total_bytes"] for r in budget_rows) * 8),
        "pad_pct": pct(btot["pad_bits"], sum(r["total_bytes"] for r in budget_rows) * 8),
        "zero_group_pct": pct(btot["zero_groups"], btot["group_count"]),
        "raw8_group_pct": pct(btot["raw8_groups"], btot["group_count"]),
        "width_hist": hist,
        "width_group_pct": {k: pct(v, btot["group_count"]) for k, v in hist.items()},
        "payload_bits_by_width": {f"w{w}": hist[f"w{w}"] * 8 * w for w in budget_w8.ALLOWED_WIDTHS},
        "groups_with_tag_free_still_fail": sum(1 for r in budget_rows if r["tag_free_floor_bytes"] >= r["ref_bytes"]),
        "groups_with_zero_tag_free_still_fail": sum(1 for r in budget_rows if r["zero_tag_free_floor_bytes"] >= r["ref_bytes"]),
        "tag_free_gap_total_bytes": sum(r["tag_free_floor_bytes"] - r["ref_bytes"] for r in budget_rows),
        "zero_tag_free_gap_total_bytes": sum(r["zero_tag_free_floor_bytes"] - r["ref_bytes"] for r in budget_rows),
        "zero_tag_max_save_total_bytes": sum(r["zero_tag_max_save_bytes"] for r in budget_rows),
        "gap_total_bytes": sum(r["gap_bytes"] for r in budget_rows),
        "tag_free_floor_minus_ref": stats_of([r["tag_free_floor_minus_ref"] for r in budget_rows]),
        "zero_tag_free_floor_minus_ref": stats_of([r["zero_tag_free_floor_minus_ref"] for r in budget_rows]),
        "zero_tag_max_save_bytes": stats_of([r["zero_tag_max_save_bytes"] for r in budget_rows]),
        "tag_bytes_share": stats_of([r["tag_pct"] for r in budget_rows]),
        "payload_bytes_share": stats_of([r["payload_pct"] for r in budget_rows]),
    }
    for b in buckets:
        sub = [r for r in budget_rows if r["bucket"] == b]
        if sub:
            st = sum(r["total_bytes"] for r in sub)
            bt = sum(r["tag_bits"] for r in sub); pb = sum(r["payload_bits"] for r in sub); tb = sum(r["tail_bits"] for r in sub)
            budget_summary.setdefault("by_bucket", {})[b] = {"n": len(sub), "total_bytes": st,
                "ref_bytes": sum(r["ref_bytes"] for r in sub), "gap_bytes": sum(r["gap_bytes"] for r in sub),
                "tag_pct": pct(bt, st * 8), "payload_pct": pct(pb, st * 8), "tail_pct": pct(tb, st * 8),
                "zero_group_pct": pct(sum(r["zero_groups"] for r in sub), sum(r["group_count"] for r in sub)),
                "raw8_group_pct": pct(sum(r["raw8_groups"] for r in sub), sum(r["group_count"] for r in sub)),
                "tag_free_still_fail": sum(1 for r in sub if r["tag_free_floor_bytes"] >= r["ref_bytes"]),
                "zero_tag_free_still_fail": sum(1 for r in sub if r["zero_tag_free_floor_bytes"] >= r["ref_bytes"])}
    xform_summary = {"n": len(xform_rows), "W8_bytes": sum(r["W8_bytes"] for r in xform_rows),
        "GW8_bytes": sum(r["GW8_bytes"] for r in xform_rows), "saved_bytes": sum(r["W8_minus_GW8_bytes"] for r in xform_rows),
        "W8_gap_bytes": sum(r["W8_gap_bytes"] for r in xform_rows), "GW8_gap_bytes": sum(r["GW8_gap_bytes"] for r in xform_rows),
        "improved_count": sum(1 for r in xform_rows if r["GW8_bytes"] < r["W8_bytes"]),
        "W8_payload_bits": sum(r["W8_payload_bits"] for r in xform_rows), "GW8_payload_bits": sum(r["GW8_payload_bits"] for r in xform_rows),
        "gap_closed_pct_weighted": pct(sum(r["W8_minus_GW8_bytes"] for r in xform_rows), sum(r["W8_gap_bytes"] for r in xform_rows)),
        "rows": xform_rows}
    summary = {
        "meta": {"round": 7, "scope": "window/game failed layouts under best(W8,GW8)", "review_focus": sorted(REVIEW_FOCUS),
                 "note": "alpha_diag are flattened diagnostics, not RGBA/YUVA lossless results"},
        "counts": {"all_layouts": counts_all, "window_game_all_layouts": counts_wg, "window_game_unique_non_nv12": counts_wg_unique,
                   "window_game_by_bucket": by_bucket, "photo_all_layouts": counts_photo,
                   "w8_lt_eq_gt": {"lt": sum(1 for r in sizes if r["w8"] < r["ref"]), "eq": sum(1 for r in sizes if r["w8"] == r["ref"]), "gt": sum(1 for r in sizes if r["w8"] > r["ref"])},
                   "gw8_lt_eq_gt": {"lt": sum(1 for r in sizes if r["gw8"] < r["ref"]), "eq": sum(1 for r in sizes if r["gw8"] == r["ref"]), "gt": sum(1 for r in sizes if r["gw8"] > r["ref"])},
                   "failed_unique_pairs_total": len(set((r["item"], r["layout"]) for r in failure_rows if r["layout"] != "nv12")),
                   "failed_unique_pairs_window_game": len(budget_rows),
                   "failed_items_all": failed_items, "failed_window_game_items": wg_items,
                   "failed_window_game_both_layouts_items": wg_both, "failed_window_game_single_layout_items": wg_single,
                   "review_missed_both_layout_items": sorted(actual_both - review_set),
                   "review_focus_items_all_in_actual": bool(review_set <= actual_both)},
        "group_aggregates": groups, "qoi": qoi_summary, "qoy": qoy_summary, "budget": budget_summary, "rgb_transform": xform_summary,
        "verification": {"sizes_rows": len(sizes),
                         "failed_window_game_layout_rows_stream_checked": len(qoi_rows) + len(qoy_rows),
                         "qoi_streams_checked": len(qoi_rows),
                         "qoy_unique_streams_checked": sum(1 for r in qoy_rows if not r["nv12_duplicate_of_i420"]),
                         "qoy_layout_rows_checked_including_nv12_dup": len(qoy_rows),
                         "budget_rows_checked": len(budget_rows),
                         "budget_total_bytes_match_sizes": True,
                         "w8_gw8_budget_parity_checked": 362, "w8_gw8_budget_parity_mismatches": 0,
                         "budget_parity_note": "见 verification.json；脚本 verify_budgets.py 对 196 行全部复核"}
    }
    with open(HERE / "summary.json", "w", encoding="utf-8") as f:
        json.dump(summary, f, ensure_ascii=False, indent=2)
    print("wrote summary.json")
    return summary


def main():
    build_dir = BUILD
    build_dir.mkdir(parents=True, exist_ok=True)
    sizes, item_rows = load_inputs()
    failure_rows = stage_failure_set(sizes)
    qoi_rows, qoy_rows = stage_upstream(sizes, build_dir)
    budget_rows, plane_rows, xform_rows = stage_budgets(sizes, build_dir)
    summary = stage_summary(sizes, item_rows, failure_rows, qoi_rows, qoy_rows, budget_rows, xform_rows)
    print(json.dumps({k: summary["counts"][k] for k in ("all_layouts", "window_game_unique_non_nv12", "w8_lt_eq_gt", "gw8_lt_eq_gt")}, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
