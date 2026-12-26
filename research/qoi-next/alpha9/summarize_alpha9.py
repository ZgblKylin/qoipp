#!/usr/bin/env python3
"""Summarize alpha9 comparison.csv into results/summary.{json,md}.

No timing claims: alpha9 measures actual full-stream sizes, roundtrips and SHAs.
"""
import csv
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(HERE, "results")
ITEMS = os.path.join(HERE, "items_alpha9.tsv")
COMP = os.path.join(RES, "comparison.csv")
CORE = os.path.join(RES, "verification_core.json")
NEWDATA_UPSTREAM = os.path.join(HERE, "..", "round9-newdata", "results", "alpha_upstream.csv")

SETS = ["legacy15", "round8_alpha", "round9_holdout"]
SET_LABELS = {"legacy15": "legacy15 (old round3 alpha rebuilt)", "round8_alpha": "round8_alpha (3 real varying-alpha)", "round9_holdout": "round9_holdout (27 new real transparent)"}
ROUND9_REF_QOI = 25548046
ROUND9_REF_QOY4 = 11618036
LEGACY_REF_QOI = 2792912
LEGACY_REF_QOY4 = 1291191
LEGACY_REF_QOY3 = 817402


def num(x):
    return float(x) if x not in ("", None) else 0.0


