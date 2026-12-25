#!/usr/bin/env python3
"""Aggregate dict-tiers benchmark round JSONs into CSV and SUMMARY.md.

Usage: python3 make_tables.py [results/dict_tiers_bench_round1.json ...]
Defaults to every results/dict_tiers_bench_round*.json sorted.
Every metric is recomputed from the raw per-sample arrays in the JSON files.
Also compares the same-program {2,4} policy with the unchanged dict-opt
baseline round JSONs (read-only, ../dict-opt/results) when present.
"""
import csv
import glob
import json
import os
import statistics
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(HERE, "results")
DICTOPT_RES = os.path.normpath(os.path.join(HERE, "..", "dict-opt", "results"))

POLICIES = ["2_4_5", "2_4"]
STREAM_ORDER = ["none", "direct-fnv", "direct-fast", "fifo-linear", "fifo-h128", "fifo-h256", "fifo-h256x2"]
DEC_ORDER = ["dec-%s-%s" % (p, k) for p in POLICIES for k in STREAM_ORDER]
ENC_ORDER = ["enc-%s-%s" % (p, k) for p in POLICIES for k in STREAM_ORDER]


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


def load_rounds(pattern):
    files = sorted(glob.glob(pattern))
    rounds = []
    for fn in files:
        with open(fn, "r", encoding="utf-8") as f:
            rounds.append(json.load(f))
    return files, rounds


def build_index(rounds, default_policy=None):
    scen_meta = {}
    scen_order = []
    for r in rounds:
        for s in r["scenarios"]:
            if s["id"] not in scen_meta:
                scen_meta[s["id"]] = {
                    "kind": s["kind"], "layout": s["layout"], "width": s["width"], "height": s["height"],
                    "input_bytes": s["input_bytes"], "pixels": s["pixels"], "streams": {}, "ops": {},
                }
                scen_order.append(s["id"])
            for st in s["streams"]:
                k = (st.get("policy", default_policy), st["key"])
                if k in scen_meta[s["id"]]["streams"]:
                    assert scen_meta[s["id"]]["streams"][k] == st, "stream stats differ between rounds: %s/%s" % (s["id"], k)
                else:
                    scen_meta[s["id"]]["streams"][k] = st
            for op in s["ops"]:
                scen_meta[s["id"]]["ops"].setdefault(op["name"], []).append(op)
    for sid, meta in scen_meta.items():
        for opname, v in meta["ops"].items():
            assert len(v) == len(rounds), "missing round for %s/%s" % (sid, opname)
    return scen_order, scen_meta


def agg(ops):
    tms = [o["timing"] for o in ops]
    return {
        "mpps": med(t["mpps"] for t in tms),
        "p95_ns": med(t["p95_ns"] for t in tms),
        "instr_B": med(t["instr_per_input_byte"] for t in tms),
        "br_miss_B": med(t["branch_misses_per_input_byte"] for t in tms),
        "cycles_B": med(t["hw_cycles_per_input_byte"] for t in tms),
        "tsc_B": med(t["tsc_cycles_per_input_byte"] for t in tms),
        "mpps_rounds": [t["mpps"] for t in tms],
        "p95_rounds": [t["p95_ns"] for t in tms],
    }


