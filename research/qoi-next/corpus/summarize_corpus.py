#!/usr/bin/env python3
"""Summarise the round-3 corpus manifest + corpus_stats.json into CSV/Markdown tables.

Only the Python standard library is required. Writes:
  results/inventory.csv
  results/baseline.csv
  results/tiers.csv
  results/summary.md
"""
from __future__ import annotations

import csv
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
DATA = ROOT / "bin/qoi-next-research/data/round3"
RESULTS = HERE / "results"
TIER_SETS = ["4_only", "2_4", "2_3_4", "2_4_5", "2_3_4_5", "2_3_4_5_6", "2_3_4_5_6_7"]


def write_csv(path, columns, rows):
    with open(path, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=columns)
        w.writeheader()
        for r in rows:
            w.writerow({k: r.get(k, "") for k in columns})


def fmt(x, n=4):
    return "" if x is None else f"{x:.{n}f}"


def main():
    manifest = json.loads((DATA / "manifest.json").read_text(encoding="utf-8"))
    stats = json.loads((RESULTS / "corpus_stats.json").read_text(encoding="utf-8"))
    ver_path = RESULTS / "verification.json"
    verification = json.loads(ver_path.read_text(encoding="utf-8")) if ver_path.exists() else None
    items = manifest["items"]
    by = {(r["name"], r["layout"]): r for r in stats["items"]}

    inv_rows = []
    for it in items:
        alpha = it.get("alpha") or {}
        inv_rows.append({
            "name": it["name"], "group": it["group"], "category": it["category"],
            "width": it["width"], "height": it["height"], "cw": it["cw"], "ch": it["ch"],
            "bit_depth": it["bit_depth_per_channel"], "has_alpha": it["has_alpha"], "channels": it["channels"],
            "alpha_min": alpha.get("min", ""), "alpha_max": alpha.get("max", ""),
            "alpha_zero_share": fmt(alpha.get("zero_share")), "alpha_partial_share": fmt(alpha.get("partial_share")),
            "source_kind": it["source_kind"], "source_format": it["source_format"], "source_mode": it["source_mode"],
            "source": it["source"], "source_bytes": it["source_bytes"], "source_sha256": it["source_sha256"],
            "rgb24_bytes": it["files"]["rgb24"]["bytes"],
            "rgba32_bytes": it["files"].get("rgba32", {}).get("bytes", ""),
            "i420_bytes": it["files"]["i420"]["bytes"], "nv12_bytes": it["files"]["nv12"]["bytes"],
            "tags": ";".join(it["tags"]), "note_zh": it["note_zh"],
        })
    write_csv(RESULTS / "inventory.csv", list(inv_rows[0].keys()), inv_rows)

    base_rows, tier_rows = [], []
    for it in items:
        for layout in (["rgba32"] if it["has_alpha"] else []) + ["rgb24", "i420"]:
            r = by[(it["name"], layout)]
            b = r["baseline"]
            m = b["modes"]
            full = b["full_blocks"] or 1
            q = r.get("qoi") or r.get("qoy") or {}
            row = {
                "name": it["name"], "layout": layout, "group": it["group"], "category": it["category"],
                "width": it["width"], "height": it["height"], "pixels": r["pixels"],
                "residual_mean_abs": fmt(r["residual"]["mean_abs"]),
                "residual_zero_share": fmt(r["residual"]["zero_share"]),
                "residual_in_diff2_share": fmt(r["residual"]["in_diff2_sample_share"]),
                "residual_in_diff4_share": fmt(r["residual"]["in_diff4_sample_share"]),
                "baseline_bytes": b["bytes"], "baseline_bpp": fmt(b["bpp"]), "baseline_bpp_32h": fmt(b["bpp_with_32b_header"]),
                "full_blocks": b["full_blocks"], "tails": b["tails"], "tail_samples": b["tail_samples"],
                "RUN": m["RUN"], "DIFF2": m["DIFF2"], "DIFF4": m["DIFF4"], "RAW": m["RAW"],
                "share_RUN": fmt(m["RUN"] / full), "share_DIFF2": fmt(m["DIFF2"] / full),
                "share_DIFF4": fmt(m["DIFF4"] / full), "share_RAW": fmt(m["RAW"] / full),
                "codec": "qoi" if layout != "i420" else "qoy",
                "codec_bytes": q.get("total_bytes", ""), "codec_bpp": fmt(q.get("total_bpp")),
                "qoi_payload_bpp": fmt(r["qoi"]["payload_bpp"]) if "qoi" in r else "",
                "qoi_run_pixel_share": fmt(r["qoi"]["run_pixel_share"]) if "qoi" in r else "",
                "qoi_index_hit_rate_non_run": fmt(r["qoi"]["index_hit_rate_non_run"]) if "qoi" in r else "",
            }
            base_rows.append(row)
            for ts in TIER_SETS:
                t = r["tiers"][ts]
                bl = t["blocks"]
                tier_rows.append({
                    "name": it["name"], "layout": layout, "tier_set": ts,
                    "bytes": t["bytes"], "bpp": fmt(t["bpp"]), "bpp_32h": fmt(t["bpp_with_32b_header"]),
                    "RUN": bl["RUN"], "T2": bl["T2"], "T3": bl["T3"], "T4": bl["T4"], "T5": bl["T5"],
                    "T6": bl["T6"], "T7": bl["T7"], "RAW": bl["RAW"],
                })
    write_csv(RESULTS / "baseline.csv", list(base_rows[0].keys()), base_rows)
    write_csv(RESULTS / "tiers.csv", list(tier_rows[0].keys()), tier_rows)

    # ---------------- Markdown summary ----------------
    out = []
    out.append("# QOI Next 第三轮素材基线汇总（自动生成）\n")
    out.append("由 summarize_corpus.py 从 manifest.json、corpus_stats.json 与 verification.json 生成；"
               "完整逐项结果见同目录 baseline.csv、tiers.csv、inventory.csv，叙述性报告见 ../REPORT.md。\n")
    out.append("口径：16 样本分量块基线（RUN/DIFF2/DIFF4/RAW，无字典/无跨通道，短尾有效长度原值），"
               "baseline_bpp 为载荷字节折 bpp（不含 32 B 帧头）；QOI 为 third_party/qoi.h 参考编码器总字节（含 14 B 头+8 B 尾）；"
               "QOY 为 qoy_ref_encode_blocks 参考编码器总字节。RGB24/RGBA32 走 QOI，I420 走 QOY；"
               "NV12 与 I420 逻辑样本相同，共用 I420 行。\n")

    groups = {}
    for it in items:
        g = groups.setdefault(it["group"], {"items": 0, "rgb24": 0, "rgba32": 0, "i420": 0, "pixels": 0, "categories": []})
        g["items"] += 1
        g["pixels"] += it["width"] * it["height"]
        for lay in (["rgba32"] if it["has_alpha"] else []) + ["rgb24", "i420"]:
            g[lay] += 1
        if it["category"] not in g["categories"]:
            g["categories"].append(it["category"])
    total_alpha = sum(1 for it in items if it["has_alpha"])
    odd = [it for it in items if (it["width"] % 2) or (it["height"] % 2)]
    out.append("## 1. 数量与覆盖\n")
    out.append(f"- 条目：**{len(items)}**（不透明 {len(items)-total_alpha}，带 alpha {total_alpha}）；"
               f"统计行：**{len(stats['items'])}**（rgb24 {sum(1 for r in stats['items'] if r['layout']=='rgb24')}、"
               f"rgba32 {sum(1 for r in stats['items'] if r['layout']=='rgba32')}、i420 {sum(1 for r in stats['items'] if r['layout']=='i420')}）。")
    out.append(f"- 像素总数（按条目）：{sum(it['width']*it['height'] for it in items):,}；"
               f"奇宽/奇高条目：{len(odd)}（" + "、".join(f"{it['name']} {it['width']}x{it['height']}" for it in odd) + "）。")
    out.append("- 位深：全部 8 bit/通道；源模式：" + "、".join(f"{k}×{v}" for k, v in
               sorted({it['source_mode']: sum(1 for x in items if x['source_mode']==it['source_mode']) for it in items}.items())) + "。\n")
    out.append("| group | 条目 | rgb24 行 | rgba32 行 | i420 行 | 像素数 | categories |")
    out.append("|---|---:|---:|---:|---:|---:|---|")
    for gname, g in groups.items():
        out.append(f"| {gname} | {g['items']} | {g['rgb24']} | {g['rgba32']} | {g['i420']} | {g['pixels']:,} | {', '.join(g['categories'])} |")
    out.append("")

    out.append("## 2. 按 layout 的加权汇总（Σbytes / Σpixels）\n")
    out.append("| layout | 行数 | 像素数 | 基线 bpp | 基线 +32B 头 bpp | QOI/QOY 字节 bpp |")
    out.append("|---|---:|---:|---:|---:|---:|")
    for layout in ("rgb24", "rgba32", "i420"):
        rows = [r for r in stats["items"] if r["layout"] == layout]
        px = sum(r["pixels"] for r in rows)
        bb = sum(r["baseline"]["bytes"] for r in rows)
        cb = sum((r.get("qoi") or r.get("qoy"))["total_bytes"] for r in rows)
        out.append(f"| {layout} | {len(rows)} | {px:,} | {bb*8/px:.4f} | {(bb+32*len(rows))*8/px:.4f} | {cb*8/px:.4f} |")
    out.append("")
    out.append("加权 tier 模型 bpp（不含 32 B 头；仅字节模型，不是实测码流）：\n")
    out.append("| layout | " + " | ".join(TIER_SETS) + " |")
    out.append("|---|" + "---:|" * len(TIER_SETS))
    for layout in ("rgb24", "rgba32", "i420"):
        rows = [r for r in stats["items"] if r["layout"] == layout]
        px = sum(r["pixels"] for r in rows)
        vals = []
        for ts in TIER_SETS:
            b = sum(r["tiers"][ts]["bytes"] for r in rows)
            vals.append(f"{b*8/px:.4f}")
        out.append(f"| {layout} | " + " | ".join(vals) + " |")
    out.append("")

    out.append("## 3. 逐项基线（bpp）\n")
    out.append("base = 16 样本基线载荷 bpp（含 32 B 头另见 CSV）；QOI = 总字节 bpp（含 22 B 头尾）；QOY = 总字节 bpp。"
               "— 表示该条目没有对应 layout（不透明条目没有 rgba32；I420 仅由 rgb24 外部转换而来）。\n")
    out.append("| name | category | 尺寸 | A | rgb24 base | rgba32 base | i420 base | QOI rgb24 | QOI rgba32 | QOY i420 |")
    out.append("|---|---|---|---:|---:|---:|---:|---:|---:|---:|")
    def bval(name, layout, field="baseline_bpp"):
        r = by.get((name, layout))
        if not r:
            return "—"
        if field == "baseline_bpp":
            return f"{r['baseline']['bpp']:.4f}"
        if field == "qoi_bpp":
            return f"{r['qoi']['total_bpp']:.4f}" if "qoi" in r else "—"
        if field == "qoy_bpp":
            return f"{r['qoy']['total_bpp']:.4f}" if "qoy" in r else "—"
        return "—"
    for it in items:
        nm = it["name"]
        out.append(f"| {nm} | {it['category']} | {it['width']}x{it['height']} | "
                   f"{'Y' if it['has_alpha'] else ''} | {bval(nm,'rgb24')} | {bval(nm,'rgba32')} | {bval(nm,'i420')} | "
                   f"{bval(nm,'rgb24','qoi_bpp')} | {bval(nm,'rgba32','qoi_bpp')} | {bval(nm,'i420','qoy_bpp')} |")
    out.append("")

    out.append("## 4. i420 逐项 tier 模型 bpp（不含 32 B 头）\n")
    out.append("base 为 E2 基线；其余列为位宽档集合的 E2b 字节模型（RUN→最小可用档→RAW，短尾原值）。\n")
    out.append("| name | category | base | " + " | ".join(TIER_SETS) + " |")
    out.append("|---|---|---:|" + "---:|" * len(TIER_SETS))
    for it in items:
        r = by[(it["name"], "i420")]
        out.append(f"| {it['name']} | {it['category']} | {r['baseline']['bpp']:.4f} | " +
                   " | ".join(f"{r['tiers'][ts]['bpp']:.4f}" for ts in TIER_SETS) + " |")
    out.append("")

    out.append("## 5. alpha 与奇尺寸覆盖\n")
    out.append("| name | alpha min..max | zero share | partial share | 尺寸 |")
    out.append("|---|---|---:|---:|---|")
    for it in items:
        if it["has_alpha"]:
            a = it["alpha"]
            out.append(f"| {it['name']} | {a['min']}..{a['max']} | {a['zero_share']:.4f} | {a['partial_share']:.4f} | {it['width']}x{it['height']} |")
    out.append("")
    out.append("- 奇尺寸条目：" + "、".join(f"{it['name']} {it['width']}x{it['height']}" for it in odd) + "。\n")

    out.append("## 6. 校验\n")
    if verification:
        out.append(f"- verification.json: **passed={verification['passed']}**，{verification['check_count']} 项检查，"
                   f"与既有 stats_tool 三张真实图（win_img0/28/50，rgb24+i420）共 {verification['comparison_count_against_existing_stats_tool']} 项比较全部通过。")
    else:
        out.append("- verification.json 尚未生成。")
    out.append("")
    (RESULTS / "summary.md").write_text("\n".join(out) + "\n", encoding="utf-8")
    print(f"[summarize] wrote inventory.csv, baseline.csv, tiers.csv, summary.md ({len(items)} items / {len(stats['items'])} rows)")


if __name__ == "__main__":
    main()
