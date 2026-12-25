#!/usr/bin/env python3
"""Aggregate dict-opt benchmark round JSONs into CSV and SUMMARY.md.

Usage: python3 make_tables.py [results/dict_opt_bench_round1.json ...]
Defaults to every results/dict_opt_bench_round*.json sorted.
All values are computed from the raw per-sample arrays in the JSON files.
"""
import csv
import glob
import json
import os
import statistics
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(HERE, "results")

DEC_ORDER = ["dec-none", "dec-direct-fnv", "dec-direct-fast", "dec-fifo-linear", "dec-fifo-h256", "dec-fifo-h256x2"]
ENC_ORDER = ["enc-none", "enc-direct-fnv", "enc-direct-fast", "enc-fifo-linear", "enc-fifo-h128", "enc-fifo-h256", "enc-fifo-h256x2"]
STREAM_ORDER = ["none", "direct-fnv", "direct-fast", "fifo-linear", "fifo-h128", "fifo-h256", "fifo-h256x2"]


def med(xs):
    xs = list(xs)
    return statistics.median(xs) if xs else float("nan")


def fnum(x, nd=1):
    if x is None:
        return "-"
    if isinstance(x, float):
        if x != x:
            return "-"
        return ("%." + str(nd) + "f") % x
    return str(x)


def pct(a, b):
    return (100.0 * a / b) if b else 0.0


