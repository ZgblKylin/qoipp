#!/usr/bin/env python3
"""Generate the Markdown tables used by research/qoi-next/bench/REPORT.md from
results/core.csv and results/mt.csv.  All numbers are read from those files."""
import argparse
import csv
import math
import statistics
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]          # research/qoi-next/bench
TAB = ROOT / "tables"
CONTENT_ORDER = {"photo": 0, "ui": 1, "gradient": 2, "noise": 3, "alpha": 4,
                 "win_img0": 5, "win_img28": 6, "win_img50": 7}
LAYOUT_ORDER = {"rgb24": 0, "rgba32": 1, "i420": 2, "nv12": 3, "yuva420p": 4}

NUM_CORE = ["width", "height", "pixels", "input_bytes", "encoded_bytes", "bps",
            "enc_median_ns", "enc_mpps", "enc_p5_ns", "enc_p95_ns",
            "enc_hw_cycles_per_byte", "enc_tsc_cycles_per_byte",
            "enc_instr_per_byte", "enc_branch_misses_per_byte", "enc_verified_samples",
            "dec_median_ns", "dec_mpps", "dec_p5_ns", "dec_p95_ns",
            "dec_hw_cycles_per_byte", "dec_tsc_cycles_per_byte",
            "dec_instr_per_byte", "dec_branch_misses_per_byte", "dec_verified_samples"]
NUM_MT = ["slice_rows", "slice_count", "threads", "encoded_bytes", "bps",
          "median_ns", "mpps", "tsc_cycles_per_byte", "verified_samples"]

CORE = []
MT = []
BY = {}
MT_BY = {}


def load(core_path, mt_path):
    global CORE, MT, BY, MT_BY
    with open(core_path, newline="", encoding="utf-8") as f:
        CORE = list(csv.DictReader(f))
    for r in CORE:
        for c in NUM_CORE:
            r[c] = float(r[c])
    BY = {(r["scenario"], r["op"]): r for r in CORE}
    MT = []
    if Path(mt_path).exists():
        with open(mt_path, newline="", encoding="utf-8") as f:
            MT = list(csv.DictReader(f))
        for r in MT:
            for c in NUM_MT:
                r[c] = float(r[c])
    MT_BY = {(r["scenario"], int(r["slice_rows"]), int(r["threads"])): r for r in MT}


def key(r):
    return (r["family"] != "gen", CONTENT_ORDER.get(r["content"], 99),
            LAYOUT_ORDER.get(r["layout"], 99))


def scenario_ids(pred=lambda r: True):
    seen = {}
    for r in CORE:
        if pred(r):
            seen[r["scenario"]] = r
    return [s for s in sorted(seen, key=lambda x: key(seen[x]))]


def short(s):
    return s.split("/", 1)[1] if "/" in s else s


def fmt(v, nd=2):
    if v is None:
        return "-"
    if isinstance(v, float) and (math.isnan(v) or math.isinf(v)):
        return "-"
    return f"{v:.{nd}f}"


def bps(s, op):
    r = BY.get((s, op))
    return r["bps"] if r else None


def getv(s, op, col):
    r = BY.get((s, op))
    return r[col] if r else None


def write_table(name, header, rows, aligns=None):
    if aligns is None:
        aligns = ["---"] + ["---:"] * (len(header) - 1)
    text = "| " + " | ".join(header) + " |\n"
    text += "| " + " | ".join(aligns) + " |\n"
    for row in rows:
        text += "| " + " | ".join(row) + " |\n"
    TAB.mkdir(parents=True, exist_ok=True)
    (TAB / name).write_text(text, encoding="utf-8")
    print("wrote", (TAB / name).name, f"({len(rows)} rows)")


