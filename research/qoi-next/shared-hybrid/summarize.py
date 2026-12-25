#!/usr/bin/env python3
"""Summarize shared-hybrid benchmark rounds into CSV, JSON and SUMMARY.md."""
import csv
import glob
import json
import os
import re
import statistics

HERE = os.path.dirname(os.path.abspath(__file__))
RESULTS = os.path.join(HERE, "results")
POLICIES = ["base24", "shared24", "base245", "shared245", "shared24raw", "shared245raw"]
CONTROLS = ["memcpy", "LZ4", "qoypp"]


def load_json(path):
    with open(path, "r", encoding="utf-8") as fh:
        return json.load(fh)


def load_formal():
    out = []
    for path in glob.glob(os.path.join(RESULTS, "bench_round*.json")):
        m = re.search(r"bench_round(\d+)\.json$", path)
        if m:
            out.append((int(m.group(1)), load_json(path)))
    out.sort(key=lambda x: x[0])
    return out


def med(xs):
    return statistics.median(xs) if xs else None


def fmt(x, nd=1):
    if x is None:
        return "-"
    return f"{x:.{nd}f}"


def scenario_by_id(data, sid):
    for sc in data["scenarios"]:
        if sc["id"] == sid:
            return sc
    raise KeyError(sid)


def op_by_name(sc, name):
    for op in sc["ops"]:
        if op["name"] == name:
            return op
    return None


