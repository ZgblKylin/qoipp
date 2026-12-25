#!/usr/bin/env python3
"""Summarize lean-hot benchmark rounds into CSV, JSON and SUMMARY.md.

Reads results/round*.json written by bin/qoi-next-research/build-lean-hot/lean_hot_bench
(override with QNH_ROUND_GLOB).  Writes results/bench_all.csv,
results/decode_summary.csv, results/encode_summary.csv, results/acceptance.csv,
results/summary.json and results/SUMMARY.md.
"""
import csv
import glob
import json
import os
import re
import statistics

HERE = os.path.dirname(os.path.abspath(__file__))
RESULTS = os.path.join(HERE, "results")
POLICIES = ["2_4", "2_3_4", "2_4_5", "2_3_4_5", "full"]
FOCUS = ["2_4_5", "2_4"]
GLOB = os.environ.get("QNH_ROUND_GLOB", "round*.json")
TAG = os.environ.get("QNH_SUMMARY_TAG", "")
SUFFIX = ("_" + TAG) if TAG else ""


def load_rounds():
    out = []
    for path in sorted(glob.glob(os.path.join(RESULTS, GLOB))):
        m = re.search(r"(\d+)\.json$", path)
        if not m:
            continue
        with open(path, "r", encoding="utf-8") as f:
            out.append((int(m.group(1)), json.load(f)))
    out.sort(key=lambda x: x[0])
    return out


def med(xs):
    return statistics.median(xs) if xs else None


def fmt(x, nd=1):
    return "-" if x is None else f"{x:.{nd}f}"


def scenario_by_id(data, sid):
    for sc in data["scenarios"]:
        if sc["id"] == sid:
            return sc
    return None


def op_by_name(sc, name):
    for op in sc["ops"]:
        if op["name"] == name:
            return op
    return None