# ---------------------------------------------------------------------------
# Baselines
# ---------------------------------------------------------------------------
def table_baseline_gen_rgb():
    ids = scenario_ids(lambda r: r["family"] == "gen" and r["layout"] in ("rgb24", "rgba32"))
    header = ["场景", "memcpy 解 MP/s", "qoipp bpp", "qoipp 编 MP/s", "qoipp 解 MP/s",
              "LZ4 bpp", "LZ4 编 MP/s", "LZ4 解 MP/s", "原型 bpp", "原型 编 MP/s",
              "原型 解 MP/s", "原型 编 cycles/B", "原型 解 cycles/B"]
    rows = []
    for s in ids:
        rows.append([short(s), fmt(getv(s, "memcpy", "dec_mpps"), 0),
                     fmt(bps(s, "qoipp"), 3), fmt(getv(s, "qoipp", "enc_mpps"), 1),
                     fmt(getv(s, "qoipp", "dec_mpps"), 1), fmt(bps(s, "LZ4"), 3),
                     fmt(getv(s, "LZ4", "enc_mpps"), 1), fmt(getv(s, "LZ4", "dec_mpps"), 1),
                     fmt(bps(s, "proto-default"), 3),
                     fmt(getv(s, "proto-default", "enc_mpps"), 1),
                     fmt(getv(s, "proto-default", "dec_mpps"), 1),
                     fmt(getv(s, "proto-default", "enc_hw_cycles_per_byte"), 2),
                     fmt(getv(s, "proto-default", "dec_hw_cycles_per_byte"), 2)])
    write_table("baseline_gen_rgb.md", header, rows)


def table_baseline_gen_yuv():
    ids = scenario_ids(lambda r: r["family"] == "gen" and r["layout"] in ("i420", "nv12", "yuva420p"))
    header = ["场景", "memcpy 解 MP/s", "qoypp bpp", "qoypp 编 MP/s", "qoypp 解 MP/s",
              "LZ4 bpp", "LZ4 编 MP/s", "LZ4 解 MP/s", "原型 bpp", "原型 编 MP/s",
              "原型 解 MP/s", "原型 编 cycles/B", "原型 解 cycles/B"]
    rows = []
    for s in ids:
        rows.append([short(s), fmt(getv(s, "memcpy", "dec_mpps"), 0),
                     fmt(bps(s, "qoypp"), 3), fmt(getv(s, "qoypp", "enc_mpps"), 1),
                     fmt(getv(s, "qoypp", "dec_mpps"), 1), fmt(bps(s, "LZ4"), 3),
                     fmt(getv(s, "LZ4", "enc_mpps"), 1), fmt(getv(s, "LZ4", "dec_mpps"), 1),
                     fmt(bps(s, "proto-default"), 3),
                     fmt(getv(s, "proto-default", "enc_mpps"), 1),
                     fmt(getv(s, "proto-default", "dec_mpps"), 1),
                     fmt(getv(s, "proto-default", "enc_hw_cycles_per_byte"), 2),
                     fmt(getv(s, "proto-default", "dec_hw_cycles_per_byte"), 2)])
    write_table("baseline_gen_yuv.md", header, rows)


def table_baseline_real():
    ids = scenario_ids(lambda r: r["family"] == "real")
    header = ["场景", "memcpy 解 MP/s", "qoipp/qoypp bpp", "编 MP/s", "解 MP/s",
              "LZ4 bpp", "LZ4 编 MP/s", "LZ4 解 MP/s", "原型 bpp", "原型 编 MP/s",
              "原型 解 MP/s"]
    rows = []
    for s in ids:
        lay = BY[(s, "memcpy")]["layout"]
        native = "qoipp" if lay in ("rgb24", "rgba32") else "qoypp"
        rows.append([short(s), fmt(getv(s, "memcpy", "dec_mpps"), 0),
                     fmt(bps(s, native), 3), fmt(getv(s, native, "enc_mpps"), 1),
                     fmt(getv(s, native, "dec_mpps"), 1), fmt(bps(s, "LZ4"), 3),
                     fmt(getv(s, "LZ4", "enc_mpps"), 1), fmt(getv(s, "LZ4", "dec_mpps"), 1),
                     fmt(bps(s, "proto-default"), 3),
                     fmt(getv(s, "proto-default", "enc_mpps"), 1),
                     fmt(getv(s, "proto-default", "dec_mpps"), 1)])
    write_table("baseline_real.md", header, rows)