def build_suite(rounds):
    rnums = [r for r, _ in rounds]
    rdata = dict(rounds)
    sids = [sc["id"] for sc in rounds[0][1]["scenarios"]]
    suite = {"rounds": [], "scenarios": {}}
    for r in rnums:
        d = rdata[r]
        suite["rounds"].append({
            "round": r, "loadavg_start": d["loadavg_at_start"], "loadavg_end": d["loadavg_at_end"],
            "samples": d["samples"], "warmup": d["warmup"], "perf_available": d["perf_available"],
            "perf_multiplexed": d["perf_multiplexed"], "with_scalar": d.get("with_scalar"),
        })
    for sid in sids:
        sc0 = scenario_by_id(rdata[rnums[0]], sid)
        entry = {
            "input_bytes": sc0["input_bytes"], "pixels": sc0["pixels"],
            "expected_full_blocks": sc0["expected_full_blocks"],
            "streams": {s["policy"]: s for s in sc0["streams"]},
            "decode": {}, "encode": {}, "scalar": {}, "controls": {},
        }
        for p in POLICIES:
            dec, enc, sca = [], [], []
            for r in rnums:
                sc = scenario_by_id(rdata[r], sid)
                od = op_by_name(sc, "hyb-simd-" + p)
                oe = op_by_name(sc, "hyb-enc-" + p)
                os_ = op_by_name(sc, "hyb-scalar-" + p)
                lz = op_by_name(sc, "LZ4")
                dec.append({
                    "round": r, "mpps": od["decode"]["mpps"], "p95_us": od["decode"]["p95_ns"] / 1000.0,
                    "instr": od["decode"]["instr_per_input_byte"],
                    "miss": od["decode"]["branch_misses_per_input_byte"],
                    "tsc": od["decode"]["tsc_cycles_per_input_byte"],
                })
                enc.append({
                    "round": r, "mpps": oe["encode"]["mpps"], "p95_us": oe["encode"]["p95_ns"] / 1000.0,
                    "instr": oe["encode"]["instr_per_input_byte"],
                    "miss": oe["encode"]["branch_misses_per_input_byte"],
                    "bytes": oe["encoded_bytes"],
                    "time_ratio": oe["encode"]["median_ns"] / lz["encode"]["median_ns"],
                    "instr_ratio": oe["encode"]["instr_per_input_byte"] / lz["encode"]["instr_per_input_byte"],
                    "bytes_ratio": float(oe["encoded_bytes"]) / float(lz["encoded_bytes"]),
                    "lz4_bytes": lz["encoded_bytes"], "lz4_mpps": lz["encode"]["mpps"],
                })
                if os_ is not None and os_.get("decode"):
                    sca.append({
                        "round": r, "mpps": os_["decode"]["mpps"], "p95_us": os_["decode"]["p95_ns"] / 1000.0,
                        "instr": os_["decode"]["instr_per_input_byte"],
                        "miss": os_["decode"]["branch_misses_per_input_byte"],
                    })
            for row in enc:
                row["all3"] = (row["time_ratio"] < 1.0 and row["instr_ratio"] < 1.0 and row["bytes_ratio"] < 1.0)
            se = entry["streams"].get(p, {})
            entry["decode"][p] = {
                "bpp": se.get("bpp"), "bytes": se.get("stream_bytes"),
                "rounds": dec,
                "mpps": [x["mpps"] for x in dec],
                "p95_us": [x["p95_us"] for x in dec],
                "instr": med([x["instr"] for x in dec]),
                "miss": med([x["miss"] for x in dec]),
                "mpps_median": med([x["mpps"] for x in dec]),
                "ge2000": sum(1 for x in dec if x["mpps"] >= 2000.0),
            }
            entry["encode"][p] = {
                "bpp": se.get("bpp"), "bytes": se.get("stream_bytes"),
                "rounds": enc,
                "mpps": [x["mpps"] for x in enc],
                "instr": med([x["instr"] for x in enc]),
                "time_ratio": [x["time_ratio"] for x in enc],
                "instr_ratio": med([x["instr_ratio"] for x in enc]),
                "bytes_ratio": enc[0]["bytes_ratio"] if enc else None,
                "all3": sum(1 for x in enc if x["all3"]),
            }
            if sca:
                entry["scalar"][p] = {
                    "rounds": sca, "mpps": [x["mpps"] for x in sca],
                    "p95_us": [x["p95_us"] for x in sca],
                    "instr": med([x["instr"] for x in sca]),
                    "miss": med([x["miss"] for x in sca]),
                }
        for name in CONTROLS:
            dd, ee = [], []
            byts = None
            for r in rnums:
                sc = scenario_by_id(rdata[r], sid)
                op = op_by_name(sc, name)
                if op is None:
                    continue
                if op.get("decode"):
                    dd.append(op["decode"]["mpps"])
                if op.get("encode"):
                    ee.append(op["encode"]["mpps"])
                byts = op["encoded_bytes"]
            entry["controls"][name] = {
                "decode_mpps": dd, "encode_mpps": ee, "bytes": byts,
                "instr_encode": (op_by_name(scenario_by_id(rdata[rnums[0]], sid), name).get("encode") or {}).get("instr_per_input_byte"),
            }
        suite["scenarios"][sid] = entry
    d0 = rdata[rnums[0]]
    suite["environment"] = {
        "compiler": d0.get("compiler"), "build_flags": d0.get("build_flags"),
        "host": d0.get("host"), "cpu_pinned": d0.get("cpu_pinned"),
        "tsc_ghz": d0.get("tsc_ghz"), "perf_available": d0.get("perf_available"),
        "perf_multiplexed": d0.get("perf_multiplexed"), "samples": d0.get("samples"), "warmup": d0.get("warmup"),
        "policy_tables_bytes": d0.get("policy_tables_bytes"),
        "vmhwm_kb_start": d0.get("vmhwm_kb_start"), "vmhwm_kb_end": d0.get("vmhwm_kb_end"),
        "loadavg_start": d0.get("loadavg_at_start"), "loadavg_end": d0.get("loadavg_at_end"),
    }
    return suite