def main():
    rounds = load_rounds()
    if not rounds:
        raise SystemExit("no round JSON found: " + os.path.join(RESULTS, GLOB))
    rnums = [r for r, _ in rounds]
    rdata = {r: d for r, d in rounds}
    scenarios = [sc["id"] for sc in rounds[0][1]["scenarios"]]
    nr = len(rnums)

    # ---------- every row ----------
    fields = ["round", "loadavg_start", "scenario", "op", "group", "policy", "bpp", "encoded_bytes",
              "direction", "samples", "median_ns", "p95_ns", "mpps", "tsc_cycles_per_input_byte",
              "hw_cycles_per_input_byte", "instr_per_input_byte", "branch_misses_per_input_byte",
              "aux_bytes", "state_bytes"]
    with open(os.path.join(RESULTS, "bench_all" + SUFFIX + ".csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.DictWriter(fh, fieldnames=fields)
        w.writeheader()
        for r in rnums:
            d = rdata[r]
            for sc in d["scenarios"]:
                for op in sc["ops"]:
                    for direction in ("decode", "encode"):
                        s = op.get(direction)
                        if not s:
                            continue
                        w.writerow({
                            "round": r, "loadavg_start": d["loadavg_at_start"], "scenario": sc["id"],
                            "op": op["name"], "group": op["group"], "policy": op["policy"],
                            "bpp": f"{op['bpp']:.6f}", "encoded_bytes": op["encoded_bytes"],
                            "direction": direction, "samples": s["samples"],
                            "median_ns": f"{s['median_ns']:.1f}", "p95_ns": f"{s['p95_ns']:.1f}",
                            "mpps": f"{s['mpps']:.2f}",
                            "tsc_cycles_per_input_byte": f"{s['tsc_cycles_per_input_byte']:.4f}",
                            "hw_cycles_per_input_byte": f"{s['hw_cycles_per_input_byte']:.4f}",
                            "instr_per_input_byte": f"{s['instr_per_input_byte']:.3f}",
                            "branch_misses_per_input_byte": f"{s['branch_misses_per_input_byte']:.5f}",
                            "aux_bytes": op["aux_bytes"], "state_bytes": op["state_bytes"],
                        })

    # ---------- aggregates ----------
    summary = {"rounds": [], "scenarios": {}}
    for r in rnums:
        d = rdata[r]
        summary["rounds"].append({
            "round": r, "file": f"round{r}.json", "loadavg_start": d["loadavg_at_start"],
            "loadavg_end": d["loadavg_at_end"], "samples": d["samples"], "warmup": d["warmup"],
            "cpu_pinned": d["cpu_pinned"], "perf_available": d["perf_available"],
            "perf_multiplexed": d.get("perf_multiplexed_any", d["perf_multiplexed"]),
            "simd_layout": d["simd_layout"], "compiler": d["compiler"],
            "build_flags": d["build_flags"], "host": d["host"], "tsc_ghz": d["tsc_ghz"],
        })

    dec_rows, enc_rows, acc_rows = [], [], []
    for sid in scenarios:
        sc0 = scenario_by_id(rdata[rnums[0]], sid)
        entry = {"input_bytes": sc0["input_bytes"], "pixels": sc0["pixels"],
                 "streams": {s["policy"]: {k: s[k] for k in ("policy", "mask", "flags", "stream_bytes", "payload_bytes", "bpp", "tags")} for s in sc0["streams"]},
                 "decode": {}, "encode": {}, "controls": {}}
        for p in POLICIES:
            dec, ref, enc = [], [], []
            for r in rnums:
                sc = scenario_by_id(rdata[r], sid)
                od = op_by_name(sc, f"leanthot-simd-{p}")["decode"]
                orf = op_by_name(sc, f"leantiers-simd-{p}")["decode"]
                oe = op_by_name(sc, f"leanthot-enc-{p}")["encode"]
                lz = op_by_name(sc, "LZ4")["encode"]
                ob = op_by_name(sc, f"leanthot-enc-{p}")
                lb = op_by_name(sc, "LZ4")
                dec.append({"round": r, "mpps": od["mpps"], "p95_us": od["p95_ns"] / 1000.0,
                            "instr": od["instr_per_input_byte"], "miss": od["branch_misses_per_input_byte"],
                            "tsc": od["tsc_cycles_per_input_byte"]})
                ref.append({"round": r, "mpps": orf["mpps"], "p95_us": orf["p95_ns"] / 1000.0,
                            "instr": orf["instr_per_input_byte"], "miss": orf["branch_misses_per_input_byte"],
                            "tsc": orf["tsc_cycles_per_input_byte"]})
                enc.append({"round": r, "mpps": oe["mpps"], "p95_us": oe["p95_ns"] / 1000.0,
                            "instr": oe["instr_per_input_byte"], "miss": oe["branch_misses_per_input_byte"],
                            "bytes": ob["encoded_bytes"],
                            "time_ratio": oe["median_ns"] / lz["median_ns"],
                            "instr_ratio": oe["instr_per_input_byte"] / lz["instr_per_input_byte"],
                            "bytes_ratio": float(ob["encoded_bytes"]) / float(lb["encoded_bytes"]),
                            "lz4_mpps": lz["mpps"], "lz4_instr": lz["instr_per_input_byte"],
                            "lz4_bytes": lb["encoded_bytes"],
                            "lz4_p95_us": lz["p95_ns"] / 1000.0})
            for row in enc:
                row["all3"] = row["time_ratio"] < 1.0 and row["instr_ratio"] < 1.0 and row["bytes_ratio"] < 1.0
            st = entry["streams"][p]
            bpp = float(st["bpp"])
            hot_m = [x["mpps"] for x in dec]
            ref_m = [x["mpps"] for x in ref]
            speedup = [a / b for a, b in zip(hot_m, ref_m)]
            de = {
                "bpp": bpp, "bytes": st["stream_bytes"],
                "mpps_rounds": hot_m, "p95_us_rounds": [x["p95_us"] for x in dec],
                "instr_rounds": [x["instr"] for x in dec], "miss_rounds": [x["miss"] for x in dec],
                "ge2000_rounds": sum(1 for x in hot_m if x >= 2000.0),
                "median_of_round_medians_mpps": med(hot_m), "min_round_mpps": min(hot_m),
                "instr_per_input_byte": med([x["instr"] for x in dec]),
                "branch_misses_per_input_byte": med([x["miss"] for x in dec]),
                "ref_mpps_rounds": ref_m, "ref_p95_us_rounds": [x["p95_us"] for x in ref],
                "ref_instr_per_input_byte": med([x["instr"] for x in ref]),
                "ref_branch_misses_per_input_byte": med([x["miss"] for x in ref]),
                "ref_ge2000_rounds": sum(1 for x in ref_m if x >= 2000.0),
                "speedup_rounds": speedup, "median_speedup": med(speedup),
                "instr_ratio_ref_over_hot": med([x["instr"] for x in ref]) / med([x["instr"] for x in dec]),
            }
            de["meets_6_7_bpp"] = 6.0 <= bpp <= 7.0
            de["pass_all_rounds_ge2000_and_6_7bpp"] = bool(de["meets_6_7_bpp"] and de["ge2000_rounds"] == nr)
            entry["decode"][p] = de
            entry["encode"][p] = {
                "bytes": st["stream_bytes"], "bpp": bpp,
                "mpps_rounds": [x["mpps"] for x in enc], "p95_us_rounds": [x["p95_us"] for x in enc],
                "instr_per_input_byte": med([x["instr"] for x in enc]),
                "branch_misses_per_input_byte": med([x["miss"] for x in enc]),
                "time_ratio_rounds": [x["time_ratio"] for x in enc],
                "instr_ratio_rounds": [x["instr_ratio"] for x in enc],
                "bytes_ratio": enc[0]["bytes_ratio"],
                "all3_rounds": sum(1 for x in enc if x["all3"]),
                "all3_flags": [x["all3"] for x in enc],
                "lz4_encode_mpps_rounds": [x["lz4_mpps"] for x in enc],
                "lz4_encode_instr_per_input_byte": med([x["lz4_instr"] for x in enc]),
                "lz4_bytes": enc[0]["lz4_bytes"],
            }
            dec_rows.append({"scenario": sid, "policy": p, "bytes": st["stream_bytes"], "bpp": f"{bpp:.4f}",
                             "mpps_rounds": "|".join(f"{x:.1f}" for x in hot_m),
                             "p95_us_rounds": "|".join(f"{x:.1f}" for x in de["p95_us_rounds"]),
                             "ge2000_rounds": de["ge2000_rounds"],
                             "median_of_round_medians_mpps": f"{de['median_of_round_medians_mpps']:.1f}",
                             "min_round_mpps": f"{de['min_round_mpps']:.1f}",
                             "instr_per_B": f"{de['instr_per_input_byte']:.3f}",
                             "branch_miss_per_B": f"{de['branch_misses_per_input_byte']:.5f}",
                             "ref_mpps_rounds": "|".join(f"{x:.1f}" for x in ref_m),
                             "ref_instr_per_B": f"{de['ref_instr_per_input_byte']:.3f}",
                             "ref_branch_miss_per_B": f"{de['ref_branch_misses_per_input_byte']:.5f}",
                             "speedup_rounds": "|".join(f"{x:.3f}" for x in speedup),
                             "median_speedup": f"{de['median_speedup']:.3f}",
                             "meets_6_7_bpp": de["meets_6_7_bpp"],
                             "pass_all_rounds": de["pass_all_rounds_ge2000_and_6_7bpp"]})
            enc_rows.append({"scenario": sid, "policy": p, "bytes": st["stream_bytes"], "bpp": f"{bpp:.4f}",
                             "enc_mpps_rounds": "|".join(f"{x:.1f}" for x in entry["encode"][p]["mpps_rounds"]),
                             "enc_instr_per_B": f"{entry['encode'][p]['instr_per_input_byte']:.3f}",
                             "time_ratio_vs_LZ4_rounds": "|".join(f"{x:.3f}" for x in entry["encode"][p]["time_ratio_rounds"]),
                             "instr_ratio_vs_LZ4_rounds": "|".join(f"{x:.3f}" for x in entry["encode"][p]["instr_ratio_rounds"]),
                             "bytes_ratio_vs_LZ4": f"{entry['encode'][p]['bytes_ratio']:.4f}",
                             "all3_rounds": entry["encode"][p]["all3_rounds"],
                             "lz4_bytes": entry["encode"][p]["lz4_bytes"],
                             "lz4_enc_mpps_rounds": "|".join(f"{x:.1f}" for x in entry["encode"][p]["lz4_encode_mpps_rounds"]),
                             "lz4_enc_instr_per_B": f"{entry['encode'][p]['lz4_encode_instr_per_input_byte']:.3f}"})
        for name in ("memcpy", "LZ4", "qoypp"):
            dd, ee, instr_d, instr_e, p95d, bpp = [], [], [], [], [], 0.0
            for r in rnums:
                sc = scenario_by_id(rdata[r], sid)
                op = op_by_name(sc, name)
                if op.get("decode"):
                    dd.append(op["decode"]["mpps"]); instr_d.append(op["decode"]["instr_per_input_byte"]); p95d.append(op["decode"]["p95_ns"] / 1000.0)
                if op.get("encode"):
                    ee.append(op["encode"]["mpps"]); instr_e.append(op["encode"]["instr_per_input_byte"])
                bpp = op["bpp"]
            op0 = op_by_name(scenario_by_id(rdata[rnums[0]], sid), name)
            entry["controls"][name] = {"decode_mpps_rounds": dd, "encode_mpps_rounds": ee,
                                       "decode_instr_per_input_byte": med(instr_d),
                                       "encode_instr_per_input_byte": med(instr_e),
                                       "bytes": op0["encoded_bytes"], "bpp": op0["bpp"]}
        summary["scenarios"][sid] = entry
        for p in FOCUS:
            de = entry["decode"][p]
            acc_rows.append({"scenario": sid, "policy": p, "bytes": de["bytes"], "bpp": f"{de['bpp']:.4f}",
                             "mpps_rounds": "|".join(f"{x:.1f}" for x in de["mpps_rounds"]),
                             "ge2000_rounds": de["ge2000_rounds"],
                             "min_round_mpps": f"{de['min_round_mpps']:.1f}",
                             "instr_per_B": f"{de['instr_per_input_byte']:.3f}",
                             "branch_miss_per_B": f"{de['branch_misses_per_input_byte']:.5f}",
                             "leantiers_mpps_rounds": "|".join(f"{x:.1f}" for x in de["ref_mpps_rounds"]),
                             "median_speedup": f"{de['median_speedup']:.3f}",
                             "meets_6_7_bpp": de["meets_6_7_bpp"],
                             "pass_all_rounds_ge2000_and_6_7bpp": de["pass_all_rounds_ge2000_and_6_7bpp"]})

    with open(os.path.join(RESULTS, "summary" + SUFFIX + ".json"), "w", encoding="utf-8") as fh:
        json.dump(summary, fh, ensure_ascii=False, indent=1)
    for name, rows in (("decode_summary.csv", dec_rows), ("encode_summary.csv", enc_rows), ("acceptance.csv", acc_rows)):
        with open(os.path.join(RESULTS, name[:-4] + SUFFIX + ".csv"), "w", newline="", encoding="utf-8") as fh:
            w = csv.DictWriter(fh, fieldnames=list(rows[0].keys()))
            w.writeheader()
            w.writerows(rows)

    # ---------- SUMMARY.md ----------
    L = []
    A = L.append
    A("# lean-hot 结果汇总（自动生成）")
    A("")
    A(f"由 `summarize.py` 从 `{GLOB}` 生成（{nr} 轮）；完整逐样本数据在 JSON/CSV，报告解读见 `REPORT.md`。")
    A("")
    A("## 0. 轮次与环境")
    A("")
    A("| 轮 | 样本 | warmup | CPU | loadavg 开始 | loadavg 结束 | perf 可用 | multiplexed | layout |")
    A("|---|---:|---:|---|---|---|---|---|---:|")
    for r in rnums:
        d = rdata[r]
        A(f"| {r} | {d['samples']} | {d['warmup']} | {d['cpu_pinned']} | {d['loadavg_at_start']} | {d['loadavg_at_end']} | {d['perf_available']} | {d.get('perf_multiplexed_any', d['perf_multiplexed'])} | {d['simd_layout']} |")
    A("")
    d0 = rdata[rnums[0]]
    A(f"构建：`{d0['build_flags']}`，编译器 `{d0['compiler']}`，主机 `{d0['host']['cpu_model']}`，TSC {d0['tsc_ghz']:.4f} GHz。")
    A("")
    A("## 1. 码流字节与标签（bpp 含 32 B 头；码流所有轮相同）")
    A("")
    A("| 场景 | 策略 | 字节 | bpp | T2 | T3 | T4 | T5 | T6 | RAW | RUN |")
    A("|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for sid in scenarios:
        e = summary["scenarios"][sid]
        for p in POLICIES:
            s = e["streams"][p]
            t = s["tags"]
            A(f"| {sid} | {p} | {s['stream_bytes']} | {s['bpp']:.4f} | {t['t2']} | {t['t3']} | {t['t4']} | {t['t5']} | {t['t6']} | {t['raw']} | {t['run']} |")
    A("")
    A("## 2. 主候选 {2,4,5} 与对照 {2,4}：热解码 vs lean-tiers 原版（同程序同轮）")
    A("")
    hdr = f"| 场景 | 策略 | bpp | 字节 | " + " | ".join(f"热 R{r} MP/s | 热 R{r} P95 µs" for r in rnums) + " | ≥2000 轮数 | 中位 MP/s | instr/B | branch-miss/B | " + " | ".join(f"原版 R{r} MP/s" for r in rnums) + " | 原版 instr/B | 加速比(各轮) | 加速比中位 |"
    A(hdr)
    A("|---|---|---:|---:|" + "---:|---:|" * nr + "---:|---:|---:|---:|" + "---:|" * nr + "---:|---|---:|")
    for sid in scenarios:
        e = summary["scenarios"][sid]
        for p in FOCUS:
            de = e["decode"][p]
            cells = []
            for i in range(nr):
                cells.append(f"{de['mpps_rounds'][i]:.1f}")
                cells.append(f"{de['p95_us_rounds'][i]:.1f}")
            refcells = [f"{x:.1f}" for x in de["ref_mpps_rounds"]]
            sp = "/".join(f"{x:.2f}" for x in de["speedup_rounds"])
            A(f"| {sid} | {p} | {de['bpp']:.4f} | {de['bytes']} | " + " | ".join(cells) + f" | {de['ge2000_rounds']}/{nr} | {de['median_of_round_medians_mpps']:.1f} | {de['instr_per_input_byte']:.2f} | {de['branch_misses_per_input_byte']:.4f} | " + " | ".join(refcells) + f" | {de['ref_instr_per_input_byte']:.2f} | {sp} | {de['median_speedup']:.2f}× |")
    A("")
    A("## 3. 全策略解码（热解码；bpp 含头）")
    A("")
    A("| 场景 | 策略 | bpp | " + " | ".join(f"R{r} MP/s | R{r} P95 µs" for r in rnums) + " | 中位 MP/s | ≥2000 轮数 | instr/B | branch-miss/B | 原版中位 MP/s | 加速比中位 |")
    A("|---|---|---:|" + "---:|---:|" * nr + "---:|---:|---:|---:|---:|---:|")
    for sid in scenarios:
        e = summary["scenarios"][sid]
        for p in POLICIES:
            de = e["decode"][p]
            cells = []
            for i in range(nr):
                cells.append(f"{de['mpps_rounds'][i]:.1f}")
                cells.append(f"{de['p95_us_rounds'][i]:.1f}")
            refmed = med(de["ref_mpps_rounds"])
            A(f"| {sid} | {p} | {de['bpp']:.4f} | " + " | ".join(cells) + f" | {de['median_of_round_medians_mpps']:.1f} | {de['ge2000_rounds']}/{nr} | {de['instr_per_input_byte']:.2f} | {de['branch_misses_per_input_byte']:.4f} | {refmed:.1f} | {de['median_speedup']:.2f}× |")
    A("")
    A("## 4. 编码：lean-hot 编码器（=lean-tiers 原版）对同轮 LZ4 Frame level 0")
    A("")
    A("耗时比 = lean 编码 median_ns / 同轮 LZ4 编码 median_ns；instr 比与字节比同理，均以 lean/LZ4 表示，<1 表示 lean 更低。三项均低才记该轮该输入编码达标。")
    A("")
    A("| 场景 | 策略 | 字节 | bpp | 编码 MP/s 各轮 | instr/B | 耗时比各轮 | instr 比各轮 | 字节比 | 三项均低轮数 | LZ4 字节 | LZ4 编码 instr/B |")
    A("|---|---|---:|---:|---|---:|---|---|---:|---:|---:|---:|")
    for sid in scenarios:
        e = summary["scenarios"][sid]
        for p in POLICIES:
            pe = e["encode"][p]
            mr = "/".join(f"{x:.0f}" for x in pe["mpps_rounds"])
            tr = "/".join(f"{x:.2f}" for x in pe["time_ratio_rounds"])
            irr = "/".join(f"{x:.2f}" for x in pe["instr_ratio_rounds"])
            A(f"| {sid} | {p} | {pe['bytes']} | {pe['bpp']:.4f} | {mr} | {pe['instr_per_input_byte']:.2f} | {tr} | {irr} | {pe['bytes_ratio']:.3f} | {pe['all3_rounds']}/{nr} | {pe['lz4_bytes']} | {pe['lz4_encode_instr_per_input_byte']:.2f} |")
    A("")
    A("## 5. 对照：LZ4 / qoypp / memcpy（各轮中位 MP/s 与同轮字节）")
    A("")
    A("| 场景 | LZ4 字节 | LZ4 编码各轮 | LZ4 解码各轮 | qoypp 字节 | qoypp 编码各轮 | qoypp 解码各轮 | memcpy 解码各轮 | LZ4 解码 instr/B |")
    A("|---|---:|---|---|---:|---|---|---|---:|")
    for sid in scenarios:
        c = summary["scenarios"][sid]["controls"]
        f3 = lambda xs: "/".join(f"{x:.0f}" for x in xs) if xs else "-"
        A(f"| {sid} | {c['LZ4']['bytes']} | {f3(c['LZ4']['encode_mpps_rounds'])} | {f3(c['LZ4']['decode_mpps_rounds'])} | {c['qoypp']['bytes']} | {f3(c['qoypp']['encode_mpps_rounds'])} | {f3(c['qoypp']['decode_mpps_rounds'])} | {f3(c['memcpy']['decode_mpps_rounds'])} | {fmt(c['LZ4']['decode_instr_per_input_byte'], 2)} |")
    A("")
    A("## 6. 工作内存（来自 JSON 的 state_bytes / aux_bytes）")
    A("")
    A("- lean-hot 解码器静态查找表（按策略，同 lean-tiers）：" + "，".join(f"{k}={v} B" for k, v in d0["policy_tables_bytes"].items()) + "。")
    A("- 解码器不分配堆内存；除输出帧外仅使用上述只读表与寄存器/栈临时量；编码器无额外缓冲（输出缓冲由调用方提供）。")
    A("- 对照的额外缓冲（aux_bytes）：memcpy 0；LZ4 Frame 为 `LZ4F_compressFrameBound` 大小的输出缓冲；qoypp 为 `encode_bound` 大小的输出缓冲。")
    A(f"- 进程 VmHWM：轮 1 开始 {d0.get('vmhwm_kb_start')} KB，结束 {d0.get('vmhwm_kb_end')} KB。")
    A("")
    with open(os.path.join(RESULTS, "SUMMARY" + SUFFIX + ".md"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(L) + "\n")
    print("wrote summary.json, SUMMARY.md, bench_all.csv, decode_summary.csv, encode_summary.csv, acceptance.csv ->", RESULTS)


if __name__ == "__main__":
    main()