# ---------------------------------------------------------------------------
# Aggregate ablation summary (generated scenarios only)
# ---------------------------------------------------------------------------
VARIANT_LABELS = [
    ("proto-diff4", "去掉 DIFF2（仅 DIFF4）"),
    ("proto-dict-none", "字典 none"),
    ("proto-dict-fifo", "字典 FIFO"),
    ("proto-dict-none-diff4", "none + 仅 DIFF4"),
    ("proto-dict-fifo-diff4", "FIFO + 仅 DIFF4"),
    ("proto-rgb-transform", "RGB 变换（仅 RGB 场景）"),
    ("proto-rawskip-1", "RAW 跳步阈值 1"),
    ("proto-rawskip-2", "RAW 跳步阈值 2"),
    ("proto-rawskip-4", "RAW 跳步阈值 4"),
    ("proto-rawskip-8", "RAW 跳步阈值 8"),
    ("proto-longmatch", "长匹配"),
    ("proto-tag16", "Tag 分组 16"),
    ("proto-tag32", "Tag 分组 32"),
    ("proto-slice8", "Slice 8 行（整图解码）"),
    ("proto-slice16", "Slice 16 行（整图解码）"),
    ("proto-slice32", "Slice 32 行（整图解码）"),
    ("proto-slice8-seq", "Slice 8 行（逐片调用）"),
    ("proto-slice16-seq", "Slice 16 行（逐片调用）"),
    ("proto-slice32-seq", "Slice 32 行（逐片调用）"),
    ("proto-swar", "SWAR 解码"),
    ("proto-pred-up", "4:2:0 UP"),
    ("proto-pred-up-left", "4:2:0 UP_LEFT"),
    ("proto-pred-gradient", "4:2:0 GRADIENT"),
    ("proto-pred-average", "4:2:0 AVERAGE"),
    ("proto-pred-paeth", "4:2:0 PAETH"),
]


def table_ablation_summary():
    gen = scenario_ids(lambda r: r["family"] == "gen")
    header = ["变体（相对 proto-default）", "场景数", "bps 变化中位", "bps 范围",
              "编码速度中位", "解码速度中位", "bps 更低场景", "解码更快场景"]
    rows = []
    for op, label in VARIANT_LABELS:
        d = []
        for s in gen:
            a = BY.get((s, op))
            b = BY.get((s, "proto-default"))
            if not a or not b:
                continue
            d.append((a, b))
        if not d:
            continue
        db = [(a["bps"] / b["bps"] - 1.0) * 100.0 for a, b in d if b["bps"]]
        er = [a["enc_mpps"] / b["enc_mpps"] for a, b in d if b["enc_mpps"]]
        dr = [a["dec_mpps"] / b["dec_mpps"] for a, b in d if b["dec_mpps"]]
        rows.append([label, str(len(d)),
                     f"{statistics.median(db):+.2f}%",
                     f"{min(db):+.2f}% .. {max(db):+.2f}%",
                     f"{statistics.median(er):.3f}×",
                     f"{statistics.median(dr):.3f}×",
                     f"{sum(1 for x in db if x < -1e-9)}/{len(db)}",
                     f"{sum(1 for x in dr if x > 1.0 + 1e-9)}/{len(dr)}"])
    write_table("ablation_summary.md", header, rows)
    return rows


# ---------------------------------------------------------------------------
# E2/E3/E4 on generated scenarios
# ---------------------------------------------------------------------------
def table_e2_e3_e4():
    ids = scenario_ids(lambda r: r["family"] == "gen")
    ops = ["proto-default", "proto-diff4", "proto-dict-none", "proto-dict-fifo",
           "proto-dict-none-diff4", "proto-dict-fifo-diff4", "proto-rgb-transform"]
    header = ["场景", "默认", "DIFF4", "无字典", "FIFO", "无字典+DIFF4", "FIFO+DIFF4", "RGB 变换"]
    rows = []
    for s in ids:
        row = [short(s)]
        for op in ops:
            v = bps(s, op)
            row.append(fmt(v, 3) if v is not None else "-")
        rows.append(row)
    write_table("e2_e3_e4_bps.md", header, rows)

    header2 = ["场景", "DIFF4 编×/解×", "无字典 编×/解×", "FIFO 编×/解×", "RGB 变换 编×/解×"]
    vops = ["proto-diff4", "proto-dict-none", "proto-dict-fifo", "proto-rgb-transform"]
    rows2 = []
    for s in ids:
        b = BY.get((s, "proto-default"))
        row = [short(s)]
        for op in vops:
            a = BY.get((s, op))
            if not a or not b:
                row.append("-")
            else:
                row.append(f"{a['enc_mpps'] / b['enc_mpps']:.2f}/{a['dec_mpps'] / b['dec_mpps']:.2f}")
        rows2.append(row)
    write_table("e2_e3_e4_speed.md", header2, rows2)