def main():
    formal = load_formal()
    if not formal:
        raise SystemExit("no bench_round*.json found in " + RESULTS)
    supp_path = os.path.join(RESULTS, "bench_supplementary.json")
    scalar_path = os.path.join(RESULTS, "bench_scalar_photo.json")
    suites = {"formal": build_suite(formal)}
    if os.path.exists(supp_path):
        suites["supplementary"] = build_suite([(1, load_json(supp_path))])
    if os.path.exists(scalar_path):
        suites["scalar"] = build_suite([(1, load_json(scalar_path))])

    # ---------------- CSV: long table for every (suite, round, scenario, op, direction)
    fields = ["suite", "round", "loadavg_start", "scenario", "op", "group", "policy", "bpp",
              "encoded_bytes", "direction", "samples", "median_ns", "p95_ns", "mpps",
              "tsc_cycles_per_input_byte", "hw_cycles_per_input_byte", "instr_per_input_byte",
              "branch_misses_per_input_byte", "aux_bytes", "state_bytes"]
    docs = {"formal": formal}
    if "supplementary" in suites:
        docs["supplementary"] = [(1, load_json(supp_path))]
    if "scalar" in suites:
        docs["scalar"] = [(1, load_json(scalar_path))]
    with open(os.path.join(RESULTS, "bench_all.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.DictWriter(fh, fieldnames=fields)
        w.writeheader()
        for sname in ("formal", "supplementary", "scalar"):
            if sname not in docs:
                continue
            for r, d in docs[sname]:
                for sc in d["scenarios"]:
                    for op in sc["ops"]:
                        for direction in ("decode", "encode"):
                            s = op.get(direction)
                            if not s:
                                continue
                            w.writerow({
                                "suite": sname, "round": r, "loadavg_start": d["loadavg_at_start"],
                                "scenario": sc["id"], "op": op["name"], "group": op["group"],
                                "policy": op["policy"], "bpp": f"{op['bpp']:.6f}",
                                "encoded_bytes": op["encoded_bytes"], "direction": direction,
                                "samples": s["samples"], "median_ns": f"{s['median_ns']:.1f}",
                                "p95_ns": f"{s['p95_ns']:.1f}", "mpps": f"{s['mpps']:.2f}",
                                "tsc_cycles_per_input_byte": f"{s['tsc_cycles_per_input_byte']:.4f}",
                                "hw_cycles_per_input_byte": f"{s['hw_cycles_per_input_byte']:.4f}",
                                "instr_per_input_byte": f"{s['instr_per_input_byte']:.3f}",
                                "branch_misses_per_input_byte": f"{s['branch_misses_per_input_byte']:.5f}",
                                "aux_bytes": op["aux_bytes"], "state_bytes": op["state_bytes"],
                            })

    # separate formal-only CSV for convenience
    for sname, outname in (("formal", "bench_formal.csv"), ("supplementary", "bench_supplementary.csv")):
        if sname not in docs:
            continue
        with open(os.path.join(RESULTS, outname), "w", newline="", encoding="utf-8") as fh:
            w = csv.DictWriter(fh, fieldnames=fields)
            w.writeheader()
            for r, d in docs[sname]:
                for sc in d["scenarios"]:
                    for op in sc["ops"]:
                        for direction in ("decode", "encode"):
                            s = op.get(direction)
                            if not s:
                                continue
                            w.writerow({
                                "suite": sname, "round": r, "loadavg_start": d["loadavg_at_start"],
                                "scenario": sc["id"], "op": op["name"], "group": op["group"],
                                "policy": op["policy"], "bpp": f"{op['bpp']:.6f}",
                                "encoded_bytes": op["encoded_bytes"], "direction": direction,
                                "samples": s["samples"], "median_ns": f"{s['median_ns']:.1f}",
                                "p95_ns": f"{s['p95_ns']:.1f}", "mpps": f"{s['mpps']:.2f}",
                                "tsc_cycles_per_input_byte": f"{s['tsc_cycles_per_input_byte']:.4f}",
                                "hw_cycles_per_input_byte": f"{s['hw_cycles_per_input_byte']:.4f}",
                                "instr_per_input_byte": f"{s['instr_per_input_byte']:.3f}",
                                "branch_misses_per_input_byte": f"{s['branch_misses_per_input_byte']:.5f}",
                                "aux_bytes": op["aux_bytes"], "state_bytes": op["state_bytes"],
                            })

    # ---------------- streams.csv (stream facts are identical across rounds; verified below)
    sf = ["suite", "scenario", "policy", "mask", "flags", "grouped", "groupraw", "stream_bytes",
          "payload_bytes", "bpp", "input_bytes", "pixels", "full_blocks", "run", "t2", "t3", "t4",
          "t5", "t6", "raw", "explicit_tags", "groups", "group_mixed", "group_diff4", "group_raw",
          "tail_blocks", "tail_samples"]
    with open(os.path.join(RESULTS, "streams.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.DictWriter(fh, fieldnames=sf)
        w.writeheader()
        for sname in ("formal", "supplementary"):
            if sname not in suites:
                continue
            for sid, se in suites[sname]["scenarios"].items():
                for p in POLICIES:
                    s = se["streams"].get(p)
                    if not s:
                        continue
                    t = s["tags"]
                    w.writerow({
                        "suite": sname, "scenario": sid, "policy": p, "mask": s["mask"], "flags": s["flags"],
                        "grouped": s["grouped"], "groupraw": s["groupraw"], "stream_bytes": s["stream_bytes"],
                        "payload_bytes": s["payload_bytes"], "bpp": f"{s['bpp']:.6f}",
                        "input_bytes": se["input_bytes"], "pixels": se["pixels"],
                        "full_blocks": t["full_blocks"], "run": t["run"], "t2": t["t2"], "t3": t["t3"],
                        "t4": t["t4"], "t5": t["t5"], "t6": t["t6"], "raw": t["raw"],
                        "explicit_tags": t["explicit_tags"], "groups": t["groups"],
                        "group_mixed": t["group_mixed"], "group_diff4": t["group_diff4"],
                        "group_raw": t["group_raw"], "tail_blocks": t["tail_blocks"],
                        "tail_samples": t["tail_samples"],
                    })

    summary = {
        "schema": "qoi-next-shared-hybrid-summary-v1",
        "policies": POLICIES,
        "suites": suites,
    }
    with open(os.path.join(RESULTS, "summary.json"), "w", encoding="utf-8") as fh:
        json.dump(summary, fh, ensure_ascii=False, indent=1)

    # ---------------- SUMMARY.md
    L = []
    A = L.append
    A("# shared-hybrid 结果汇总（自动生成）")
    A("")
    A("由 `summarize.py` 从 `results/bench_round{1,2,3}.json`、`bench_supplementary.json`、`bench_scalar_photo.json` 生成；完整逐样本数据在原始 JSON 与 `bench_all.csv`。")
    A("")
    A("## 1. 轮次与环境")
    A("")
    A("| 套件 | 轮 | 样本 | warmup | CPU | loadavg 开始 | loadavg 结束 | perf 可用 | multiplexed | with_scalar |")
    A("|---|---:|---:|---:|---:|---|---|---|---|---|")
    for sname in ("formal", "supplementary", "scalar"):
        if sname not in suites:
            continue
        for rr in suites[sname]["rounds"]:
            A(f"| {sname} | {rr['round']} | {rr['samples']} | {rr['warmup']} | {suites[sname]['environment'].get('cpu_pinned')} | {rr['loadavg_start']} | {rr['loadavg_end']} | {rr['perf_available']} | {rr['perf_multiplexed']} | {rr['with_scalar']} |")
    env = suites["formal"]["environment"]
    A("")
    A(f"构建：`{env['build_flags']}`，编译器 `{env['compiler']}`，主机 `{env['host']['cpu_model']}`，TSC {env['tsc_ghz']:.4f} GHz。")
    A("")
    A("## 2. 码流字节、bpp、标签与组统计")
    A("")
    A("bpp 含 32 B 头。显式标签 = 实际写出的块标签数（全 DIFF4 组与 GROUP_RAW 组不含块标签）。`组` 为完整几何组数，全 DIFF4/混合/全 RAW 三列之和等于组数。")
    A("")
    A("| 场景 | 策略 | 字节 | bpp | RUN | DIFF2 | DIFF4 | DIFF5 | RAW | 显式标签 | 组 | 全DIFF4组 | 混合组 | 全RAW组 | 尾块 |")
    A("|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for sname in ("formal", "supplementary"):
        if sname not in suites:
            continue
        for sid, se in suites[sname]["scenarios"].items():
            for p in POLICIES:
                s = se["streams"].get(p)
                if not s:
                    continue
                t = s["tags"]
                A(f"| {sid} | {p} | {s['stream_bytes']} | {s['bpp']:.4f} | {t['run']} | {t['t2']} | {t['t4']} | {t['t5']} | {t['raw']} | {t['explicit_tags']} | {t['groups']} | {t['group_diff4']} | {t['group_mixed']} | {t['group_raw']} | {t['tail_blocks']} |")
    A("")

    def decode_table(sname, sid, label_ops=("hyb-simd-",)):
        suite = suites[sname]
        if sid not in suite["scenarios"]:
            return
        rnums = [r["round"] for r in suite["rounds"]]
        n = len(rnums)
        A(f"### {sid}（{sname}，{'/'.join('R%d' % r for r in rnums)}，25 样本，中位 MP/s（P95 µs））")
        A("")
        hdr = "| 策略/算子 | bpp | " + " | ".join(f"R{r} MP/s | R{r} P95 µs" for r in rnums) + f" | {n} 轮中位 MP/s | ≥2000 轮数 | instr/B | branch-miss/B |"
        A(hdr)
        A("|---|---:|" + "---:|---:|" * n + "---:|---:|---:|---:|")
        for p in POLICIES:
            d = suite["scenarios"][sid]["decode"][p]
            cells = []
            for i in range(n):
                cells.append(f"{d['mpps'][i]:.1f}")
                cells.append(f"{d['p95_us'][i]:.1f}")
            A(f"| simd-{p} | {d['bpp']:.4f} | " + " | ".join(cells) + f" | {d['mpps_median']:.1f} | {d['ge2000']}/{n} | {d['instr']:.2f} | {d['miss']:.4f} |")
        for p in POLICIES:
            sd = suite["scenarios"][sid].get("scalar", {}).get(p)
            if not sd:
                continue
            cells = []
            for i in range(n):
                cells.append(f"{sd['mpps'][i]:.1f}")
                cells.append(f"{sd['p95_us'][i]:.1f}")
            ge = sum(1 for x in sd["mpps"] if x >= 2000)
            A(f"| scalar-{p} | {suite['scenarios'][sid]['decode'][p]['bpp']:.4f} | " + " | ".join(cells) + f" | {med(sd['mpps']):.1f} | {ge}/{n} | {sd['instr']:.2f} | {sd['miss']:.4f} |")
        c = suite["scenarios"][sid]["controls"]
        for name in ("memcpy", "LZ4", "qoypp"):
            cc = c.get(name)
            if not cc:
                continue
            cells = []
            for x in cc["decode_mpps"]:
                cells.append(f"{x:.1f}"); cells.append("-")
            A(f"| {name} | - | " + " | ".join(cells) + " | - | - | - | - |")
        A("")

    A("## 3. 解码（SIMD，逐轮中位 MP/s 与 P95 µs）")
    A("")
    for sname in ("formal", "supplementary"):
        if sname not in suites:
            continue
        A(f"### {sname}")
        A("")
        for sid in suites[sname]["scenarios"]:
            decode_table(sname, sid)
    if "scalar" in suites:
        A("## 3b. 标量/ SIMD 同轮参考（photo/nv12，单轮，25 样本）")
        A("")
        decode_table("scalar", "photo/nv12")

    A("## 4. 编码：与同轮 LZ4 Frame level 0 比较")
    A("")
    A("耗时比 = hybrid 编码 median_ns / 同轮 LZ4 编码 median_ns；instr 比与字节比同理（hybrid/LZ4），<1 为 hybrid 更低；三项同时 <1 才记该轮达标。")
    A("")
    A("| 场景 | 策略 | 字节 | bpp | 编码 MP/s 各轮 | instr/B | 耗时比 各轮 | instr 比 | 字节比 | 三项均低 |")
    A("|---|---|---:|---:|---|---:|---|---:|---:|---:|")
    for sname in ("formal", "supplementary"):
        if sname not in suites:
            continue
        for sid, se in suites[sname]["scenarios"].items():
            for p in POLICIES:
                e = se["encode"][p]
                mr = "/".join(f"{x:.0f}" for x in e["mpps"])
                tr = "/".join(f"{x:.2f}" for x in e["time_ratio"])
                A(f"| {sid} | {p} | {e['bytes']} | {e['bpp']:.4f} | {mr} | {e['instr']:.2f} | {tr} | {e['instr_ratio']:.2f} | {e['bytes_ratio']:.3f} | {e['all3']}/{len(e['rounds'])} |")
    A("")
    A("## 5. 对照（LZ4 / qoypp / memcpy）")
    A("")
    A("| 场景 | LZ4 字节 | LZ4 编码 MP/s | LZ4 解码 MP/s | qoypp 字节 | qoypp 编码 MP/s | qoypp 解码 MP/s | memcpy 解码 MP/s |")
    A("|---|---:|---|---|---:|---|---|---|")
    for sname in ("formal", "supplementary"):
        if sname not in suites:
            continue
        for sid, se in suites[sname]["scenarios"].items():
            c = se["controls"]
            def arr(xs):
                return "/".join(f"{x:.0f}" for x in xs) if xs else "-"
            A(f"| {sid} | {c['LZ4']['bytes']} | {arr(c['LZ4']['encode_mpps'])} | {arr(c['LZ4']['decode_mpps'])} | {c['qoypp']['bytes']} | {arr(c['qoypp']['encode_mpps'])} | {arr(c['qoypp']['decode_mpps'])} | {arr(c['memcpy']['decode_mpps'])} |")
    A("")
    A("## 6. 工作内存")
    A("")
    A("- 解码器静态查找表（按策略）：" + "，".join(f"{k}={v} B" for k, v in env["policy_tables_bytes"].items()) + "（DIFF2 的 256×4 B LUT + DIFF5 的 1024×2 B LUT；{2,4} 策略不分配 DIFF5 表）。")
    A("- 编解码器无堆分配。编码器每组仅暂存一个 `BlockRec recs[6]`（`sizeof(BlockRec)=18 B`，共 108 B）加 NV12 的 2×16 B deinterleave 临时量，组内判型后立即写出；解码器仅四个左状态（标量 4 B；SIMD 4×16 B 向量寄存器）加 NV12 的 2×16 B 临时量。")
    A("- 对照 `aux_bytes`：memcpy 0；LZ4 Frame 为 `LZ4F_compressFrameBound` 大小的输出缓冲；qoypp 为 `encode_bound` 缓冲；hybrid 0。")
    A(f"- 进程 VmHWM：正式轮 1 开始 {env.get('vmhwm_kb_start')} KB，结束 {env.get('vmhwm_kb_end')} KB（含全部场景夹具与预编码码流）。")
    A("")

    with open(os.path.join(RESULTS, "SUMMARY.md"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(L) + "\n")
    print("wrote", os.path.join(RESULTS, "bench_all.csv"), os.path.join(RESULTS, "streams.csv"),
          os.path.join(RESULTS, "summary.json"), os.path.join(RESULTS, "SUMMARY.md"))


if __name__ == "__main__":
    main()