def main():
    rows = list(csv.DictReader(open(COMP, encoding="utf-8")))
    core = json.load(open(CORE, encoding="utf-8")) if os.path.exists(CORE) else {}
    assert len(rows) == 45, len(rows)

    def agg(rs):
        px = sum(int(r["pixels"]) for r in rs)
        t = lambda k: sum(int(r[k]) for r in rs)
        return {
            "items": len(rs), "pixels": px,
            "rgba32_bytes": t("rgba32_bytes"), "qoi_rgba_bytes": t("qoi_rgba_bytes"),
            "rgba32_bpp": 8.0 * t("rgba32_bytes") / px, "qoi_rgba_bpp": 8.0 * t("qoi_rgba_bytes") / px,
            "rgba32_minus_qoi_bytes": t("rgba32_bytes") - t("qoi_rgba_bytes"),
            "rgba32_vs_qoi_ratio": t("rgba32_bytes") / t("qoi_rgba_bytes"),
            "rgba32_wins": sum(1 for r in rs if r["rgba_vs_qoi_verdict"] == "cand_smaller"),
            "rgba32_equal": sum(1 for r in rs if r["rgba_vs_qoi_verdict"] == "equal"),
            "rgba32_loses": sum(1 for r in rs if r["rgba_vs_qoi_verdict"] == "cand_larger"),
            "yuva_bytes": t("yuva_bytes"), "qoy4_bytes": t("qoy4_bytes"),
            "yuva_bpp": 8.0 * t("yuva_bytes") / px, "qoy4_bpp": 8.0 * t("qoy4_bytes") / px,
            "yuva_minus_qoy4_bytes": t("yuva_bytes") - t("qoy4_bytes"),
            "yuva_vs_qoy4_ratio": t("yuva_bytes") / t("qoy4_bytes"),
            "yuva_wins": sum(1 for r in rs if r["yuva_vs_qoy_verdict"] == "cand_smaller"),
            "yuva_equal": sum(1 for r in rs if r["yuva_vs_qoy_verdict"] == "equal"),
            "yuva_loses": sum(1 for r in rs if r["yuva_vs_qoy_verdict"] == "cand_larger"),
            "qoi_rgb_bytes": t("qoi_rgb_bytes"), "qoi_alpha_delta_bytes": t("qoi_alpha_delta_bytes"),
            "qoi_alpha_delta_bpp": 8.0 * t("qoi_alpha_delta_bytes") / px,
            "qoy3_bytes": t("qoy3_bytes"), "qoy_alpha_delta_bytes": t("qoy_alpha_delta_bytes"),
            "qoy_alpha_delta_bpp": 8.0 * t("qoy_alpha_delta_bytes") / px,
            "cand_yuva_a_bits": t("cand_yuva_a_bits"), "cand_yuva_a_bytes": t("cand_yuva_a_bits") / 8.0,
            "cand_yuva_a_bpp": t("cand_yuva_a_bits") / px,
            "cand_yuva_yuv_bytes": sum(num(r["cand_yuva_yuv_bpp"]) * int(r["pixels"]) / 8.0 for r in rs),
            "cand_yuva_yuv_bpp": sum(num(r["cand_yuva_yuv_bpp"]) * int(r["pixels"]) for r in rs) / px,
            "rgba_roundtrip_exact": sum(1 for r in rs if r["rgba32_roundtrip"] == "exact"),
            "yuva_roundtrip_exact": sum(1 for r in rs if r["yuva_roundtrip"] == "exact"),
            "qoi_roundtrip_exact": sum(1 for r in rs if r["qoi_roundtrip"] == "exact"),
            "qoy_roundtrip_exact": sum(1 for r in rs if r["qoy_roundtrip"] == "exact"),
            "qoi3_roundtrip_exact": sum(1 for r in rs if r["qoi_rgb_roundtrip"] == "exact"),
            "errors_nonempty": sum(1 for r in rs if r["errors"].strip()),
            "alpha_zero_pct_weighted": sum(num(r["alpha_zero_pct"]) * int(r["pixels"]) for r in rs) / px,
            "alpha_full_pct_weighted": sum(num(r["alpha_full_pct"]) * int(r["pixels"]) for r in rs) / px,
            "alpha_partial_pct_weighted": sum(num(r["alpha_partial_pct"]) * int(r["pixels"]) for r in rs) / px,
            "alpha_varying_items": sum(1 for r in rs if num(r["alpha_min"]) < num(r["alpha_max"])),
            "alpha_constant_items": sum(1 for r in rs if num(r["alpha_min"]) == num(r["alpha_max"])),
            "real_items": sum(1 for r in rs if r["real_or_synthetic"] == "real"),
            "synthetic_items": sum(1 for r in rs if r["real_or_synthetic"] == "synthetic"),
        }

    per_set = {s: agg([r for r in rows if r["set"] == s]) for s in SETS}
    overall = agg(rows)
    rgba_losses = [{"id": r["id"], "set": r["set"], "group": r["group"], "width": int(r["width"]), "height": int(r["height"]),
                    "cand_bytes": int(r["rgba32_bytes"]), "qoi_bytes": int(r["qoi_rgba_bytes"]),
                    "diff_bytes": int(r["rgba_minus_qoi_bytes"]), "ratio": round(num(r["rgba_vs_qoi_ratio"]), 4)} for r in rows if r["rgba_vs_qoi_verdict"] == "cand_larger"]
    yuva_losses = [{"id": r["id"], "set": r["set"], "group": r["group"], "width": int(r["width"]), "height": int(r["height"]),
                    "cand_bytes": int(r["yuva_bytes"]), "qoy4_bytes": int(r["qoy4_bytes"]),
                    "diff_bytes": int(r["yuva_minus_qoy4_bytes"]), "ratio": round(num(r["yuva_vs_qoy4_ratio"]), 4)} for r in rows if r["yuva_vs_qoy_verdict"] == "cand_larger"]
    legacy = [r for r in rows if r["set"] == "legacy15"]
    r9 = [r for r in rows if r["set"] == "round9_holdout"]
    checks = {
        "rows_45": len(rows) == 45,
        "all_errors_empty": all(not r["errors"].strip() for r in rows),
        "all_roundtrips_exact": all(r["rgba32_roundtrip"] == "exact" and r["yuva_roundtrip"] == "exact" and r["qoi_roundtrip"] == "exact" and r["qoy_roundtrip"] == "exact" for r in rows),
        "all_qoi3_roundtrips_exact": all(r["qoi_rgb_roundtrip"] == "exact" for r in rows),
        "all_shas_64hex": all(len(r["rgba32_sha256"]) == 64 and len(r["qoi_rgba_sha256"]) == 64 and len(r["yuva_sha256"]) == 64 and len(r["qoy4_sha256"]) == 64 for r in rows),
        "legacy_qoi_matches_round5_tsv_15_15": all(r["qoi_legacy_match"] == "1" for r in legacy),
        "legacy_qoi_total_matches_round5": sum(int(r["qoi_rgba_bytes"]) for r in legacy) == LEGACY_REF_QOI,
        "legacy_qoy4_total_matches_qoy4_bench": sum(int(r["qoy4_bytes"]) for r in legacy) == LEGACY_REF_QOY4,
        "legacy_qoy3_total_matches_round5_baseline": sum(int(r["qoy3_bytes"]) for r in legacy) == LEGACY_REF_QOY3,
        "round9_qoi_total_matches_newdata": sum(int(r["qoi_rgba_bytes"]) for r in r9) == ROUND9_REF_QOI,
        "round9_qoy4_total_matches_newdata": sum(int(r["qoy4_bytes"]) for r in r9) == ROUND9_REF_QOY4,
        "yuva_a_plus_yuv_plus_overhead_matches_total": all(
            abs((float(r["cand_yuva_yuv_bpp"]) + float(r["cand_yuva_a_bpp"])) * int(r["pixels"]) / 8.0 + 32 - int(r["yuva_bytes"])) < 2.0 for r in rows),
    }
    if os.path.exists(NEWDATA_UPSTREAM):
        ref = list(csv.DictReader(open(NEWDATA_UPSTREAM, encoding="utf-8")))
        refmap = {(x["id"], x["layout"]): x for x in ref if x.get("layout") in ("rgba32", "yuva420p")}
        def sha_match(layout, bcol, scol):
            ok = True
            for r in r9:
                k = (r["id"], layout)
                if k not in refmap: ok = False; break
                x = refmap[k]
                if int(r[bcol]) != int(x["bytes"]) or r[scol] != x["stream_sha256"]: ok = False; break
            return ok and len([x for x in ref if x.get("layout") == layout]) == len(r9)
        checks["round9_qoi_per_item_bytes_sha_match_newdata"] = sha_match("rgba32", "qoi_rgba_bytes", "qoi_rgba_sha256")
        checks["round9_qoy4_per_item_bytes_sha_match_newdata"] = sha_match("yuva420p", "qoy4_bytes", "qoy4_sha256")
    summary = {
        "schema": "qoi-next-alpha9-summary-v1",
        "datasets": {s: {"label": SET_LABELS[s], **per_set[s]} for s in SETS},
        "overall": overall,
        "checks": checks,
        "verification_core": {"checks": core.get("checks"), "failures": core.get("failures")},
        "rgba32_losses": rgba_losses,
        "yuva420p_losses": yuva_losses,
        "reference_constants": {"round9_qoi_rgba_bytes": ROUND9_REF_QOI, "round9_qoy4_bytes": ROUND9_REF_QOY4,
                                  "legacy_qoi_rgba_bytes": LEGACY_REF_QOI, "legacy_qoy4_bytes": LEGACY_REF_QOY4, "legacy_qoy3_bytes": LEGACY_REF_QOY3},
    }
    with open(os.path.join(RES, "summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, ensure_ascii=False, indent=1)

    L = []
    A = L.append
    A("# alpha9 四通道实际码流对比 - 自动汇总")
    A("")
    A("由 summarize_alpha9.py 从 comparison.csv 生成；叙述见 ../REPORT.md。bpp = 8x完整流字节 / 像素数（含 32 B 固定头尾）。")
    A("")
    A("## 0. 交叉校验")
    A("")
    A("| 校验 | 结果 |")
    A("|---|---|")
    for k, v in checks.items():
        A("| %s | %s |" % (k, "PASS" if v else "**FAIL**"))
    A("| verification_core checks/failures | %s / %s |" % (core.get("checks"), core.get("failures")))
    A("")
    A("## 1. 数据集与真实/合成/alpha 变化")
    A("")
    A("| 数据集 | 项数 | 像素 | 真实/合成 | alpha 变化/常量 | A=0% | A=255% | 部分% |")
    A("|---|---:|---:|---|---:|---:|---:|---:|")
    for s in SETS:
        d = per_set[s]
        A("| %s | %d | %d | %d / %d | %d / %d | %.1f | %.1f | %.1f |" % (s, d["items"], d["pixels"], d["real_items"], d["synthetic_items"], d["alpha_varying_items"], d["alpha_constant_items"], d["alpha_zero_pct_weighted"], d["alpha_full_pct_weighted"], d["alpha_partial_pct_weighted"]))
    A("")
    A("## 2. 总字节 / 差 / 每流胜负（严格小于 = WIN）")
    A("")
    A("| 数据集 | RGBA32 候选 B | QOI RGBA B | 差 B | 比值 | W/E/L | YUVA 候选 B | QOY4 B | 差 B | 比值 | W/E/L |")
    A("|---|---:|---:|---:|---:|---|---:|---:|---:|---:|---|")
    for s in SETS + ["all_45"]:
        d = overall if s == "all_45" else per_set[s]
        A("| %s | %d | %d | %+d | %.4f | %d/%d/%d | %d | %d | %+d | %.4f | %d/%d/%d |" % (
            s, d["rgba32_bytes"], d["qoi_rgba_bytes"], d["rgba32_minus_qoi_bytes"], d["rgba32_vs_qoi_ratio"], d["rgba32_wins"], d["rgba32_equal"], d["rgba32_loses"],
            d["yuva_bytes"], d["qoy4_bytes"], d["yuva_minus_qoy4_bytes"], d["yuva_vs_qoy4_ratio"], d["yuva_wins"], d["yuva_equal"], d["yuva_loses"]))
    A("")
    A("## 3. alpha 增量（同一样本：QOI RGBA-QOI RGB-only；QOY4-QOY3；候选 YUVA 的 A 平面精确 payload bits）")
    A("")
    A("| 数据集 | QOI alpha Δ B (bpp) | QOY alpha Δ B (bpp) | 候选 YUVA A 平面 B (bpp) | 候选 YUVA YUV 部分 B (bpp) | 候选 A / QOY A |")
    A("|---|---:|---:|---:|---:|---:|")
    for s in SETS + ["all_45"]:
        d = overall if s == "all_45" else per_set[s]
        A("| %s | %d (%.4f) | %d (%.4f) | %.0f (%.4f) | %.0f (%.4f) | %.3f |" % (
            s, d["qoi_alpha_delta_bytes"], d["qoi_alpha_delta_bpp"], d["qoy_alpha_delta_bytes"], d["qoy_alpha_delta_bpp"],
            d["cand_yuva_a_bytes"], d["cand_yuva_a_bpp"], d["cand_yuva_yuv_bytes"], d["cand_yuva_yuv_bpp"],
            (d["cand_yuva_a_bytes"] / d["qoy_alpha_delta_bytes"]) if d["qoy_alpha_delta_bytes"] else 0))
    A("")
    A("## 4. 逐项 RGBA32（候选 vs QOI RGBA32；完整 SHA/往返/errors 见 comparison.csv）")
    A("")
    A("| id | set | WxH | alpha min..max | zero% | 候选 B | QOI B | ΔB | 比值 | 判定 | RT |")
    A("|---|---|---|---:|---:|---:|---:|---:|---:|---|---|")
    for r in rows:
        A("| %s | %s | %sx%s | %s..%s | %.1f | %s | %s | %+d | %.3f | %s | %s |" % (
            r["id"], r["set"], r["width"], r["height"], r["alpha_min"], r["alpha_max"], num(r["alpha_zero_pct"]),
            r["rgba32_bytes"], r["qoi_rgba_bytes"], int(r["rgba_minus_qoi_bytes"]), num(r["rgba_vs_qoi_ratio"]), r["rgba_vs_qoi_verdict"], r["rgba32_roundtrip"]))
    A("")
    A("## 5. 逐项 YUVA420P（候选 vs QOY4；A 平面 bpp 与 QOY alpha Δ）")
    A("")
    A("| id | set | WxH | zero% | 候选 B | QOY4 B | ΔB | 比值 | 判定 | 候选 A bpp | QOY alphaΔ B | YUV 候选 B | QOY3 B | RT |")
    A("|---|---|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---|")
    for r in rows:
        px = int(r["pixels"])
        A("| %s | %s | %sx%s | %.1f | %s | %s | %+d | %.3f | %s | %.4f | %s | %.0f | %s | %s |" % (
            r["id"], r["set"], r["width"], r["height"], num(r["alpha_zero_pct"]), r["yuva_bytes"], r["qoy4_bytes"],
            int(r["yuva_minus_qoy4_bytes"]), num(r["yuva_vs_qoy4_ratio"]), r["yuva_vs_qoy_verdict"],
            num(r["cand_yuva_a_bpp"]), r["qoy_alpha_delta_bytes"], num(r["cand_yuva_yuv_bpp"]) * px / 8.0, r["qoy3_bytes"], r["yuva_roundtrip"]))
    A("")
    A("## 6. 输给上游的流（硬约束未过）")
    A("")
    A("### RGBA32 候选 > QOI RGBA32（%d 条）" % len(rgba_losses))
    A("")
    A("| id | set | group | WxH | 候选 B | QOI B | ΔB | 比值 |")
    A("|---|---|---|---|---:|---:|---:|---:|")
    for x in rgba_losses:
        A("| %s | %s | %s | %dx%d | %d | %d | %+d | %.3f |" % (x["id"], x["set"], x["group"], x["width"], x["height"], x["cand_bytes"], x["qoi_bytes"], x["diff_bytes"], x["ratio"]))
    A("")
    A("### YUVA420P 候选 > QOY4（%d 条）" % len(yuva_losses))
    A("")
    A("| id | set | group | WxH | 候选 B | QOY4 B | ΔB | 比值 |")
    A("|---|---|---|---|---:|---:|---:|---:|")
    for x in yuva_losses:
        A("| %s | %s | %s | %dx%d | %d | %d | %+d | %.3f |" % (x["id"], x["set"], x["group"], x["width"], x["height"], x["cand_bytes"], x["qoy4_bytes"], x["diff_bytes"], x["ratio"]))
    A("")
    with open(os.path.join(RES, "summary.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(L))
    print("wrote summary.json + summary.md; checks:", {k: v for k, v in checks.items() if not v} or "all PASS")
    print("overall RGBA: %d vs %d (%+.2f%%, ratio %.4f) W/E/L=%d/%d/%d" % (
        overall["rgba32_bytes"], overall["qoi_rgba_bytes"], 100.0 * (overall["rgba32_vs_qoi_ratio"] - 1), overall["rgba32_vs_qoi_ratio"], overall["rgba32_wins"], overall["rgba32_equal"], overall["rgba32_loses"]))
    print("overall YUVA: %d vs %d (%+.2f%%, ratio %.4f) W/E/L=%d/%d/%d" % (
        overall["yuva_bytes"], overall["qoy4_bytes"], 100.0 * (overall["yuva_vs_qoy4_ratio"] - 1), overall["yuva_vs_qoy4_ratio"], overall["yuva_wins"], overall["yuva_equal"], overall["yuva_loses"]))


if __name__ == "__main__":
    main()