# ---------------------------------------------------------------------------
# E6 predictors
# ---------------------------------------------------------------------------
PRED_OPS = ["proto-default", "proto-pred-up", "proto-pred-up-left", "proto-pred-gradient",
            "proto-pred-average", "proto-pred-paeth"]
PRED_NAMES = ["LEFT", "UP", "UP_LEFT", "GRADIENT", "AVERAGE", "PAETH"]


def table_e6():
    ids = scenario_ids(lambda r: r["family"] == "gen" and r["layout"] in ("i420", "nv12", "yuva420p"))
    header = ["场景"] + PRED_NAMES + ["最低 bpp"]
    rows = []
    for s in ids:
        vals = [bps(s, op) for op in PRED_OPS]
        best = min((v, n) for v, n in zip(vals, PRED_NAMES) if v is not None)
        rows.append([short(s)] + [fmt(v, 3) for v in vals] + [f"{best[1]} ({best[0]:.3f})"])
    write_table("e6_pred_bps.md", header, rows)

    header2 = ["场景"] + [n + " 解 MP/s" for n in PRED_NAMES]
    rows2 = []
    for s in ids:
        rows2.append([short(s)] + [fmt(getv(s, op, "dec_mpps"), 1) for op in PRED_OPS])
    write_table("e6_pred_dec_mpps.md", header2, rows2)

    # real 420 rows: six-predictor table only for scenarios where all six were measured
    rids = scenario_ids(lambda r: r["family"] == "real" and r["layout"] in ("i420", "nv12"))
    full = [s for s in rids if all((s, op) in BY for op in PRED_OPS)]
    if full:
        rows3 = []
        for s in full:
            vals = [bps(s, op) for op in PRED_OPS]
            best = min((v, n) for v, n in zip(vals, PRED_NAMES))
            rows3.append([short(s)] + [fmt(v, 3) for v in vals] + [f"{best[1]} ({best[0]:.3f})"])
        write_table("e6_pred_real_small_bps.md", header, rows3)
    # 4K real rows only measured LEFT and GRADIENT in the reduced matrix
    partial = [s for s in rids if (s, "proto-pred-gradient") in BY and s not in full]
    if partial:
        rows4 = []
        for s in partial:
            left, grad = bps(s, "proto-default"), bps(s, "proto-pred-gradient")
            rows4.append([short(s), fmt(left, 3), fmt(grad, 3),
                          f"{(grad / left - 1) * 100:+.2f}%"])
        write_table("e6_pred_real_gradient_bps.md", ["场景", "LEFT", "GRADIENT", "GRADIENT 相对 LEFT"], rows4)


# ---------------------------------------------------------------------------
# E7 RAW skip
# ---------------------------------------------------------------------------
def table_e7():
    ids = scenario_ids(lambda r: r["family"] == "gen")
    ops = ["proto-default", "proto-rawskip-1", "proto-rawskip-2", "proto-rawskip-4", "proto-rawskip-8"]
    header = ["场景", "默认 bpp", "r=1 bpp", "r=2 bpp", "r=4 bpp", "r=8 bpp",
              "r=1 编×", "r=2 编×", "r=4 编×", "r=8 编×"]
    rows = []
    for s in ids:
        b = BY.get((s, "proto-default"))
        row = [short(s), fmt(b["bps"], 3)] + [fmt(bps(s, op), 3) for op in ops[1:]]
        for op in ops[1:]:
            a = BY.get((s, op))
            row.append(f"{a['enc_mpps'] / b['enc_mpps']:.2f}" if a and b else "-")
        rows.append(row)
    write_table("e7_rawskip.md", header, rows)


