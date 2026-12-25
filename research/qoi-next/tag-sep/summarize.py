#!/usr/bin/env python3
# Summarize QOI Next E10 tag-separation benchmark JSON files into CSV and SUMMARY.md.
import csv
import json
import re
import statistics
from pathlib import Path

ROOT = Path(__file__).resolve().parent
RES = ROOT / "results"


def load_rows():
    files = sorted(RES.glob("bench_*.json"))
    rows = []
    for f in files:
        data = json.loads(f.read_text(encoding="utf-8"))
        m = re.search(r"round(\d+)", f.stem)
        round_no = int(m.group(1)) if m else 0
        for sc in data.get("scenarios", []):
            for op in sc.get("ops", []):
                dec = op.get("decode")
                enc = op.get("encode")
                def g(d, k, default=None):
                    return d.get(k, default) if d else default
                row = {
                    "file": f.name, "round": round_no, "scenario": sc["id"], "layout": sc["layout"],
                    "width": sc["width"], "height": sc["height"], "pixels": sc["pixels"],
                    "op": op["name"], "group": op.get("group", ""), "kind": op.get("kind", ""),
                    "mode": op.get("mode", -1), "batch_n": op.get("batch_n", 0),
                    "slice_rows": op.get("slice_rows", 0), "algo": op.get("algo", -1),
                    "encoded_bytes": op.get("encoded_bytes", 0), "bpp": op.get("bpp", 0.0),
                    "positions": op.get("positions", 0), "full_blocks": op.get("full_blocks", 0),
                    "tail_blocks": op.get("tail_blocks", 0), "batches": op.get("batches", 0),
                    "count_bytes": op.get("count_bytes", 0), "trailer_bytes": op.get("trailer_bytes", 0),
                    "staging_dec_bytes": op.get("staging_dec_bytes", 0),
                    "staging_enc_bytes": op.get("staging_enc_bytes", 0),
                    "batch_dir_bytes": op.get("batch_dir_bytes", 0),
                    "dec_samples": g(dec, "samples", 0),
                    "dec_median_us": (g(dec, "median_ns", 0.0) or 0.0) / 1000.0,
                    "dec_p95_us": (g(dec, "p95_ns", 0.0) or 0.0) / 1000.0,
                    "dec_mpps": g(dec, "mpps", 0.0) or 0.0,
                    "dec_tsc_per_input_byte": g(dec, "tsc_cycles_per_input_byte", 0.0) or 0.0,
                    "dec_hw_cycles_per_input_byte": g(dec, "hw_cycles_per_input_byte", -1),
                    "dec_instr_per_input_byte": g(dec, "instr_per_input_byte", -1),
                    "dec_branches_per_input_byte": g(dec, "branches_per_input_byte", -1),
                    "dec_branch_misses_per_input_byte": g(dec, "branch_misses_per_input_byte", -1),
                    "dec_tsc_per_stream_byte": g(dec, "tsc_cycles_per_stream_byte", 0.0) or 0.0,
                    "dec_median_branches": g(dec, "median_branches", -1),
                    "dec_median_branch_misses": g(dec, "median_branch_misses", -1),
                    "enc_median_us": (g(enc, "median_ns", 0.0) or 0.0) / 1000.0,
                    "enc_p95_us": (g(enc, "p95_ns", 0.0) or 0.0) / 1000.0,
                    "enc_mpps": g(enc, "mpps", 0.0) or 0.0,
                    "enc_tsc_per_input_byte": g(enc, "tsc_cycles_per_input_byte", 0.0) or 0.0,
                    "enc_instr_per_input_byte": g(enc, "instr_per_input_byte", -1),
                    "enc_median_branch_misses": g(enc, "median_branch_misses", -1),
                }
                if dec and row["positions"]:
                    row["dec_median_branches_per_block"] = row["dec_median_branches"] / row["positions"]
                    row["dec_median_misses_per_block"] = row["dec_median_branch_misses"] / row["positions"]
                else:
                    row["dec_median_branches_per_block"] = -1
                    row["dec_median_misses_per_block"] = -1
                rows.append(row)
    return rows


def med(vals):
    vals = [v for v in vals if v is not None and v >= 0]
    return statistics.median(vals) if vals else -1