def main():
    args = sys.argv[1:]
    tag = ""
    if "--tag" in args:
        i = args.index("--tag")
        tag = args[i + 1]
        del args[i:i + 2]
    SUF = ("_" + tag) if tag else ""
    files = args
    if not files:
        files = sorted(glob.glob(os.path.join(RES, "dict_tiers_bench_round*.json")))
    if not files:
        print("no round JSON found", file=sys.stderr)
        return 1
    rounds = []
    for fn in files:
        with open(fn, "r", encoding="utf-8") as f:
            rounds.append(json.load(f))
    nr = len(rounds)
    print("rounds:", ", ".join(os.path.basename(f) for f in files))
    scen_order, scen_meta = build_index(rounds)

    # ---------------- summary.csv ----------------
    rows = []
    for sid in scen_order:
        meta = scen_meta[sid]
        for opname in DEC_ORDER + ENC_ORDER:
            ops = meta["ops"].get(opname)
            if not ops:
                continue
            a = agg(ops)
            op0 = ops[0]
            pol, key = opname.split("-", 2)[1], opname.split("-", 2)[2]
            st = meta["streams"][(pol, key)]
            row = {
                "scenario": sid, "kind": meta["kind"], "policy": pol, "op": opname, "op_kind": op0["op_kind"],
                "stream": op0["stream"], "dict": op0["dict"], "fifo_lookup": op0["fifo_lookup"],
                "encoded_bytes": op0["encoded_bytes"], "bpp": op0["bps"],
                "input_bytes": op0["input_bytes"], "pixels": op0["pixels"], "rounds": nr,
                "mpps_median": a["mpps"], "p95_ns_median": a["p95_ns"],
                "instr_per_input_byte": a["instr_B"],
                "branch_misses_per_input_byte": a["br_miss_B"],
                "hw_cycles_per_input_byte": a["cycles_B"],
                "tsc_cycles_per_input_byte": a["tsc_B"],
                "hit_rate": (st["stats"]["index"] / st["stats"]["lookups"]) if st["stats"]["lookups"] else 0.0,
            }
            for i in range(nr):
                row["mpps_r%d" % (i + 1)] = a["mpps_rounds"][i]
                row["p95_ns_r%d" % (i + 1)] = a["p95_rounds"][i]
            rows.append(row)
    with open(os.path.join(RES, "summary%s.csv" % SUF), "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        w.writeheader()
        for r in rows:
            w.writerow(r)
    print("wrote results/summary%s.csv (%d rows)" % (SUF, len(rows)))

    # ---------------- streams.csv ----------------
    srows = []
    for sid in scen_order:
        meta = scen_meta[sid]
        for pol in POLICIES:
            for key in STREAM_ORDER:
                st = meta["streams"][(pol, key)]
                s = st["stats"]
                lk = s["lookups"]
                ch = s["content_checks"]
                srows.append({
                    "scenario": sid, "kind": meta["kind"], "policy": pol, "stream": key,
                    "dict": st["dict"], "fifo_lookup": st["fifo_lookup"], "flags": st["flags"],
                    "encoded_bytes": st["encoded_bytes"], "bpp": st["bps"],
                    "full_blocks": s["full_blocks"], "run": s["run"], "index": s["index"],
                    "diff2": s["diff2"], "diff4": s["diff4"], "diff5": s["diff5"], "raw": s["raw"],
                    "tail_blocks": s["tail_blocks"], "tail_samples": s["tail_samples"],
                    "lookups": lk,
                    "index_hit_rate": (s["index"] / lk) if lk else 0.0,
                    "content_checks": ch,
                    "probes_per_lookup": (ch / lk) if lk else 0.0,
                    "slot_conflict": s["slot_conflict"],
                    "slot_conflict_per_lookup": (s["slot_conflict"] / lk) if lk else 0.0,
                    "stale_entries": s["stale_entries"],
                    "stale_per_check": (s["stale_entries"] / ch) if ch else 0.0,
                    "empty_misses": s["empty_misses"], "overwrites": s["overwrites"],
                })
    with open(os.path.join(RES, "streams%s.csv" % SUF), "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=list(srows[0].keys()))
        w.writeheader()
        for r in srows:
            w.writerow(r)
    print("wrote results/streams%s.csv (%d rows)" % (SUF, len(srows)))

    # ---------------- key_compare.csv (bytes/bpp + enc/dec MP/s per stream) ----------------
    krows = []
    for sid in scen_order:
        meta = scen_meta[sid]
        for pol in POLICIES:
            for key in STREAM_ORDER:
                st = meta["streams"][(pol, key)]
                dec = meta["ops"].get("dec-%s-%s" % (pol, key))
                enc = meta["ops"].get("enc-%s-%s" % (pol, key))
                da = agg(dec) if dec else None
                ea = agg(enc) if enc else None
                s = st["stats"]
                krows.append({
                    "scenario": sid, "policy": pol, "stream": key,
                    "encoded_bytes": st["encoded_bytes"], "bpp": st["bps"],
                    "enc_mpps": ea["mpps"] if ea else "", "enc_p95_ns": ea["p95_ns"] if ea else "",
                    "enc_instr_B": ea["instr_B"] if ea else "", "enc_br_miss_B": ea["br_miss_B"] if ea else "",
                    "dec_mpps": da["mpps"] if da else "", "dec_p95_ns": da["p95_ns"] if da else "",
                    "dec_instr_B": da["instr_B"] if da else "", "dec_br_miss_B": da["br_miss_B"] if da else "",
                    "hit_rate": (s["index"] / s["lookups"]) if s["lookups"] else 0.0,
                    "lookups": s["lookups"], "index": s["index"], "diff5": s["diff5"],
                })
    with open(os.path.join(RES, "key_compare%s.csv" % SUF), "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=list(krows[0].keys()))
        w.writeheader()
        for r in krows:
            w.writerow(r)
    print("wrote results/key_compare%s.csv (%d rows)" % (SUF, len(krows)))

    # ---------------- baseline comparison with dict-opt {2,4} ----------------
    do_files, do_rounds = load_rounds(os.path.join(DICTOPT_RES, "dict_opt_bench_round*.json"))
    baseline_rows = []
    if do_rounds:
        do_order, do_meta = build_index(do_rounds, default_policy="2_4")
        for sid in scen_order:
            if sid not in do_meta:
                continue
            meta = scen_meta[sid]
            dmeta = do_meta[sid]
            for key in STREAM_ORDER:
                ours_st = meta["streams"][("2_4", key)]
                ref_st = dmeta["streams"].get(("2_4", key))
                if ref_st is None:
                    continue
                shared = ["full_blocks", "run", "index", "diff2", "diff4", "raw", "tail_blocks", "tail_samples",
                          "lookups", "content_checks", "slot_conflict", "stale_entries", "empty_misses", "overwrites"]
                stats_equal = all(ours_st["stats"][k] == ref_st["stats"][k] for k in shared)
                bytes_equal = (ours_st["encoded_bytes"] == ref_st["encoded_bytes"] and ours_st["bps"] == ref_st["bps"])
                for pre in ["dec", "enc"]:
                    opname = "%s-%s" % (pre, key)
                    ours_op = "%s-2_4-%s" % (pre, key)
                    if ours_op not in meta["ops"] or opname not in dmeta["ops"]:
                        continue
                    a = agg(meta["ops"][ours_op])
                    b = agg(dmeta["ops"][opname])
                    baseline_rows.append({
                        "scenario": sid, "op": ours_op, "stream": key,
                        "our_mpps": a["mpps"], "dictopt_mpps": b["mpps"], "mpps_ratio_ours_over_dictopt": a["mpps"] / b["mpps"] if b["mpps"] else "",
                        "our_p95_ns": a["p95_ns"], "dictopt_p95_ns": b["p95_ns"],
                        "our_instr_B": a["instr_B"], "dictopt_instr_B": b["instr_B"],
                        "instr_ratio": a["instr_B"] / b["instr_B"] if b["instr_B"] else "",
                        "our_br_miss_B": a["br_miss_B"], "dictopt_br_miss_B": b["br_miss_B"],
                        "bytes_equal": bytes_equal, "stats_equal": stats_equal,
                    })
        if baseline_rows:
            with open(os.path.join(RES, "baseline_compare%s.csv" % SUF), "w", newline="", encoding="utf-8") as f:
                w = csv.DictWriter(f, fieldnames=list(baseline_rows[0].keys()))
                w.writeheader()
                for r in baseline_rows:
                    w.writerow(r)
            print("wrote results/baseline_compare%s.csv (%d rows)" % (SUF, len(baseline_rows)))

    # ---------------- SUMMARY.md ----------------
    L = []
    A = L.append
    A("# QOI Next dict-tiers 基准汇总（自动生成）" + (" — " + tag if tag else ""))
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
      "bpp 含 32 B 头。`hit%` = INDEX / lookups（编码器统计；none 无查找记 0）。")
    A("")

    def matrix(title, ops_list):
        A("## " + title)
        A("")
        A("| 场景 | " + " | ".join(ops_list) + " |")
        A("|---|" + "---:|" * len(ops_list))
        for sid in scen_order:
            cells = []
            for opname in ops_list:
                ops = scen_meta[sid]["ops"].get(opname)
                cells.append(fnum(agg(ops)["mpps"], 1) if ops else "-")
            A("| %s | %s |" % (sid, " | ".join(cells)))
        A("")

    for pol in POLICIES:
        matrix("解码 MP/s（%s；三轮聚合）" % pol, ["dec-%s-%s" % (pol, k) for k in STREAM_ORDER])
        matrix("编码 MP/s（%s；三轮聚合）" % pol, ["enc-%s-%s" % (pol, k) for k in STREAM_ORDER])

    A("## 策略对照：{2,4,5} 相对 {2,4}（同程序同轮）")
    A("")
    A("| 场景 | 流 | bytes {2,4} | bytes {2,4,5} | Δbytes | bpp {2,4} | bpp {2,4,5} | dec MP/s {2,4} | dec MP/s {2,4,5} | enc MP/s {2,4} | enc MP/s {2,4,5} |")
    A("|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for sid in scen_order:
        meta = scen_meta[sid]
        for key in STREAM_ORDER:
            s4 = meta["streams"][("2_4", key)]
            s5 = meta["streams"][("2_4_5", key)]
            d4 = meta["ops"].get("dec-2_4-%s" % key)
            d5 = meta["ops"].get("dec-2_4_5-%s" % key)
            e4 = meta["ops"].get("enc-2_4-%s" % key)
            e5 = meta["ops"].get("enc-2_4_5-%s" % key)
            A("| %s | %s | %d | %d | %+d | %.4f | %.4f | %s | %s | %s | %s |" % (
                sid, key, s4["encoded_bytes"], s5["encoded_bytes"], s5["encoded_bytes"] - s4["encoded_bytes"],
                s4["bps"], s5["bps"],
                fnum(agg(d4)["mpps"], 1) if d4 else "-", fnum(agg(d5)["mpps"], 1) if d5 else "-",
                fnum(agg(e4)["mpps"], 1) if e4 else "-", fnum(agg(e5)["mpps"], 1) if e5 else "-"))
    A("")

    A("## {2,4,5} 关键比值（三轮聚合中位数之比）")
    A("")
    A("| 场景 | bpp h256x2 / none | bpp h256x2 / direct-fast | bpp h256x2 / direct-fnv | dec h256x2 / none | dec h256x2 / direct-fast | enc h256x2 / direct-fast | enc h256x2 / fifo-linear | enc h128 / direct-fast | enc h256 / direct-fast |")
    A("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for sid in scen_order:
        meta = scen_meta[sid]

        def gm(pol, pre, key):
            ops = meta["ops"].get("%s-%s-%s" % (pre, pol, key))
            return agg(ops)["mpps"] if ops else None

        def s5(k):
            return meta["streams"][("2_4_5", k)]

        def ratio(a, b):
            return (a / b) if (a is not None and b) else float("nan")

        A("| %s | %.3f | %.3f | %.3f | %.3f | %.3f | %.3f | %.3f | %.3f | %.3f |" % (
            sid, ratio(s5("fifo-h256x2")["bps"], s5("none")["bps"]), ratio(s5("fifo-h256x2")["bps"], s5("direct-fast")["bps"]),
            ratio(s5("fifo-h256x2")["bps"], s5("direct-fnv")["bps"]),
            ratio(gm("2_4_5", "dec", "fifo-h256x2"), gm("2_4_5", "dec", "none")),
            ratio(gm("2_4_5", "dec", "fifo-h256x2"), gm("2_4_5", "dec", "direct-fast")),
            ratio(gm("2_4_5", "enc", "fifo-h256x2"), gm("2_4_5", "enc", "direct-fast")),
            ratio(gm("2_4_5", "enc", "fifo-h256x2"), gm("2_4_5", "enc", "fifo-linear")),
            ratio(gm("2_4_5", "enc", "fifo-h128"), gm("2_4_5", "enc", "direct-fast")),
            ratio(gm("2_4_5", "enc", "fifo-h256"), gm("2_4_5", "enc", "direct-fast")),
        ))
    A("")

    for pol in POLICIES:
        for kind_title, pre in (("解码", "dec"), ("编码", "enc")):
            A("## %s逐轮中位与 P95（%s）" % (kind_title, pol))
            A("")
            for sid in scen_order:
                meta = scen_meta[sid]
                A("### %s（%s，%dx%d，输入 %d B）" % (sid, meta["kind"], meta["width"], meta["height"], meta["input_bytes"]))
                A("")
                hdr = "| op | bytes | bpp | " + " | ".join("r%d MP/s" % (i + 1) for i in range(nr)) + " | 聚合 MP/s | "
                hdr += " | ".join("r%d P95 µs" % (i + 1) for i in range(nr)) + " | 聚合 P95 µs | instr/B | br-miss/B | TSC cyc/B |"
                A(hdr)
                A("|---|---:|---:|" + "---:|" * nr + "---:|" + "---:|" * nr + "---:|---:|---:|")
                for key in STREAM_ORDER:
                    opname = "%s-%s-%s" % (pre, pol, key)
                    ops = meta["ops"].get(opname)
                    if not ops:
                        continue
                    a = agg(ops)
                    cells = [opname, str(ops[0]["encoded_bytes"]), "%.4f" % ops[0]["bps"]]
                    cells += [fnum(x, 1) for x in a["mpps_rounds"]]
                    cells.append(fnum(a["mpps"], 1))
                    cells += [fnum(x / 1000.0, 1) for x in a["p95_rounds"]]
                    cells.append(fnum(a["p95_ns"] / 1000.0, 1))
                    cells.append(fnum(a["instr_B"], 2))
                    cells.append(fnum(a["br_miss_B"], 5))
                    cells.append(fnum(a["tsc_B"], 3))
                    A("| " + " | ".join(cells) + " |")
                A("")

    A("## 码流字节、标签、命中率与探测统计（来自编码器 stats，各轮相同）")
    A("")
    A("| 场景 | 策略 | 流 | bytes | bpp | D2 | D4 | D5 | RAW | RUN | INDEX | hit% | 探测/查找 | slot 冲突 | stale | 空桶 | 覆写 |")
    A("|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for sid in scen_order:
        meta = scen_meta[sid]
        for pol in POLICIES:
            for key in STREAM_ORDER:
                st = meta["streams"][(pol, key)]
                s = st["stats"]
                lk = s["lookups"]
                ch = s["content_checks"]
                hit = ("%.2f" % (100.0 * s["index"] / lk)) if lk else "-"
                probes = ("%.2f" % (ch / lk)) if lk else "-"
                A("| %s | %s | %s | %d | %.4f | %d | %d | %d | %d | %d | %d | %s | %s | %d | %d | %d | %d |" % (
                    sid, pol, key, st["encoded_bytes"], st["bps"], s["diff2"], s["diff4"], s["diff5"], s["raw"],
                    s["run"], s["index"], hit, probes, s["slot_conflict"], s["stale_entries"], s["empty_misses"], s["overwrites"]))
    A("")
    A("注：lookups = 非 RUN、非 INDEX 的满块数（NONE 不查找，记 0）；探测/查找 = 实际 16 B 内容比较次数/查找；"
      "stale = 桶条目指向的槽当前内容不同（哈希碰撞或 FIFO 回绕后的陈旧索引），全部已由内容比较拒绝；"
      "slot 冲突 = direct 槽有效但内容不同；覆写 = 写入覆盖了有效且内容不同的槽。")
    A("")

    if baseline_rows:
        A("## 与 dict-opt 已有 {2,4} 结果对照（我们的 {2,4} 同程序 vs dict-opt 独立运行）")
        A("")
        A("dict-opt 文件：" + ", ".join("`%s`" % os.path.basename(f) for f in do_files))
        A("")
        A("同程序 {2,4} 的码流字节与编码器 stats 与 dict-opt 全部一致的检查：bytes_equal=%s，stats_equal=%s。" % (
            all(r["bytes_equal"] for r in baseline_rows), all(r["stats_equal"] for r in baseline_rows)))
        A("")
        A("| 场景 | op | 本程序 {2,4} MP/s | dict-opt MP/s | 比 | 本 instr/B | dict-opt instr/B | 本 br-miss/B | dict-opt br-miss/B |")
        A("|---|---|---:|---:|---:|---:|---:|---:|---:|")
        for r in baseline_rows:
            A("| %s | %s | %.1f | %.1f | %.3f | %.2f | %.2f | %.5f | %.5f |" % (
                r["scenario"], r["op"], r["our_mpps"], r["dictopt_mpps"], r["mpps_ratio_ours_over_dictopt"],
                r["our_instr_B"], r["dictopt_instr_B"], r["our_br_miss_B"], r["dictopt_br_miss_B"]))
        A("")
        ratios_m = [r["mpps_ratio_ours_over_dictopt"] for r in baseline_rows if r["mpps_ratio_ours_over_dictopt"]]
        ratios_i = [r["instr_ratio"] for r in baseline_rows if r["instr_ratio"]]
        A("汇总：MP/s 比中位 %.3f（范围 %.3f–%.3f），instr/B 比中位 %.3f（范围 %.3f–%.3f）。注：dict-opt 正式轮 loadavg 0.97–0.99，"
          "本程序轮次的 loadavg 见上；instr/B 更稳定，MP/s 只作同条件参考。" % (
              med(ratios_m) if ratios_m else float("nan"), min(ratios_m) if ratios_m else float("nan"), max(ratios_m) if ratios_m else float("nan"),
              med(ratios_i) if ratios_i else float("nan"), min(ratios_i) if ratios_i else float("nan"), max(ratios_i) if ratios_i else float("nan")))
        A("")

    A("## 文件")
    A("")
    A("- `summary.csv`：每场景每 policy 每 op 一行，含 mpps_r1.. / p95_ns_r1.. / 聚合值 / instr/B / br-miss/B / cycles/B / hit_rate。")
    A("- `streams.csv`：每条流的字节、bpp、标签计数（含 DIFF5）、命中率、探测与碰撞统计。")
    A("- `key_compare.csv`：每场景每 policy 每流的 bytes/bpp + 编解码聚合 MP/s + instr/B + br-miss/B + hit%。")
    A("- `baseline_compare.csv`：{2,4} 同程序结果与 dict-opt 原始轮 JSON 的逐 op 对照。")
    A("- `dict_tiers_bench_round*.json`：原始逐样本 ns/tsc/hw cycles/instr/branches/misses 与完整元数据。")
    A("")
    with open(os.path.join(RES, "SUMMARY%s.md" % SUF), "w", encoding="utf-8") as f:
        f.write("\n".join(L) + "\n")
    print("wrote results/SUMMARY%s.md" % SUF)

    print("\n[decode MP/s aggregated]")
    for sid in scen_order:
        print(" ", sid, {o: round(agg(scen_meta[sid]["ops"][o])["mpps"], 1) for o in DEC_ORDER if o in scen_meta[sid]["ops"]})
    print("[encode MP/s aggregated]")
    for sid in scen_order:
        print(" ", sid, {o: round(agg(scen_meta[sid]["ops"][o])["mpps"], 1) for o in ENC_ORDER if o in scen_meta[sid]["ops"]})
    return 0


if __name__ == "__main__":
    sys.exit(main())