# ---------------------------------------------------------------------------
# E8 long match
# ---------------------------------------------------------------------------
def table_e8():
    ids = scenario_ids(lambda r: r["family"] == "gen")
    rows = []
    header = ["场景", "默认 bpp", "长匹配 bpp", "bps 变化", "默认 编/解 MP/s", "长匹配 编/解 MP/s",
              "编×", "解×"]
    for s in ids:
        a, b = BY.get((s, "proto-longmatch")), BY.get((s, "proto-default"))
        if not a or not b:
            continue
        rows.append([short(s), fmt(b["bps"], 3), fmt(a["bps"], 3),
                     f"{(a['bps'] / b['bps'] - 1) * 100:+.2f}%",
                     f"{b['enc_mpps']:.1f}/{b['dec_mpps']:.1f}",
                     f"{a['enc_mpps']:.1f}/{a['dec_mpps']:.1f}",
                     f"{a['enc_mpps'] / b['enc_mpps']:.2f}",
                     f"{a['dec_mpps'] / b['dec_mpps']:.2f}"])
    write_table("e8_longmatch.md", header, rows)


# ---------------------------------------------------------------------------
# E9 single-thread slices
# ---------------------------------------------------------------------------
def table_e9_st():
    ids = scenario_ids(lambda r: r["family"] == "gen")
    ops = ["proto-default", "proto-slice8", "proto-slice16", "proto-slice32"]
    seqs = ["proto-slice8-seq", "proto-slice16-seq", "proto-slice32-seq"]
    header = ["场景", "默认 bpp", "S8 bpp", "S16 bpp", "S32 bpp",
              "默认 解", "S8 解", "S16 解", "S32 解", "S8 逐片", "S16 逐片", "S32 逐片"]
    rows = []
    for s in ids:
        if ("proto-slice8", ) and (s, "proto-slice8") not in BY:
            continue
        rows.append([short(s), fmt(bps(s, "proto-default"), 3),
                     fmt(bps(s, "proto-slice8"), 3), fmt(bps(s, "proto-slice16"), 3),
                     fmt(bps(s, "proto-slice32"), 3),
                     fmt(getv(s, "proto-default", "dec_mpps"), 1),
                     fmt(getv(s, "proto-slice8", "dec_mpps"), 1),
                     fmt(getv(s, "proto-slice16", "dec_mpps"), 1),
                     fmt(getv(s, "proto-slice32", "dec_mpps"), 1),
                     fmt(getv(s, "proto-slice8-seq", "dec_mpps"), 1),
                     fmt(getv(s, "proto-slice16-seq", "dec_mpps"), 1),
                     fmt(getv(s, "proto-slice32-seq", "dec_mpps"), 1)])
    write_table("e9_slice_st.md", header, rows)


# ---------------------------------------------------------------------------
# E9 MT
# ---------------------------------------------------------------------------
def mt_speedups():
    d = {}
    for r in MT:
        k = (r["scenario"], int(r["slice_rows"]))
        d.setdefault(k, {})[int(r["threads"])] = r
    return d


def table_e9_mt():
    if not MT:
        return
    g = mt_speedups()
    # aggregate medians by threads and slice rows across all scenarios
    header = ["切片行数", "场景数", "1→2 线程中位加速", "1→4 线程中位加速", "1→8 线程中位加速",
              "8 线程最高加速"]
    rows = []
    for sr in (8, 16, 32):
        s2, s4, s8 = [], [], []
        for k, v in g.items():
            if k[1] != sr or 1 not in v:
                continue
            base = v[1]["mpps"]
            if base <= 0:
                continue
            if 2 in v: s2.append(v[2]["mpps"] / base)
            if 4 in v: s4.append(v[4]["mpps"] / base)
            if 8 in v: s8.append(v[8]["mpps"] / base)
        if not s8:
            continue
        rows.append([str(sr), str(len(s8)), f"{statistics.median(s2):.2f}×",
                     f"{statistics.median(s4):.2f}×", f"{statistics.median(s8):.2f}×",
                     f"{max(s8):.2f}×"])
    write_table("e9_slice_mt_summary.md", header, rows)

    # detailed table for a representative subset
    pref = ["gen/photo/rgb24", "gen/ui/nv12", "gen/gradient/nv12", "gen/noise/nv12",
            "gen/alpha/rgba32", "gen/photo/nv12", "real/win_img0/nv12", "real/win_img0/rgb24",
            "real/win_img28/nv12", "real/win_img50/nv12"]
    header2 = ["场景", "切片行", "切片数", "1 线程 MP/s", "2 线程", "4 线程", "8 线程",
               "加速 2/4/8", "8 线程 cycl/B"]
    rows2 = []
    for s in pref:
        for sr in (8, 16, 32):
            v = g.get((s, sr))
            if not v:
                continue
            base = v.get(1, {}).get("mpps", 0)
            def mp(t):
                r = v.get(t)
                return f"{r['mpps']:.1f}" if r else "-"
            sp = "/".join(f"{v[t]['mpps'] / base:.2f}" if t in v and base else "-" for t in (2, 4, 8))
            r8 = v.get(8)
            rows2.append([short(s), str(sr), str(int(v[1]["slice_count"])), f"{base:.1f}",
                          mp(2), mp(4), mp(8), sp,
                          fmt(r8["tsc_cycles_per_byte"] if r8 else None, 2)])
    write_table("e9_slice_mt.md", header2, rows2)