def fmt(v, nd=2):
    if v is None:
        return "—"
    if v < 0:
        return "—"
    return f"{v:.{nd}f}"


def op_agg(rows, scenario, op):
    sel = [r for r in rows if r["scenario"] == scenario and r["op"] == op]
    sel.sort(key=lambda r: r["round"])
    return sel


def main():
    rows = load_rows()
    if not rows:
        print("no bench_*.json found in", RES)
        return
    csv_path = RES / "bench_ops.csv"
    fields = list(rows[0].keys())
    with csv_path.open("w", newline="", encoding="utf-8") as fh:
        w = csv.DictWriter(fh, fieldnames=fields)
        w.writeheader()
        for r in rows:
            w.writerow(r)
    lines = []
    lines.append("# E10 隐式批长与局部标签结果汇总")
    lines.append("" )
    lines.append("数据由 `summarize.py` 从 `results/bench_*.json` 生成；Python 脚本与 `results/bench_ops.csv` 保留全部逐样本数组的索引。`MP/s` 按 1024² 或 3840×2400 的像素数除以中位延迟计算。`cycles/B` 为 TSC 周期除以原始输入字节；`instr/B`、`branch miss/B` 来自 `perf_event_open` 的硬件指令与分支失败计数。`P95` 为单次调用延迟的第 95 百分位，单位 µs。")
    lines.append("" )

    # Main scenario.
    main_scn = "photo/nv12"
    main_rows = [r for r in rows if r["scenario"] == main_scn]
    if main_rows:
        lines.append("## photo/nv12（1024×1024，主基准）")
        lines.append("" )
        lines.append("### 码流字节与批统计")
        lines.append("" )
        lines.append("| 操作 | 字节 | bpp | 相对 A | 批数 | 计数字节 | 尾部队列字节 | 尾部块 | 解码暂存 B | 编码暂存 B | 批目录 B |")
        lines.append("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
        first_round = sorted(set(r["round"] for r in main_rows))[0] if main_rows else 0
        seen = []
        for r in main_rows:
            if r["round"] == first_round and r["op"] not in seen:
                seen.append(r["op"])
        a_bytes = next((r["encoded_bytes"] for r in main_rows if r["op"] == "A-continuous-simd"), 0)
        for op in seen:
            r = next(x for x in main_rows if x["round"] == first_round and x["op"] == op)
            delta = r["encoded_bytes"] - a_bytes
            delta_s = f"{delta:+d}" if delta else "0"
            lines.append(f"| {op} | {r['encoded_bytes']} | {r['bpp']:.6f} | {delta_s} | {r['batches']} | {r['count_bytes']} | {r['trailer_bytes']} | {r['tail_blocks']} | {r['staging_dec_bytes']} | {r['staging_enc_bytes']} | {r['batch_dir_bytes']} |")
        lines.append("" )
        lines.append("### 解码性能（25 样本 × 3 轮）")
        lines.append("" )
        ops_order = []
        for r in main_rows:
            if r["op"] not in ops_order:
                ops_order.append(r["op"])
        rounds = sorted(set(r["round"] for r in main_rows))
        lines.append("| 操作 | 类型 | " + " | ".join(f"R{x} MP/s" for x in rounds) + " | 中位 MP/s | " + " | ".join(f"R{x} P95 µs" for x in rounds) + " | TSC cycles/B | HW cycles/B | instr/B | branch miss/B | branch miss/块 | 相对 A |")
        lines.append("|---|---:|" + "---:|" * len(rounds) + "---:|" + "---:|" * len(rounds) + "---:|---:|---:|---:|---:|---:|")
        a_mpps = {r["round"]: r["dec_mpps"] for r in main_rows if r["op"] == "A-continuous-simd"}
        for op in ops_order:
            sel = sorted([r for r in main_rows if r["op"] == op], key=lambda x: x["round"])
            r0 = sel[0]
            rd_mpps = " | ".join(f"{r['dec_mpps']:.1f}" for r in sel)
            rd_p95 = " | ".join(f"{r['dec_p95_us']:.1f}" for r in sel)
            agg_ratio = ""
            if op != "A-continuous-simd" and a_mpps and r0["kind"] == "decode":
                ratios = []
                for r in sel:
                    if r["round"] in a_mpps and a_mpps[r["round"]] > 0:
                        ratios.append(r["dec_mpps"] / a_mpps[r["round"]])
                if ratios:
                    agg_ratio = f"{med(ratios):.3f}×"
            lines.append(f"| {op} | {r0['kind']} | {rd_mpps} | {med([r['dec_mpps'] for r in sel]):.1f} | {rd_p95} | {med([r['dec_tsc_per_input_byte'] for r in sel]):.3f} | {fmt(med([r['dec_hw_cycles_per_input_byte'] for r in sel]), 3)} | {fmt(med([r['dec_instr_per_input_byte'] for r in sel]), 2)} | {fmt(med([r['dec_branch_misses_per_input_byte'] for r in sel]), 4)} | {fmt(med([r['dec_median_misses_per_block'] for r in sel]), 3)} | {agg_ratio} |")
        lines.append("" )
        lines.append("### 编码性能（25 样本 × 3 轮）")
        lines.append("" )
        lines.append("| 操作 | " + " | ".join(f"R{x} MP/s" for x in rounds) + " | 中位 MP/s | " + " | ".join(f"R{x} P95 µs" for x in rounds) + " | TSC cycles/B | instr/B |")
        lines.append("|---|" + "---:|" * len(rounds) + "---:|" + "---:|" * len(rounds) + "---:|---:|")
        for op in ops_order:
            sel = sorted([r for r in main_rows if r["op"] == op], key=lambda x: x["round"])
            r0 = sel[0]
            if not r0["enc_median_us"]:
                continue
            rd_mpps = " | ".join(f"{r['enc_mpps']:.1f}" for r in sel)
            rd_p95 = " | ".join(f"{r['enc_p95_us']:.1f}" for r in sel)
            lines.append(f"| {op} | {rd_mpps} | {med([r['enc_mpps'] for r in sel]):.1f} | {rd_p95} | {med([r['enc_tsc_per_input_byte'] for r in sel]):.3f} | {fmt(med([r['enc_instr_per_input_byte'] for r in sel]), 2)} |")
        lines.append("" )

    # Supplements.
    for scn, title in [("photo/i420", "photo/i420（1024×1024，补充 1 轮）"), ("real/win_img28/nv12", "real/win_img28/nv12（3840×2400，补充 1 轮，无编码计时）"), ("real/win_img0/nv12", "real/win_img0/nv12（3840×2400，补充 1 轮，无编码计时）")]:
        sel = [r for r in rows if r["scenario"] == scn]
        if not sel:
            continue
        lines.append(f"## {title}")
        lines.append("" )
        lines.append("| 操作 | 类型 | 字节 | bpp | 中位 MP/s | P95 µs | TSC cycles/B | HW cycles/B | instr/B | branch miss/B | branch miss/块 |")
        lines.append("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
        order = []
        for r in sel:
            if r["op"] not in order:
                order.append(r["op"])
        for op in order:
            r = next(x for x in sel if x["op"] == op)
            lines.append(f"| {op} | {r['kind']} | {r['encoded_bytes']} | {r['bpp']:.6f} | {r['dec_mpps']:.1f} | {r['dec_p95_us']:.1f} | {r['dec_tsc_per_input_byte']:.3f} | {fmt(r['dec_hw_cycles_per_input_byte'], 3)} | {fmt(r['dec_instr_per_input_byte'], 2)} | {fmt(r['dec_branch_misses_per_input_byte'], 4)} | {fmt(r['dec_median_misses_per_block'], 3)} |")
        lines.append("" )

    lines.append("## 原始文件")
    lines.append("" )
    for f in sorted(RES.glob("bench_*.json")):
        data = json.loads(f.read_text(encoding="utf-8"))
        lines.append(f"- `{f.name}`：CPU {data.get('cpu_pinned')}，TSC {data.get('tsc_ghz'):.4f} GHz，样本 {data.get('samples')}，预热 {data.get('warmup')}，loadavg 起 {data.get('loadavg_at_start')}，止 {data.get('loadavg_at_end')}，perf={data.get('perf_available')}")
    (RES / "SUMMARY.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("wrote", csv_path, "and", RES / "SUMMARY.md", "rows", len(rows))


if __name__ == "__main__":
    main()
