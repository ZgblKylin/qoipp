#!/usr/bin/env python3
"""Summarize lean-tiers benchmark rounds into CSV, JSON and SUMMARY.md."""
import csv
import glob
import json
import os
import re
import statistics

HERE = os.path.dirname(os.path.abspath(__file__))
RESULTS = os.path.join(HERE, "results")
POLICIES = ["2_4", "2_3_4", "2_4_5", "2_3_4_5", "full"]


TAG = os.environ.get("QNL_SUMMARY_TAG", "")
ROUND_GLOB = os.environ.get("QNL_ROUND_GLOB", "bench_round*.json")
SUFFIX = ("_" + TAG) if TAG else ""


def load_rounds():
    files = glob.glob(os.path.join(RESULTS, ROUND_GLOB))
    out = []
    for path in files:
        m = re.search(r"(\d+)\.json$", path)
        if not m:
            continue
        with open(path, "r", encoding="utf-8") as f:
            out.append((int(m.group(1)), json.load(f)))
    out.sort(key=lambda x: x[0])
    return out


def med(values):
    return statistics.median(values) if values else None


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


def fmt(x, nd=1):
    if x is None:
        return "-"
    return f"{x:.{nd}f}"


def main():
    rounds = load_rounds()
    if not rounds:
        raise SystemExit("no bench_round*.json found in " + RESULTS)
    rnums = [r for r, _ in rounds]
    rdata = {r: d for r, d in rounds}
    scenarios = [sc["id"] for sc in rounds[0][1]["scenarios"]]

    # ---------- CSV: every (round, scenario, op, direction) row ----------
    csv_path = os.path.join(RESULTS, f"bench_all{SUFFIX}.csv")
    fields = ["round", "loadavg_start", "scenario", "op", "group", "policy", "bpp", "encoded_bytes",
              "direction", "samples", "median_ns", "p95_ns", "mpps", "tsc_cycles_per_input_byte",
              "hw_cycles_per_input_byte", "instr_per_input_byte", "branch_misses_per_input_byte",
              "aux_bytes", "state_bytes"]
    with open(csv_path, "w", newline="", encoding="utf-8") as fh:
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
    summary = {"rounds": [{"round": r, "loadavg_start": rdata[r]["loadavg_at_start"],
                              "loadavg_end": rdata[r]["loadavg_at_end"],
                              "samples": rdata[r]["samples"], "warmup": rdata[r]["warmup"],
                              "perf_available": rdata[r]["perf_available"],
                              "perf_multiplexed": rdata[r]["perf_multiplexed"],
                              "simd_layout": rdata[r]["simd_layout"]} for r in rnums],
               "scenarios": {}}

    for sid in scenarios:
        entry = {"policies": {}, "controls": {}}
        sc0 = scenario_by_id(rdata[rnums[0]], sid)
        # stream facts (identical over rounds)
        entry["input_bytes"] = sc0["input_bytes"]
        entry["pixels"] = sc0["pixels"]
        entry["streams"] = {s["policy"]: {k: s[k] for k in ("policy", "mask", "flags", "stream_bytes", "payload_bytes", "bpp", "tags")} for s in sc0["streams"]}
        for p in POLICIES:
            dec = []
            enc = []
            for r in rnums:
                sc = scenario_by_id(rdata[r], sid)
                od = op_by_name(sc, f"lean-simd-{p}")["decode"]
                oe = op_by_name(sc, f"lean-enc-{p}")["encode"]
                lz = op_by_name(sc, "LZ4")["encode"]
                dec.append({"round": r, "mpps": od["mpps"], "p95_us": od["p95_ns"] / 1000.0,
                            "instr": od["instr_per_input_byte"], "miss": od["branch_misses_per_input_byte"],
                            "tsc": od["tsc_cycles_per_input_byte"]})
                enc.append({"round": r, "mpps": oe["mpps"], "p95_us": oe["p95_ns"] / 1000.0,
                            "instr": oe["instr_per_input_byte"], "miss": oe["branch_misses_per_input_byte"],
                            "bytes": op_by_name(sc, f"lean-enc-{p}")["encoded_bytes"],
                            "time_ratio": oe["median_ns"] / lz["median_ns"],
                            "instr_ratio": oe["instr_per_input_byte"] / lz["instr_per_input_byte"],
                            "bytes_ratio": float(op_by_name(sc, f"lean-enc-{p}")["encoded_bytes"]) / float(op_by_name(sc, "LZ4")["encoded_bytes"]),
                            "lz4_mpps": lz["mpps"], "lz4_bytes": op_by_name(sc, "LZ4")["encoded_bytes"]})
            for row in enc:
                row["all3"] = row["time_ratio"] < 1.0 and row["instr_ratio"] < 1.0 and row["bytes_ratio"] < 1.0
            bpp = float(sc0["streams"][[s["policy"] for s in sc0["streams"]].index(p)]["bpp"])
            entry["policies"][p] = {
                "bpp": bpp,
                "bytes": entry["streams"][p]["stream_bytes"],
                "decode_mpps_rounds": [x["mpps"] for x in dec],
                "decode_p95_us_rounds": [x["p95_us"] for x in dec],
                "decode_instr_per_input_byte": med([x["instr"] for x in dec]),
                "decode_branch_misses_per_input_byte": med([x["miss"] for x in dec]),
                "decode_rounds_ge_2000": sum(1 for x in dec if x["mpps"] >= 2000.0),
                "decode_median_of_round_medians_mpps": med([x["mpps"] for x in dec]),
                "encode_mpps_rounds": [x["mpps"] for x in enc],
                "encode_instr_per_input_byte": med([x["instr"] for x in enc]),
                "encode_time_ratio_rounds": [x["time_ratio"] for x in enc],
                "encode_instr_ratio_rounds": [x["instr_ratio"] for x in enc],
                "encode_bytes_ratio": enc[0]["bytes_ratio"],
                "encode_all3_rounds": sum(1 for x in enc if x["all3"]),
                "encode_all3_flags": [x["all3"] for x in enc],
                "lz4_encode_mpps_rounds": [x["lz4_mpps"] for x in enc],
                "lz4_bytes": enc[0]["lz4_bytes"],
            }
        for name in ("memcpy", "LZ4", "qoypp"):
            dd, ee = [], []
            for r in rnums:
                sc = scenario_by_id(rdata[r], sid)
                op = op_by_name(sc, name)
                if op.get("decode"):
                    dd.append(op["decode"]["mpps"])
                if op.get("encode"):
                    ee.append(op["encode"]["mpps"])
            entry["controls"][name] = {"decode_mpps_rounds": dd, "encode_mpps_rounds": ee,
                                        "bytes": op_by_name(scenario_by_id(rdata[rnums[0]], sid), name)["encoded_bytes"],
                                        "bpp": op_by_name(scenario_by_id(rdata[rnums[0]], sid), name)["bpp"]}
        summary["scenarios"][sid] = entry

    with open(os.path.join(RESULTS, f"summary{SUFFIX}.json"), "w", encoding="utf-8") as fh:
        json.dump(summary, fh, ensure_ascii=False, indent=1)

    # ---------- SUMMARY.md ----------
    L = []
    A = L.append
    A("# lean-tiers 结果汇总（自动生成）")
    A("")
    A(f"由 `summarize.py` 从 `{ROUND_GLOB}` 生成；完整逐样本数据在 JSON/CSV，核心表见 `REPORT.md`。")
    A("")
    A("## 轮次与环境")
    A("")
    A("| 轮 | 样本 | warmup | CPU | loadavg 开始 | loadavg 结束 | perf 可用 | multiplexed | layout |")
    A("|---|---:|---:|---|---|---|---|---|---:|")
    for r in rnums:
        d = rdata[r]
        A(f"| {r} | {d['samples']} | {d['warmup']} | {d['cpu_pinned']} | {d['loadavg_at_start']} | {d['loadavg_at_end']} | {d['perf_available']} | {d['perf_multiplexed']} | {d['simd_layout']} |")
    A("")
    A(f"构建：`{rdata[rnums[0]]['build_flags']}`，编译器 `{rdata[rnums[0]]['compiler']}`，主机 `{rdata[rnums[0]]['host']['cpu_model']}`。")
    A("")
    A("## 1. 码流字节与标签（每场景×策略；bpp 含 32 B 头）")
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
    A("## 2. photo/nv12 解码：逐轮中位与 P95")
    A("")
    hdr = "| 策略 | bpp | " + " | ".join(f"R{r} MP/s | R{r} P95 µs" for r in rnums) + " | 三轮中位 MP/s | ≥2000 轮数 | instr/B | branch-miss/B |"
    A(hdr)
    A("|---|---:|" + "---:|---:|" * len(rnums) + "---:|---:|---:|---:|")
    for p in POLICIES:
        e = summary["scenarios"]["photo/nv12"]
        pe = e["policies"][p]
        cells = []
        for i in range(len(rnums)):
            cells.append(f"{pe['decode_mpps_rounds'][i]:.1f}")
            cells.append(f"{pe['decode_p95_us_rounds'][i]:.1f}")
        A(f"| {p} | {pe['bpp']:.4f} | " + " | ".join(cells) + f" | {pe['decode_median_of_round_medians_mpps']:.1f} | {pe['decode_rounds_ge_2000']}/{len(rnums)} | {pe['decode_instr_per_input_byte']:.2f} | {pe['decode_branch_misses_per_input_byte']:.4f} |")
    A("")
    A("## 3. 全场景 SIMD 解码（逐轮中位 MP/s 与 P95 µs；bpp 含头）")
    A("")
    A("| 场景 | 策略 | bpp | " + " | ".join(f"R{r} MP/s | R{r} P95 µs" for r in rnums) + " | 三轮中位 MP/s | ≥2000 轮数 | instr/B | branch-miss/B |")
    A("|---|---:|---:|" + "---:|---:|" * len(rnums) + "---:|---:|---:|---:|")
    for sid in scenarios:
        e = summary["scenarios"][sid]
        for p in POLICIES:
            pe = e["policies"][p]
            cells = []
            for i in range(len(rnums)):
                cells.append(f"{pe['decode_mpps_rounds'][i]:.1f}")
                cells.append(f"{pe['decode_p95_us_rounds'][i]:.1f}")
            A(f"| {sid} | {p} | {pe['bpp']:.4f} | " + " | ".join(cells) + f" | {pe['decode_median_of_round_medians_mpps']:.1f} | {pe['decode_rounds_ge_2000']}/{len(rnums)} | {pe['decode_instr_per_input_byte']:.2f} | {pe['decode_branch_misses_per_input_byte']:.4f} |")
    A("")
    A("## 4. 编码：三轮中位 MP/s、instr/B 与 LZ4 Frame level 0 同轮比较")
    A("")
    A("耗时比 = lean 编码 median_ns / 同轮 LZ4 编码 median_ns；instr 比与字节比同理，均以 lean/LZ4 表示，<1 表示 lean 更低。三项均低才记该轮该输入编码达标。")
    A("")
    A("| 场景 | 策略 | 字节 | bpp | 编码 MP/s R1/R2/R3 | instr/B | 耗时比 R1/R2/R3 | instr 比 | 字节比 | 三项均低轮数 |")
    A("|---|---|---:|---:|---|---:|---|---:|---:|---:|")
    for sid in scenarios:
        e = summary["scenarios"][sid]
        for p in POLICIES:
            pe = e["policies"][p]
            mr = "/".join(f"{x:.0f}" for x in pe["encode_mpps_rounds"])
            tr = "/".join(f"{x:.2f}" for x in pe["encode_time_ratio_rounds"])
            irr = pe["encode_instr_ratio_rounds"]
            A(f"| {sid} | {p} | {pe['bytes']} | {pe['bpp']:.4f} | {mr} | {pe['encode_instr_per_input_byte']:.2f} | {tr} | {med(irr):.2f} | {pe['encode_bytes_ratio']:.3f} | {pe['encode_all3_rounds']}/{len(rnums)} |")
    A("")
    A("## 5. 对照：LZ4 / qoypp / memcpy（逐轮中位 MP/s）")
    A("")
    A("| 场景 | LZ4 字节 | LZ4 编码 R1/R2/R3 | LZ4 解码 R1/R2/R3 | qoypp 字节 | qoypp 编码 R1/R2/R3 | qoypp 解码 R1/R2/R3 | memcpy 解码 R1/R2/R3 |")
    A("|---|---:|---|---|---:|---|---|---|")
    for sid in scenarios:
        c = summary["scenarios"][sid]["controls"]
        fmt3 = lambda xs: "/".join(f"{x:.0f}" for x in xs) if xs else "-"
        A(f"| {sid} | {c['LZ4']['bytes']} | {fmt3(c['LZ4']['encode_mpps_rounds'])} | {fmt3(c['LZ4']['decode_mpps_rounds'])} | {c['qoypp']['bytes']} | {fmt3(c['qoypp']['encode_mpps_rounds'])} | {fmt3(c['qoypp']['decode_mpps_rounds'])} | {fmt3(c['memcpy']['decode_mpps_rounds'])} |")
    A("")
    A("## 6. 工作内存（来自 JSON 的 state_bytes / aux_bytes）")
    A("")
    d0 = rdata[rnums[0]]
    A("- lean 解码器静态查找表（按策略）：" + "，".join(f"{k}={v} B" for k, v in d0["policy_tables_bytes"].items()) + "。")
    A("- lean 编解码器不分配堆内存；解码器除输出帧外仅使用上述只读表与寄存器/栈临时量；编码器无额外缓冲（输出缓冲由调用方提供）。")
    A("- 对照的额外缓冲（aux_bytes）：memcpy 0；LZ4 Frame 为 `LZ4F_compressFrameBound` 大小的输出缓冲（每场景见 JSON 的 ops[].aux_bytes）；qoypp 为 `encode_bound` 大小的输出缓冲。")
    A(f"- 进程 VmHWM：轮 1 开始 {d0.get('vmhwm_kb_start')} KB，结束 {d0.get('vmhwm_kb_end')} KB。")
    A("")

    # layout ablation
    ablation = []
    for path in sorted(glob.glob(os.path.join(RESULTS, "ablation_layout*_photo_nv12.json"))):
        m = re.search(r"ablation_layout(\d+)_photo_nv12\.json$", path)
        with open(path, "r", encoding="utf-8") as f:
            d = json.load(f)
        sc = d["scenarios"][0]
        row = {"layout": int(m.group(1)), "samples": d["samples"], "loadavg": d["loadavg_at_start"], "mpps": {}, "instr": {}}
        for p in POLICIES:
            op = op_by_name(sc, f"lean-simd-{p}")
            row["mpps"][p] = op["decode"]["mpps"]
            row["instr"][p] = op["decode"]["instr_per_input_byte"]
        ablation.append(row)
    if ablation:
        A("## 7. SIMD 内联布局消融（photo/nv12，15 样本，顺序运行仅作趋势）")
        A("")
        A("layout 0=仅 DIFF4 内联；1=内联 DIFF2/3/4、DIFF5/6 冷路径；2=全部启用档位内联（默认）；3=内联 DIFF4+DIFF3。")
        A("")
        A("| layout | 样本 | loadavg | " + " | ".join(f"{p} MP/s | {p} instr/B" for p in POLICIES) + " |")
        A("|---:|---:|---|---" + "|---:|---:|" * len(POLICIES))
        for row in ablation:
            cells = []
            for p in POLICIES:
                cells.append(f"{row['mpps'][p]:.0f}")
                cells.append(f"{row['instr'][p]:.2f}")
            A(f"| {row['layout']} | {row['samples']} | {row['loadavg']} | " + " | ".join(cells) + " |")
        A("")

    with open(os.path.join(RESULTS, f"SUMMARY{SUFFIX}.md"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(L) + "\n")
    print("wrote", csv_path, os.path.join(RESULTS, f"summary{SUFFIX}.json"), os.path.join(RESULTS, f"SUMMARY{SUFFIX}.md"))


if __name__ == "__main__":
    main()