# ---------------------------------------------------------------------------
# E10 tag grouping
# ---------------------------------------------------------------------------
def table_e10():
    ids = scenario_ids(lambda r: r["family"] == "gen")
    header = ["场景", "默认 bpp", "Tag16 bpp", "Tag32 bpp", "默认 解", "Tag16 解", "Tag32 解",
              "Tag16 解×", "Tag32 解×", "Tag16 编×", "Tag32 编×"]
    rows = []
    for s in ids:
        b = BY.get((s, "proto-default"))
        a16, a32 = BY.get((s, "proto-tag16")), BY.get((s, "proto-tag32"))
        if not b or not a16 or not a32:
            continue
        rows.append([short(s), fmt(b["bps"], 3), fmt(a16["bps"], 3), fmt(a32["bps"], 3),
                     fmt(b["dec_mpps"], 1), fmt(a16["dec_mpps"], 1), fmt(a32["dec_mpps"], 1),
                     f"{a16['dec_mpps'] / b['dec_mpps']:.2f}", f"{a32['dec_mpps'] / b['dec_mpps']:.2f}",
                     f"{a16['enc_mpps'] / b['enc_mpps']:.2f}", f"{a32['enc_mpps'] / b['enc_mpps']:.2f}"])
    write_table("e10_tag.md", header, rows)


# ---------------------------------------------------------------------------
# E11 SWAR
# ---------------------------------------------------------------------------
def table_e11():
    ids = scenario_ids(lambda r: r["family"] == "gen")
    header = ["场景", "默认 bpp", "SWAR 解 MP/s", "默认 解 MP/s", "解×",
              "SWAR 解 cycles/B", "默认 解 cycles/B", "SWAR 解 instr/B", "默认 解 instr/B"]
    rows = []
    for s in ids:
        b, a = BY.get((s, "proto-default")), BY.get((s, "proto-swar"))
        if not b or not a:
            continue
        rows.append([short(s), fmt(b["bps"], 3), fmt(a["dec_mpps"], 1), fmt(b["dec_mpps"], 1),
                     f"{a['dec_mpps'] / b['dec_mpps']:.2f}",
                     fmt(a["dec_hw_cycles_per_byte"], 2), fmt(b["dec_hw_cycles_per_byte"], 2),
                     fmt(a["dec_instr_per_byte"], 1), fmt(b["dec_instr_per_byte"], 1)])
    write_table("e11_swar.md", header, rows)


# ---------------------------------------------------------------------------
# Real big-image reduced matrix (variants present in those scenarios)
# ---------------------------------------------------------------------------
def table_real_variants():
    ids = scenario_ids(lambda r: r["family"] == "real" and
                       (r["content"].startswith("win_img0") or r["content"].startswith("win_img28")))
    # some real scenarios have all variants only if the reduced set was skipped
    header = ["场景", "默认 bpp", "DIFF4 bpp", "无字典 bpp", "FIFO bpp", "RGB 变换/GRAD bpp",
              "默认 解", "DIFF4 解", "无字典 解", "FIFO 解", "变换/GRAD 解", "SWAR 解", "长匹配 解", "Tag16 解", "Slice16 解"]
    rows = []
    for s in ids:
        b = BY.get((s, "proto-default"))
        if not b:
            continue
        trans = BY.get((s, "proto-rgb-transform")) or BY.get((s, "proto-pred-gradient"))
        def g(op, col):
            r = BY.get((s, op))
            return r[col] if r else None
        rows.append([short(s), fmt(b["bps"], 3), fmt(bps(s, "proto-diff4"), 3),
                     fmt(bps(s, "proto-dict-none"), 3), fmt(bps(s, "proto-dict-fifo"), 3),
                     fmt(trans["bps"], 3) if trans else "-",
                     fmt(b["dec_mpps"], 1), fmt(g("proto-diff4", "dec_mpps"), 1),
                     fmt(g("proto-dict-none", "dec_mpps"), 1), fmt(g("proto-dict-fifo", "dec_mpps"), 1),
                     fmt(trans["dec_mpps"], 1) if trans else "-",
                     fmt(g("proto-swar", "dec_mpps"), 1), fmt(g("proto-longmatch", "dec_mpps"), 1),
                     fmt(g("proto-tag16", "dec_mpps"), 1), fmt(g("proto-slice16", "dec_mpps"), 1)])
    if rows:
        write_table("real_variants.md", header, rows)


