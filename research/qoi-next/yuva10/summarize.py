#!/usr/bin/env python3
"""Summarize yuva10 (task-50) actual results and build failure analysis.

Inputs (all under research/qoi-next/yuva10/results unless noted):
  comparison.csv, plane_stats.csv, manifest.csv, totals.json,
  bin/qoi-next-research/review-rate9/alpha.csv (independent estimate / oracle)
Outputs:
  results/summary.csv, results/summary.json, results/summary.md,
  results/failure_analysis.csv, results/failure_analysis.md
The 11 failures (actual > QOY4) are all kept.
"""
import csv
import json
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "../../.."))
RES = os.path.join(HERE, "results")
BUILD = os.path.join(ROOT, "bin/qoi-next-research/build-yuva10")
sys.path.insert(0, HERE)
import yuva10_py  # noqa: E402


def main():
    with open(os.path.join(RES, "comparison.csv"), newline="", encoding="utf-8") as f:
        comp_list = list(csv.DictReader(f))
    comp = {r["id"]: r for r in comp_list}
    with open(os.path.join(RES, "manifest.csv"), newline="", encoding="utf-8") as f:
        manifest = {r["id"]: r for r in csv.DictReader(f)}
    with open(os.path.join(RES, "plane_stats.csv"), newline="", encoding="utf-8") as f:
        pstats = {}
        for r in csv.DictReader(f):
            pstats[(r["id"], r["plane"])] = r
    with open(os.path.join(ROOT, "bin/qoi-next-research/review-rate9/alpha.csv"), newline="", encoding="utf-8") as f:
        alpha = {r["item"]: r for r in csv.DictReader(f)}

    rows = []
    for c in comp_list:
        iid = c["id"]
        a = alpha[iid]
        v2 = int(c["v2_bytes"])
        qoy4 = int(c["qoy4_bytes"])
        qoy3 = int(c["qoy3_bytes"])
        old = int(c["oracle_yuva_old_bytes"])
        est = int(c["oracle_flags7_bytes"])
        yb, ub, vb, ab = [int(c["v2_%s_bits" % p]) for p in ("y", "u", "v", "a")]
        payload_bits = int(c["v2_payload_bits"])
        payload_bytes = int(c["v2_payload_bytes"])
        pad_bits = payload_bytes * 8 - payload_bits
        yuv_bits = yb + ub + vb
        yuv_cost = yuv_bits / 8.0
        a_cost = ab / 8.0
        qoy_marginal = qoy4 - qoy3
        yuv_excess = yuv_cost - qoy3
        a_excess = a_cost - qoy_marginal
        framing = v2 - qoy4 - yuv_excess - a_excess
        verdict = "win" if v2 < qoy4 else ("tie" if v2 == qoy4 else "loss")
        rows.append(dict(
            id=iid, set=c["set"], group=c["group"], category=c["category"],
            real_or_synthetic=c["real_or_synthetic"], width=int(c["width"]), height=int(c["height"]),
            actual_bytes=v2, qoy4_bytes=qoy4, qoy3_bytes=qoy3,
            delta_vs_qoy4=v2 - qoy4, verdict=verdict,
            old_yuva9_bytes=old, delta_vs_old_yuva9=v2 - old, le_old_yuva9=1 if v2 <= old else 0,
            review_flags7_estimate=est, actual_minus_estimate=v2 - est,
            v2_sha256=c["v2_sha256"], v2_roundtrip=c["v2_roundtrip"],
            qoy4_sha256=c["qoy4_sha256"], qoy3_sha256=c["qoy3_sha256"],
            qoy4_roundtrip=c["qoy4_roundtrip"],
            y_bits=yb, u_bits=ub, v_bits=vb, a_bits=ab, yuv_bits=yuv_bits,
            payload_bits=payload_bits, payload_bytes=payload_bytes, pad_bits=pad_bits,
            yuv_cost_bytes=round(yuv_cost, 3), a_cost_bytes=round(a_cost, 3),
            qoy4_minus_qoy3_bytes=qoy_marginal,
            yuv_excess_vs_qoy3_bytes=round(yuv_excess, 3),
            a_excess_vs_qoy_marginal_bytes=round(a_excess, 3),
            framing_plus_pad_bytes=round(framing, 3),
            a_share_pct=round(100.0 * ab / payload_bits, 3) if payload_bits else 0.0,
            y_share_pct=round(100.0 * yb / payload_bits, 3) if payload_bits else 0.0,
            u_share_pct=round(100.0 * ub / payload_bits, 3) if payload_bits else 0.0,
            v_share_pct=round(100.0 * vb / payload_bits, 3) if payload_bits else 0.0,
            oracle_match=int(c["oracle_match"]), stats_match=int(c["v2_stats_match"]),
        ))

    summary_fields = list(rows[0].keys())
    with open(os.path.join(RES, "summary.csv"), "w", newline="", encoding="utf-8") as f:
        wr = csv.DictWriter(f, fieldnames=summary_fields)
        wr.writeheader()
        for r in rows:
            wr.writerow(r)

    def agg(sel):
        rs = [r for r in rows if sel(r)]
        return dict(items=len(rs), wins=sum(1 for r in rs if r["verdict"] == "win"),
                    ties=sum(1 for r in rs if r["verdict"] == "tie"),
                    losses=sum(1 for r in rs if r["verdict"] == "loss"),
                    actual_bytes=sum(r["actual_bytes"] for r in rs),
                    qoy4_bytes=sum(r["qoy4_bytes"] for r in rs),
                    qoy3_bytes=sum(r["qoy3_bytes"] for r in rs),
                    old_yuva9_bytes=sum(r["old_yuva9_bytes"] for r in rs),
                    review_flags7_estimate=sum(r["review_flags7_estimate"] for r in rs),
                    delta_vs_qoy4=sum(r["delta_vs_qoy4"] for r in rs),
                    le_old_yuva9=sum(r["le_old_yuva9"] for r in rs),
                    a_bits=sum(r["a_bits"] for r in rs),
                    y_bits=sum(r["y_bits"] for r in rs),
                    u_bits=sum(r["u_bits"] for r in rs),
                    v_bits=sum(r["v_bits"] for r in rs),
                    payload_bits=sum(r["payload_bits"] for r in rs))
    groups = {
        "all45": agg(lambda r: True),
        "legacy15": agg(lambda r: r["set"] == "legacy15"),
        "round8_alpha": agg(lambda r: r["set"] == "round8_alpha"),
        "round9_holdout_new27": agg(lambda r: r["set"] == "round9_holdout"),
        "r9a25": next(dict(actual_bytes=r["actual_bytes"], qoy4_bytes=r["qoy4_bytes"], old_yuva9_bytes=r["old_yuva9_bytes"],
                           review_flags7_estimate=r["review_flags7_estimate"], verdict=r["verdict"])
                      for r in rows if r["id"] == "r9a25"),
    }
    assert groups["all45"]["items"] == 45
    assert groups["all45"]["actual_bytes"] == 14344293
    assert groups["all45"]["qoy4_bytes"] == 19733097
    assert groups["all45"]["old_yuva9_bytes"] == 14958975
    assert groups["all45"]["wins"] == 34 and groups["all45"]["losses"] == 11 and groups["all45"]["ties"] == 0
    assert groups["round9_holdout_new27"]["wins"] == 23 and groups["round9_holdout_new27"]["items"] == 27
    assert groups["all45"]["le_old_yuva9"] == 45
    assert all(r["actual_minus_estimate"] == 0 and r["oracle_match"] == 1 for r in rows)
    assert all(r["v2_roundtrip"] == "exact" and r["stats_match"] == 1 for r in rows)
    assert all(r["qoy4_roundtrip"] == "exact" for r in rows)
    assert all(abs(r["framing_plus_pad_bytes"] - (32 + r["pad_bits"] / 8.0)) < 1e-6 for r in rows)

    failures = [r for r in rows if r["verdict"] == "loss"]
    assert len(failures) == 11
    fail_rows = []
    for r in failures:
        iid = r["id"]
        m = manifest[iid]
        w, h = r["width"], r["height"]
        cw, ch = (w + 1) // 2, (h + 1) // 2
        ys, cs = w * h, cw * ch
        raw_path = os.path.join(ROOT, m["raw_relpath"])
        raw = open(raw_path, "rb").read()
        Y = raw[:ys]
        U = raw[ys:ys + cs]
        V = raw[ys + cs:ys + 2 * cs]
        A = raw[ys + 2 * cs:]
        assert len(A) == ys
        nA = len(A)
        a_zero = 100.0 * A.count(0) / nA
        a_full = 100.0 * A.count(255) / nA
        a_part = 100.0 - a_zero - a_full
        u_eq_v_bytes = sum(1 for x, y in zip(U, V) if x == y)
        u_eq_v_rows = sum(1 for yy in range(ch) if U[yy * cw:(yy + 1) * cw] == V[yy * cw:(yy + 1) * cw])
        y_eq_a_rows = sum(1 for yy in range(h) if Y[yy * w:(yy + 1) * w] == A[yy * w:(yy + 1) * w])
        u128 = 100.0 * U.count(128) / len(U)
        v128 = 100.0 * V.count(128) / len(V)
        stream = open(os.path.join(BUILD, "streams", m["stream_relpath"]), "rb").read()
        dec = yuva10_py.decode(stream, collect_blocks=True)
        bits_cls = {"all0": 0.0, "all255": 0.0, "mixed": 0.0}
        cnt_cls = {"all0": 0, "all255": 0, "mixed": 0}
        for (yy, x, n, kind, cost) in dec["blocks"][0]:
            seg = A[yy * w + x:yy * w + x + n]
            if all(v == 0 for v in seg):
                cls = "all0"
            elif all(v == 255 for v in seg):
                cls = "all255"
            else:
                cls = "mixed"
            bits_cls[cls] += cost
            cnt_cls[cls] += 1
        rowflags_y = int(pstats[(iid, "Y")]["row_flags"])
        total_attr = sum(bits_cls.values()) + rowflags_y
        assert abs(total_attr - r["y_bits"]) < 1e-6, (iid, total_attr, r["y_bits"])
        a_old_bits = int(alpha[iid]["a_old_bits"])
        a_flags7_bits = int(alpha[iid]["a_flags7_bits"])
        all_rows_copied = all(int(pstats[(iid, p)]["row_copied_rows"]) == int(pstats[(iid, p)]["row_flags"]) for p in ("Y", "U", "V", "A"))
        if all_rows_copied:
            cls_main = "constant-plane/row-flag overhead"
        elif r["a_excess_vs_qoy_marginal_bytes"] > r["yuv_excess_vs_qoy3_bytes"]:
            cls_main = "A-dominant"
        else:
            cls_main = "YUV-dominant"
        rowcopy = [int(pstats[(iid, p)]["row_copied_rows"]) for p in ("Y", "U", "V", "A")]
        rowflags = [int(pstats[(iid, p)]["row_flags"]) for p in ("Y", "U", "V", "A")]
        fail = dict(
            id=iid, set=r["set"], width=w, height=h,
            actual_bytes=r["actual_bytes"], qoy4_bytes=r["qoy4_bytes"], qoy3_bytes=r["qoy3_bytes"],
            delta_vs_qoy4=r["delta_vs_qoy4"],
            y_bits=r["y_bits"], u_bits=r["u_bits"], v_bits=r["v_bits"], a_bits=r["a_bits"],
            yuv_bits=r["yuv_bits"], yuv_cost_bytes=r["yuv_cost_bytes"], a_cost_bytes=r["a_cost_bytes"],
            qoy4_minus_qoy3_bytes=r["qoy4_minus_qoy3_bytes"],
            yuv_excess_vs_qoy3_bytes=r["yuv_excess_vs_qoy3_bytes"],
            a_excess_vs_qoy_marginal_bytes=r["a_excess_vs_qoy_marginal_bytes"],
            framing_plus_pad_bytes=r["framing_plus_pad_bytes"], pad_bits=r["pad_bits"],
            old_yuva9_bytes=r["old_yuva9_bytes"], delta_vs_old_yuva9=r["delta_vs_old_yuva9"],
            a_old_bits_v1=a_old_bits, a_v2_bits=a_flags7_bits,
            a_bits_saved_v1_to_v2=a_old_bits - a_flags7_bits,
            y_share_pct=r["y_share_pct"], u_share_pct=r["u_share_pct"], v_share_pct=r["v_share_pct"], a_share_pct=r["a_share_pct"],
            alpha_zero_pct=round(a_zero, 3), alpha_full_pct=round(a_full, 3), alpha_partial_pct=round(a_part, 3),
            u_eq_v_byte_pct=round(100.0 * u_eq_v_bytes / len(U), 3),
            u_eq_v_rows=u_eq_v_rows, u_eq_v_rows_total=ch,
            u_eq_v_whole_plane=1 if U == V else 0,
            u128_pct=round(u128, 3), v128_pct=round(v128, 3),
            y_eq_a_rows=y_eq_a_rows, y_eq_a_rows_total=h,
            rowcopy_y=rowcopy[0], rowcopy_u=rowcopy[1], rowcopy_v=rowcopy[2], rowcopy_a=rowcopy[3],
            rowflags_y=rowflags[0], rowflags_u=rowflags[1], rowflags_v=rowflags[2], rowflags_a=rowflags[3],
            y_blocks_all0=cnt_cls["all0"], y_blocks_all255=cnt_cls["all255"], y_blocks_mixed=cnt_cls["mixed"],
            y_block_bits_all0=round(bits_cls["all0"], 3), y_block_bits_all255=round(bits_cls["all255"], 3),
            y_block_bits_mixed=round(bits_cls["mixed"], 3), y_rowflag_bits=rowflags_y,
            y_bits_all0_share_pct=round(100.0 * bits_cls["all0"] / r["y_bits"], 3),
            y_bits_all255_share_pct=round(100.0 * bits_cls["all255"] / r["y_bits"], 3),
            y_bits_mixed_share_pct=round(100.0 * bits_cls["mixed"] / r["y_bits"], 3),
            main_class=cls_main,
        )
        fail_rows.append(fail)

    with open(os.path.join(RES, "failure_analysis.csv"), "w", newline="", encoding="utf-8") as f:
        wr = csv.DictWriter(f, fieldnames=list(fail_rows[0].keys()))
        wr.writeheader()
        for fr in fail_rows:
            wr.writerow(fr)

    # ---- failure_analysis.md ----
    fl = []
    fl.append("# YUVA10（QNA9 v2）11 个失败项分解")
    fl.append("")
    fl.append("失败项定义：候选 v2 实际完整流字节 > 上游 QOY4 实际完整流字节（含各自头尾）。11 项全部保留，未换样本、未改基线。下表所有 bits/字节均为 **实际码流** 统计；QOY4/QOY3 为未改上游参考实现实际生成。")
    fl.append("")
    fl.append("## 口径")
    fl.append("")
    fl.append("- YUV 成本 = Y+U+V 三个平面的精确 payload bits / 8（小数 B）；A 成本 = A 平面的精确 payload bits / 8。四平面共用 flags7 平面语法，A 为全分辨率直通。")
    fl.append("- QOY4−QOY3 是同一上游实现下有无 alpha 通道的 **边际字节差**，含联合编码与各容器头尾/块结构影响，不能直接等同于纯 A 平面成本；这里只作诊断列。")
    fl.append("- 恒等式：Δ(实际−QOY4) = (YUV成本 − QOY3) + (A成本 − (QOY4−QOY3)) + (32 + pad/8)。最后一项是 v2 固定 32 B 头尾与末字节补零。")
    fl.append("- A 划分：A=0 / A=255 / 其余（含半透明）。Y 块归因（独立 Python 解码器逐块）：按同位置 16 个 A 样本把 Y 块分成全 0 / 全 255 / 混合；RUN 记号位均摊到覆盖块，行 COPY 位单列，故三列份额 + 行标志份额 = 100%。份额以 Y 平面全部 bits（含行标志）为分母。")
    fl.append("")
    fl.append("## 1. 成本分解（B；bits 来自实际候选码流）")
    fl.append("")
    fl.append("| 项 | 类别 | Δ vs QOY4 | Y bits | U bits | V bits | A bits | YUV成本 | QOY3 | YUV−QOY3 | A成本 | QOY4−QOY3 边际 | A−边际 | 32+pad |")
    fl.append("|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for fr in fail_rows:
        fl.append("| %s | %s | %d | %d | %d | %d | %d | %.3f | %d | %.3f | %.3f | %d | %.3f | %.3f |" % (
            fr["id"], fr["main_class"], fr["delta_vs_qoy4"], fr["y_bits"], fr["u_bits"], fr["v_bits"], fr["a_bits"],
            fr["yuv_cost_bytes"], fr["qoy3_bytes"], fr["yuv_excess_vs_qoy3_bytes"], fr["a_cost_bytes"],
            fr["qoy4_minus_qoy3_bytes"], fr["a_excess_vs_qoy_marginal_bytes"], fr["framing_plus_pad_bytes"]))
    fl.append("")
    fl.append("## 2. 跨平面重复 / 逐块归因")
    fl.append("")
    fl.append("| 项 | A=0% | A=255% | A=部分% | U==V 字节% | U==V 行数 | U128% | V128% | Y==A 行数 | 行COPY Y/U/V/A | Y bits 全透明% | Y bits 全不透明% | Y bits 混合% | Y 行标志 bits |")
    fl.append("|---|---:|---:|---:|---:|---|---:|---:|---|---|---:|---:|---:|---:|")
    for fr in fail_rows:
        fl.append("| %s | %.2f | %.2f | %.2f | %.2f | %d/%d | %.2f | %.2f | %d/%d | %d/%d/%d/%d | %.2f | %.2f | %.2f | %d |" % (
            fr["id"], fr["alpha_zero_pct"], fr["alpha_full_pct"], fr["alpha_partial_pct"],
            fr["u_eq_v_byte_pct"], fr["u_eq_v_rows"], fr["u_eq_v_rows_total"], fr["u128_pct"], fr["v128_pct"],
            fr["y_eq_a_rows"], fr["y_eq_a_rows_total"],
            fr["rowcopy_y"], fr["rowcopy_u"], fr["rowcopy_v"], fr["rowcopy_a"],
            fr["y_bits_all0_share_pct"], fr["y_bits_all255_share_pct"], fr["y_bits_mixed_share_pct"], fr["y_rowflag_bits"]))
    fl.append("")
    fl.append("补充：Y/A 整行相等均为 0 的情形见上表；U/V 整平面完全相同仅 r9a13（100% 字节、128/128 行、全部 128 中性色）。")
    fl.append("")
    fl.append("## 3. 逐项读法")
    fl.append("")
    notes = {
        "real_icon_answer": "A 主导：A 精确成本 1996.375 B 比 QOY 边际 1740 B 多 256.375 B；YUV 反而比 QOY3 少 111.875 B。虽然 77.2% A=0，但 Y 的 bits 只有 8.15% 落在全透明块；91.17% 花在混合/边缘块，说明隐藏 RGB 不是主要成本。U==V 字节相等 14.84% 但无整行相同。A 从 v1 31515 bits 降到 15971 bits。",
        "real_icon_ignore": "A 主导且 YUV 也略贵：A 多 415.125 B，YUV 比 QOY3 多 288.875 B，加 32 B 头尾余量成 736。透明区 78.6%，Y 仅 8.33% bits 在全透明块，91.16% 在混合块；U/V 中性 128 各 11.63%，无整行重复。A 从 v1 28700 bits 降到 18153 bits。",
        "real_icon_ribbon": "双项为正且 A 更大：A 多 1894.5 B，YUV 比 QOY3 多 1637.125 B。A=0 72.9%、A=255 24.66%；Y 全透明块占 18.15% bits、全不透明块 4.65%、混合 76.78%。U==V 字节 24.05% 但没有整行相同；U/V 128 比例 24.05%/24.83%。行 COPY：17/7/9/17。",
        "real_icon_family": "YUV 主导：YUV 14332.25 B 比 QOY3 10182 B 多 4150.25 B，A 只多 2137.125 B。U/V 完全无 128 中性（0%）、U==V 字节 0%，没有可利用的色度重复；Y 块 bits 13.59% 全透明、2.23% 全不透明、83.77% 混合。行 COPY 32/15/16/31。",
        "syn_icon_antialiased": "YUV 主导：YUV 30702.5 B 比 QOY3 21269 B 多 9433.5 B；A 反而比 QOY 边际少 3509 B。Y 的 bits 69.44% 在全不透明块、8.09% 在全透明块、22.13% 混合；U/V 128 比例仅 7.0%/7.47%，U==V 零整行。行 COPY 123/60/60/316。不是 A 的错，主要是已有 YUV 三平面在 flags7 下比 QOY3 差。",
        "syn_flat_transparent": "常量平面/行标志主导：四平面所有非首行都是 COPY_ROW（行COPY 255/127/127/255），行标志共 764 bits=95.5 B，占 payload 909 bits 的 84%；剩余为首行块 44/44/44/13 bits（Y=47/U=132/V=126/A=0 四常量平面）。QOY3=32 B、QOY4=34 B 对常量平面有更紧的专门处理；flags7 逐行标志的开销无法仅靠平面语法消除。v2 仍比旧 v1 168 B 小（146 B）。",
        "syn_flat_semitransparent": "同类常量平面开销：行标志 764 bits=95.5 B，首行块 44/44/44/44 bits（Y=81/U=149/V=111/A=128 常量）；payload 909 bits=113.625 B→总 146+4=150 B。A=128 为半透明常量，QOY 边际仅 2 B 而 v2 A 成本 37.375 B；主要仍是行标志而非 A 内容。",
        "r9a05": "YUV 主导、A 略优：30×30 小图 YUV 366.75 B vs QOY3 306 B（+60.75），A 252.625 B 比边际 292 B 少 39.375；+32.625 补齐得 54。U/V 128 比例 88%/88%，U==V 字节 89.33%、7/15 整行相等，Y 块 bits 96.26% 在混合块（全透明仅 2.15%）。小宽度 30 的 U/V 仅 15 宽，短尾与行标志开销重；色度高度中性且 U≈V，但 flags7 的块语法没有跨平面引用。",
        "r9a09": "YUV 主导、A 略优：YUV 442.75 B vs QOY3 405 B（+37.75），A 276.75 B 比边际 321 B 少 44.25；加 32.5 补零=26。U/V 128 比例 80%/80.44%，U==V 字节 81.33%、5/15 行相等；Y 全透明块 bits 仅 3.11%，混合 95.55%。",
        "r9a10": "YUV 主导、A 略优：YUV 508.75 B vs QOY3 487 B（+21.75），A 250.625 B 比边际 285 B 少 34.375；加 32.625=20。U/V 128 比例 72.89%/76.44%，U==V 字节 75.11%、4/15 行相等；Y 全透明块仅 1.34% bits、混合 97.56%。",
        "r9a13": "A 主导：A 5975.125 B 比 QOY 边际 4261 B 多 1714.125 B；YUV 3303 B 比 QOY3 4514 B 少 1211 B；+32.875=536。A=0 82.1% 但 A 平面自身仍占 payload 64.4%；v1 A 92185 bits→v2 47801 bits。另见跨平面重复：U、V 每字节都等于 128 且整平面 U==V（128/128 行），两平面各 171 bits（127 行标志 + 44 bits 首行）；若允许平面引用最多省 ~21.4 B，远小于 A 差距。Y 块 bits 31.49% 全透明、3.16% 全不透明、64.37% 混合。",
    }
    for fr in fail_rows:
        fl.append("- **%s**：%s" % (fr["id"], notes[fr["id"]]))
    fl.append("")
    fl.append("## 4. 归组结论（仅基于这 11 项实际值）")
    fl.append("")
    fl.append("- **A 精确成本高于 QOY 边际差**：real_icon_answer、ignore、ribbon、r9a13（以及 family 虽 YUV 更大 A 也为正）。A 平面仍是最大单项差距来源的部分样本：r9a13 A 占 64.4% payload、answer A 1996 B vs QOY4 4712 B。")
    fl.append("- **YUV 三平面已比 QOY3 大**：family（+4150.25 B）、syn_icon_antialiased（+9433.5 B）、ribbon（+1637.125 B）、ignore（+288.875 B）以及三个 30×30 精灵（+60.75/+37.75/+21.75 B）。syn_icon_antialiased 与三个小精灵的 A 反而比 QOY 边际小，说明继续压 alpha 语法对这些样本无用；方向应是 YUV 平面成本（尤其短尾、UP 选择与小块/行标志）或跨平面重复。")
    fl.append("- **跨平面重复**：r9a13 的 U/V 整平面相同且全 128 最明显（但仅约 21 B 可省）；r9a05/09/10 的 U/V 高度中性（128 占 73–88%）且 U≈V（字节 75–89%、4–7/15 行相等），Y 块 bits 95%+ 在混合 alpha 块；family 无 U/V 中性重复。所有 11 项的 Y==A 整行相等为 0。U/V 重复远不足以单独抵消上述差距。")
    fl.append("- **常量/纯色平面 256×256**：transparent 146 B、semitransparent 150 B，主要开销是 764 bits 行 COPY 标志（95.5 B）+ 首行块（145 bits）。QOY4 仅 34 B；flags7 平面语法本身无法在 33 B 内表示（仅四平面非首行标志就 764 bits），需要容器层常量平面/紧凑头尾的新码（交由 container10/QNC2 方向，不在 v2 内）。")
    fl.append("")
    with open(os.path.join(RES, "failure_analysis.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(fl) + "\n")

    out = dict(
        schema="qoi-next-yuva10-summary-v1",
        format="QNA9 v2 (YUVA10): magic QNA9, version 2, layout 1, flags 0x07, 20 B header + 12 B tail",
        groups=groups,
        failures=[fr["id"] for fr in fail_rows],
        losses_total_bytes=sum(r["actual_bytes"] for r in failures),
        loss_gap_total_bytes=sum(r["delta_vs_qoy4"] for r in failures),
        win_gap_total_bytes=sum(r["delta_vs_qoy4"] for r in rows if r["verdict"] == "win"),
        all_estimates_exact=all(r["actual_minus_estimate"] == 0 for r in rows),
        all_le_old_yuva9=all(r["le_old_yuva9"] == 1 for r in rows),
    )
    with open(os.path.join(RES, "summary.json"), "w", encoding="utf-8") as f:
        json.dump(out, f, ensure_ascii=False, indent=2)
        f.write("\n")

    g = groups
    lines = []
    lines.append("# YUVA10（QNA9 v2）45 项实际结果汇总")
    lines.append("")
    lines.append("数据来源：[summary.csv](summary.csv)、[comparison.csv](comparison.csv)、[plane_stats.csv](plane_stats.csv)、[failure_analysis.csv](failure_analysis.csv)。所有字节均为实际编码/实际上游完整流字节（含头尾），非估算。")
    lines.append("")
    lines.append("| 集合 | 项数 | 胜/平/负 | 实际 v2 总字节 | QOY4 实际 | 旧 YUVA9 实际 | review flags7 估算 | v2−估算 | v2≤旧YUVA9 |")
    lines.append("|---|---:|---|---:|---:|---:|---:|---:|---:|")
    for key, label in [("legacy15", "legacy15（旧15）"), ("round8_alpha", "round8_alpha（3）"), ("round9_holdout_new27", "round9_holdout（新27）"), ("all45", "全部45")]:
        x = g[key]
        lines.append("| %s | %d | %d/%d/%d | %d | %d | %d | %d | %d | %d/%d |" % (
            label, x["items"], x["wins"], x["ties"], x["losses"], x["actual_bytes"], x["qoy4_bytes"], x["old_yuva9_bytes"],
            x["review_flags7_estimate"], x["actual_bytes"] - x["review_flags7_estimate"], x["le_old_yuva9"], x["items"]))
    lines.append("")
    r925 = g["r9a25"]
    lines.append("- r9a25：实际 **%d B**，QOY4 **%d B**，旧 YUVA9 **%d B**，review 估算 %d B，判定 %s。" % (
        r925["actual_bytes"], r925["qoy4_bytes"], r925["old_yuva9_bytes"], r925["review_flags7_estimate"], r925["verdict"]))
    lines.append("- 45/45 项实际字节等于 review-rate9 的 yuva_flags7 估算（逐项 actual_minus_estimate=0），并与旧 YUVA9 实际逐项比较 45/45 不大于；新 27 项 23 胜 4 负。")
    lines.append("- 11 个失败项保留在 [failure_analysis.csv](failure_analysis.csv) / [failure_analysis.md](failure_analysis.md)，未删除或替换样本。")
    lines.append("")
    lines.append("## 11 个失败项（actual − QOY4，B）")
    lines.append("")
    lines.append("| 项 | Δ vs QOY4 | 分类 | YUV−QOY3 | A−(QOY4−QOY3) | 32+pad | A=0% | U==V 字节% | Y 块 bits 全透明/全不透明/混合 |")
    lines.append("|---|---:|---|---:|---:|---:|---:|---:|---|")
    for fr in fail_rows:
        lines.append("| %s | %d | %s | %.3f | %.3f | %.3f | %.2f%% | %.2f%% | %.1f / %.1f / %.1f%% |" % (
            fr["id"], fr["delta_vs_qoy4"], fr["main_class"], fr["yuv_excess_vs_qoy3_bytes"],
            fr["a_excess_vs_qoy_marginal_bytes"], fr["framing_plus_pad_bytes"], fr["alpha_zero_pct"],
            fr["u_eq_v_byte_pct"], fr["y_bits_all0_share_pct"], fr["y_bits_all255_share_pct"], fr["y_bits_mixed_share_pct"]))
    lines.append("")
    lines.append("说明：YUV−QOY3 = (Y+U+V) bits/8 − QOY3实际字节；A−(QOY4−QOY3) = A平面精确bits/8 − QOY4与QOY3实际字节差，后者含联合编码的边际影响，只作诊断不能当成纯 A 成本。两者之和加 32+pad/8 恰好等于 Δ vs QOY4。")
    with open(os.path.join(RES, "summary.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")

    print("[summary] rows=%d failures=%d total_v2=%d wins=%d losses=%d" % (
        len(rows), len(fail_rows), groups["all45"]["actual_bytes"], groups["all45"]["wins"], groups["all45"]["losses"]))
    for fr in fail_rows:
        print("  %-24s gap=%4d cls=%-32s YUV-Q3=%9.3f A-qmarg=%9.3f frame=%6.3f" % (
            fr["id"], fr["delta_vs_qoy4"], fr["main_class"], fr["yuv_excess_vs_qoy3_bytes"],
            fr["a_excess_vs_qoy_marginal_bytes"], fr["framing_plus_pad_bytes"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