def main():
    files = sys.argv[1:]
    if not files:
        files = sorted(glob.glob(os.path.join(RES, "dict_opt_bench_round*.json")))
    if not files:
        print("no round JSON found", file=sys.stderr)
        return 1
    rounds = []
    for fn in files:
        with open(fn, "r", encoding="utf-8") as f:
            rounds.append(json.load(f))
    nr = len(rounds)
    print("rounds:", ", ".join(os.path.basename(f) for f in files))

    # ---- index: (scenario, op) -> list of op dicts per round ----
    scen_meta = {}
    scen_order = []
    for ri, r in enumerate(rounds):
        for s in r["scenarios"]:
            if s["id"] not in scen_meta:
                scen_meta[s["id"]] = {
                    "kind": s["kind"], "layout": s["layout"], "width": s["width"], "height": s["height"],
                    "input_bytes": s["input_bytes"], "pixels": s["pixels"], "streams": {},
                }
                scen_order.append(s["id"])
            for st in s["streams"]:
                key = st["key"]
                if key in scen_meta[s["id"]]["streams"]:
                    assert scen_meta[s["id"]]["streams"][key] == st, "stream stats differ between rounds: %s/%s" % (s["id"], key)
                else:
                    scen_meta[s["id"]]["streams"][key] = st

    op_rows = {}
    for ri, r in enumerate(rounds):
        for s in r["scenarios"]:
            for op in s["ops"]:
                op_rows.setdefault((s["id"], op["name"]), []).append(op)

    # sanity: all rounds have all ops
    for k, v in op_rows.items():
        assert len(v) == nr, "missing round for %s" % (k,)

    # ---- summary.csv ----
    out_rows = []
    for sid in scen_order:
        for opname in DEC_ORDER + ENC_ORDER:
            ops = op_rows.get((sid, opname))
            if not ops:
                continue
            tms = [o["timing"] for o in ops]
            mpps = [t["mpps"] for t in tms]
            p95 = [t["p95_ns"] for t in tms]
            row = {
                "scenario": sid,
                "kind": scen_meta[sid]["kind"],
                "op": opname,
                "op_kind": ops[0]["op_kind"],
                "stream": ops[0]["stream"],
                "dict": ops[0]["dict"],
                "fifo_lookup": ops[0]["fifo_lookup"],
                "encoded_bytes": ops[0]["encoded_bytes"],
                "bpp": ops[0]["bps"],
                "input_bytes": ops[0]["input_bytes"],
                "pixels": ops[0]["pixels"],
                "rounds": nr,
                "mpps_median": med(mpps),
                "p95_ns_median": med(p95),
                "instr_per_input_byte": med(t["instr_per_input_byte"] for t in tms),
                "branch_misses_per_input_byte": med(t["branch_misses_per_input_byte"] for t in tms),
                "hw_cycles_per_input_byte": med(t["hw_cycles_per_input_byte"] for t in tms),
                "tsc_cycles_per_input_byte": med(t["tsc_cycles_per_input_byte"] for t in tms),
                "instr_per_stream_byte": med(t["instr_per_stream_byte"] for t in tms),
            }
            for i in range(nr):
                row["mpps_r%d" % (i + 1)] = mpps[i]
                row["p95_ns_r%d" % (i + 1)] = p95[i]
                row["instr_B_r%d" % (i + 1)] = tms[i]["instr_per_input_byte"]
                row["br_miss_B_r%d" % (i + 1)] = tms[i]["branch_misses_per_input_byte"]
            out_rows.append(row)
    fields = [k for k in out_rows[0].keys()]
    with open(os.path.join(RES, "summary.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        for r in out_rows:
            w.writerow(r)
    print("wrote results/summary.csv (%d rows)" % len(out_rows))

    # ---- streams.csv ----
    srows = []
    for sid in scen_order:
        for key in STREAM_ORDER:
            st = scen_meta[sid]["streams"][key]
            s = st["stats"]
            lookups = s["lookups"]
            checks = s["content_checks"]
            srows.append({
                "scenario": sid,
                "kind": scen_meta[sid]["kind"],
                "stream": key,
                "dict": st["dict"],
                "fifo_lookup": st["fifo_lookup"],
                "flags": st["flags"],
                "encoded_bytes": st["encoded_bytes"],
                "bpp": st["bps"],
                "full_blocks": s["full_blocks"],
                "run": s["run"], "index": s["index"], "diff2": s["diff2"], "diff4": s["diff4"], "raw": s["raw"],
                "tail_blocks": s["tail_blocks"], "tail_samples": s["tail_samples"],
                "lookups": lookups,
                "index_hit_rate": (s["index"] / lookups) if lookups else 0.0,
                "content_checks": checks,
                "probes_per_lookup": (checks / lookups) if lookups else 0.0,
                "slot_conflict": s["slot_conflict"],
                "slot_conflict_per_lookup": (s["slot_conflict"] / lookups) if lookups else 0.0,
                "stale_entries": s["stale_entries"],
                "stale_per_check": (s["stale_entries"] / checks) if checks else 0.0,
                "empty_misses": s["empty_misses"],
                "overwrites": s["overwrites"],
            })
    with open(os.path.join(RES, "streams.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=list(srows[0].keys()))
        w.writeheader()
        for r in srows:
            w.writerow(r)
    print("wrote results/streams.csv (%d rows)" % len(srows))

    # ---- SUMMARY.md ----
    L = []
    A = L.append
    A("# QOI Next dict-opt 基准汇总（自动生成）")
    A("")
    A("由 `make_tables.py` 从 %d 份轮次 JSON 生成；请勿手工编辑本文件，结论见 REPORT.md。" % nr)
    A("")
    A("文件：" + ", ".join("`%s`" % os.path.basename(f) for f in files))
    A("")
    A("## 轮次环境")
    A("")
    A("| 轮 | generated_utc | CPU 绑定 | TSC GHz | samples/warmup | perf | loadavg 开始 | loadavg 结束 |")
    A("|---|---|---:|---:|---|---|---|---|")
    for ri, r in enumerate(rounds):
        A("| %d | %s | %d | %.4f | %d/%d | %s | %s | %s |" % (
            ri + 1, r.get("generated_utc", "?"), r.get("cpu_pinned", -1), r.get("tsc_ghz", 0.0),
            r.get("samples", 0), r.get("warmup", 0), str(r.get("perf_available")),
            r.get("loadavg_at_start", "?"), r.get("loadavg_at_end", "?")))
    A("")
    A("编译：`%s`，build_flags=`%s`。" % (rounds[0].get("compiler", "?"), rounds[0].get("build_flags", "?")))
    A("")
    A("指标说明：MP/s 为像素/秒（1024²=1,048,576 像素；3840×2400=9,216,000 像素）；每轮为 25 样本中位数。"
      "聚合值为三轮逐轮中位数的中位数；P95 为逐轮 P95（线性插值分位）的中位数。"
      "instr/B、branch miss/B、cycles/B 均按原始输入字节归一（1024² 4:2:0 = 1,572,864 B，4K 4:2:0 = 13,824,000 B）。"
      "bpp 含 32 B 头。")
    A("")

    def matrix(title, ops_list):
        A("## " + title)
        A("")
        A("| 场景 | " + " | ".join(ops_list) + " |")
        A("|---|" + "---:|" * len(ops_list))
        for sid in scen_order:
            cells = []
            for opname in ops_list:
                ops = op_rows.get((sid, opname))
                cells.append(fnum(med([o["timing"]["mpps"] for o in ops]), 1) if ops else "-")
            A("| %s | %s |" % (sid, " | ".join(cells)))
        A("")

    matrix("解码 MP/s（三轮聚合，列 = 流/解码器）", DEC_ORDER)
    matrix("编码 MP/s（三轮聚合，列 = 编码流）", ENC_ORDER)
    matrix("解码 instr/输入字节（三轮聚合）", DEC_ORDER)
    matrix("编码 instr/输入字节（三轮聚合）", ENC_ORDER)

    # per-scenario detailed tables with per-round medians + P95
    for kind_title, ops_list in (("解码逐轮中位与 P95", DEC_ORDER), ("编码逐轮中位与 P95", ENC_ORDER)):
        A("## " + kind_title)
        A("")
        for sid in scen_order:
            A("### " + sid + "（%s，%dx%d，输入 %d B）" % (
                scen_meta[sid]["kind"], scen_meta[sid]["width"], scen_meta[sid]["height"], scen_meta[sid]["input_bytes"]))
            A("")
            hdr = "| op | bytes | bpp | " + " | ".join("r%d MP/s" % (i + 1) for i in range(nr)) + " | 聚合 MP/s | "
            hdr += " | ".join("r%d P95 µs" % (i + 1) for i in range(nr)) + " | 聚合 P95 µs | instr/B | br-miss/B | TSC cyc/B |"
            A(hdr)
            A("|---|---:|---:|" + "---:|" * nr + "---:|" + "---:|" * nr + "---:|---:|---:|")
            for opname in ops_list:
                ops = op_rows.get((sid, opname))
                if not ops:
                    continue
                tms = [o["timing"] for o in ops]
                cells = [opname, str(ops[0]["encoded_bytes"]), "%.4f" % ops[0]["bps"]]
                cells += [fnum(t["mpps"], 1) for t in tms]
                cells.append(fnum(med([t["mpps"] for t in tms]), 1))
                cells += [fnum(t["p95_ns"] / 1000.0, 1) for t in tms]
                cells.append(fnum(med([t["p95_ns"] for t in tms]) / 1000.0, 1))
                cells.append(fnum(med([t["instr_per_input_byte"] for t in tms]), 2))
                cells.append(fnum(med([t["branch_misses_per_input_byte"] for t in tms]), 5))
                cells.append(fnum(med([t["tsc_cycles_per_input_byte"] for t in tms]), 3))
                A("| " + " | ".join(cells) + " |")
            A("")

    A("## 码流字节、命中率与探测统计（来自编码器 stats，各轮相同）")
    A("")
    A("| 场景 | 流 | bytes | bpp | INDEX | hit%=INDEX/lookups | 探测/查找 | slot 冲突 | stale 条目 | 空桶未命中 | 覆写 |")
    A("|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for sid in scen_order:
        for key in STREAM_ORDER:
            st = scen_meta[sid]["streams"][key]
            s = st["stats"]
            lk = s["lookups"]
            ch = s["content_checks"]
            hit = ("%.2f" % (100.0 * s["index"] / lk)) if lk else "-"
            probes = ("%.2f" % (ch / lk)) if lk else "-"
            A("| %s | %s | %d | %.4f | %d | %s | %s | %d | %d | %d | %d |" % (
                sid, key, st["encoded_bytes"], st["bps"], s["index"], hit, probes,
                s["slot_conflict"], s["stale_entries"], s["empty_misses"], s["overwrites"]))
    A("")
    A("注：lookups = 非 RUN 满块数（NONE 不做查找，记 0）；hash FIFO 的探测/查找为实际做内容比较的桶条目数；"
      "stale 条目 = 桶条目指向的槽当前内容不同（哈希碰撞或环形覆盖后的陈旧索引），已由内容比较拒绝；"
      "空桶未命中 = 桶中没有记录槽号；slot 冲突 = direct 槽有效但内容不同（碰撞未命中）；覆写 = 写入时覆盖了有效且内容不同的槽。")
    A("")
    A("## 文件")
    A("")
    A("- `summary.csv`：每场景每 op 一行，含 mpps_r1.. / p95_ns_r1.. / 聚合值 / instr/B / br-miss/B / cycles/B。")
    A("- `streams.csv`：每条流的码流字节、bpp、标签计数、命中率、探测与碰撞统计。")
    A("- `dict_opt_bench_round*.json`：原始逐样本 ns/tsc/hw cycles/instr/branches/misses 与完整元数据。")
    A("")
    with open(os.path.join(RES, "SUMMARY.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(L) + "\n")
    print("wrote results/SUMMARY.md")

    # ---- console digest: key aggregates ----
    print("\n[decode MP/s aggregated]")
    for sid in scen_order:
        print(" ", sid, {o: round(med([x["timing"]["mpps"] for x in op_rows[(sid, o)]]), 1) for o in DEC_ORDER if (sid, o) in op_rows})
    print("[encode MP/s aggregated]")
    for sid in scen_order:
        print(" ", sid, {o: round(med([x["timing"]["mpps"] for x in op_rows[(sid, o)]]), 1) for o in ENC_ORDER if (sid, o) in op_rows})
    return 0


if __name__ == "__main__":
    sys.exit(main())