# ---------------------------------------------------------------------------
# Reliability / verification summary
# ---------------------------------------------------------------------------
def table_verification():
    header = ["数据集", "场景数", "op 行数", "样本校验（enc+dec）"]
    groups = [("generated", lambda r: r["family"] == "gen"),
              ("real", lambda r: r["family"] == "real")]
    rows = []
    for name, pred in groups:
        rows_in = [r for r in CORE if pred(r)]
        ok = sum(int(r["enc_verified_samples"]) + int(r["dec_verified_samples"]) for r in rows_in)
        rows.append([name, str(len({r["scenario"] for r in rows_in})), str(len(rows_in)), str(ok)])
    okmt = sum(int(r["verified_samples"]) for r in MT)
    rows.append(["MT Slice", str(len({r["scenario"] for r in MT})), str(len(MT)), str(okmt)])
    write_table("verification_counts.md", header, rows)
    bad = [r for r in CORE if r["enc_verified_samples"] < 1 or r["dec_verified_samples"] < 1]
    print("rows with zero verification samples:", len(bad))
    # also check sample counts are uniform (expected 25 for every core row of a given run)
    from collections import Counter
    print("enc verified samples distribution:", Counter(int(r["enc_verified_samples"]) for r in CORE))
    print("dec verified samples distribution:", Counter(int(r["dec_verified_samples"]) for r in CORE))


# ---------------------------------------------------------------------------
# key summary numbers printed to stdout for the report text
# ---------------------------------------------------------------------------
def print_summary():
    print("\n== key summary ==")
    for s in scenario_ids(lambda r: r["family"] == "gen" and r["layout"] in ("rgb24", "rgba32")):
        b = BY[(s, "proto-default")]
        q = BY.get((s, "qoipp"))
        print(f"{s}: proto bps {b['bps']:.3f} dec {b['dec_mpps']:.1f} | qoipp bps {q['bps']:.3f} dec {q['dec_mpps']:.1f} | LZ4 bps {BY[(s,'LZ4')]['bps']:.3f} dec {BY[(s,'LZ4')]['dec_mpps']:.1f}")
    for s in scenario_ids(lambda r: r["family"] == "gen" and r["layout"] in ("i420", "nv12")):
        b = BY[(s, "proto-default")]
        y = BY.get((s, "qoypp"))
        print(f"{s}: proto bps {b['bps']:.3f} dec {b['dec_mpps']:.1f} | qoypp bps {y['bps']:.3f} dec {y['dec_mpps']:.1f} | LZ4 bps {BY[(s,'LZ4')]['bps']:.3f} dec {BY[(s,'LZ4')]['dec_mpps']:.1f}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--core", default=str(ROOT / "results" / "core.csv"))
    ap.add_argument("--mt", default=str(ROOT / "results" / "mt.csv"))
    args = ap.parse_args()
    load(args.core, args.mt)
    TAB.mkdir(parents=True, exist_ok=True)
    table_baseline_gen_rgb()
    table_baseline_gen_yuv()
    table_baseline_real()
    table_ablation_summary()
    table_e2_e3_e4()
    table_e6()
    table_e7()
    table_e8()
    table_e9_st()
    table_e9_mt()
    table_e10()
    table_e11()
    table_real_variants()
    table_verification()
    print_summary()


if __name__ == "__main__":
    main()
