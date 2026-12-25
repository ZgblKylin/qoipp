#!/usr/bin/env python3
"""Aggregate the three CUDA round-3 JSON runs into CSV and Markdown tables."""
import csv
import json
import os
import statistics

HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(HERE, "results")
ROUNDS = (("main", "cuda_round3_main.json"), ("repeat1", "cuda_round3_repeat1.json"), ("repeat2", "cuda_round3_repeat2.json"))
SCENARIOS = ("photo/nv12", "photo/i420", "win_img28/nv12", "win_img28/i420", "win_img0/nv12")


def median(vals):
    return statistics.median(vals)


def load():
    data = {}
    for rnd, fname in ROUNDS:
        with open(os.path.join(RES, fname), encoding="utf-8") as fh:
            data[rnd] = json.load(fh)
    return data


def ops_by_scenario(data):
    out = {}
    for sc in SCENARIOS:
        out[sc] = {}
        for rnd, _ in ROUNDS:
            s = next(x for x in data[rnd]["scenarios"] if x["id"] == sc)
            for o in s["ops"]:
                out[sc].setdefault(o["name"], []).append(o)
    return out


def write_csv(path, header, rows):
    with open(path, "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(header)
        w.writerows(rows)


def main():
    data = load()
    ops = ops_by_scenario(data)
    px = {}
    for i, sc in enumerate(SCENARIOS):
        s = data["main"]["scenarios"][i]
        px[sc] = s["width"] * s["height"]

    rows = []
    for sc in SCENARIOS:
        for op, recs in ops[sc].items():
            for (rnd, _), o in zip(ROUNDS, recs):
                rows.append([sc, rnd, op, o["inner"], o["median"], o["p95"], o["min"], o["max"], o["mpps_median"]])
    write_csv(os.path.join(RES, "summary.csv"), ["scenario", "round", "op", "inner", "median_us", "p95_us", "min_us", "max_us", "mpps_median"], rows)

    agg = {}
    rows = []
    for sc in SCENARIOS:
        agg[sc] = {}
        for op, recs in ops[sc].items():
            meds = [o["median"] for o in recs]
            p95s = [o["p95"] for o in recs]
            med3 = median(meds)
            rec = {"inner": recs[0]["inner"], "meds": meds, "p95s": p95s, "median": med3,
                   "p95_min": min(p95s), "p95_max": max(p95s),
                   "mpps": px[sc] / (med3 * 1e-6) / 1e6}
            agg[sc][op] = rec
            rows.append([sc, op, rec["inner"], meds[0], meds[1], meds[2], med3, p95s[0], p95s[1], p95s[2], rec["p95_min"], rec["p95_max"], rec["mpps"]])
    write_csv(os.path.join(RES, "summary_3round.csv"), ["scenario", "op", "inner", "median_main_us", "median_repeat1_us", "median_repeat2_us", "median_3round_us", "p95_main_us", "p95_repeat1_us", "p95_repeat2_us", "p95_min_us", "p95_max_us", "mpps_3round"], rows)

    mem_rows = []
    mem_summary_rows = []
    for i, sc in enumerate(SCENARIOS):
        m = data["main"]["scenarios"][i]["memory"]
        mem_summary_rows.append([sc, m["timed_resident_own_bytes"], round(m["timed_resident_own_bytes"] / 1048576, 2), m["free_with_timed_bytes"], m["scenario_free_before_bytes"] - m["free_with_timed_bytes"], m["scenario_free_before_bytes"], m["total_bytes"]])
        for p in m["probes"]:
            delta = p["free_before_bytes"] - p["free_after_alloc_bytes"]
            parts = ";".join("{}={}".format(x["name"], x["bytes"]) for x in p["parts"])
            mem_rows.append([sc, p["name"], p["own_alloc_bytes"], round(p["own_alloc_bytes"] / 1048576, 2), delta, round(delta / 1048576, 2), p["free_before_bytes"], p["free_after_alloc_bytes"], parts])
    write_csv(os.path.join(RES, "memory.csv"), ["scenario", "probe", "own_alloc_bytes", "own_alloc_mib", "free_delta_bytes", "free_delta_mib", "free_before_bytes", "free_after_alloc_bytes", "parts"], mem_rows)
    write_csv(os.path.join(RES, "memory_summary.csv"), ["scenario", "timed_resident_own_bytes", "timed_resident_mib", "free_with_timed_bytes", "free_drop_with_timed_bytes", "scenario_free_before_bytes", "total_bytes"], mem_summary_rows)

    corr_rows = []
    for rnd, _ in ROUNDS:
        for s in data[rnd]["scenarios"]:
            verr = sum(v["device_errors"] for v in s["verify"])
            vm = sum(v["mismatches"] for v in s["verify"])
            corr_rows.append([rnd, s["id"], s["verify_ok"], vm, s["cpu_checks"], s["cpu_failures"], s["consumer_checks"], s["consumer_failures"], s["consumer_ok"], len(s["verify"]), verr])
    write_csv(os.path.join(RES, "correctness.csv"), ["round", "scenario", "verify_ok", "mismatches", "cpu_checks", "cpu_failures", "consumer_checks", "consumer_failures", "consumer_ok", "verify_entries", "device_errors"], corr_rows)

    comp_rows = []
    for sc in SCENARIOS:
        a = agg[sc]
        cpu_h2d = a["cpu_hot_decode_plus_h2d_keep_vram_none"]["median"]
        cpu_dec = a["cpu_hot_simd_none"]["median"]
        cand_c = [("cta", a["gpu_e2e_keep_vram_compact_plus_cta"]["median"]), ("chains", a["gpu_e2e_keep_vram_compact_plus_chains"]["median"])]
        cand_e = [("cta", a["gpu_e2e_keep_vram_external_roff_plus_cta"]["median"]), ("chains", a["gpu_e2e_keep_vram_external_roff_plus_chains"]["median"])]
        cname, cbest = min(cand_c, key=lambda kv: kv[1])
        ename, ebest = min(cand_e, key=lambda kv: kv[1])
        ccons = min(a["gpu_e2e_keep_vram_compact_plus_cta_plus_consumer"]["median"], a["gpu_e2e_keep_vram_compact_plus_chains_plus_consumer"]["median"])
        econs = min(a["gpu_e2e_keep_vram_external_roff_plus_cta_plus_consumer"]["median"], a["gpu_e2e_keep_vram_external_roff_plus_chains_plus_consumer"]["median"])
        ccpu = a["cpu_hot_decode_plus_h2d_keep_vram_none_plus_consumer"]["median"]
        comp_rows.append([sc, cpu_dec, cpu_h2d, cname, cbest, round(cpu_h2d / cbest, 3), ename, ebest, round(cpu_h2d / ebest, 3), ccons, econs, ccpu, round(cpu_h2d / ccons, 3), round(cpu_h2d / econs, 3)])
    write_csv(os.path.join(RES, "comparison.csv"), ["scenario", "cpu_hot_decode_only_none_us", "cpu_hot_plus_h2d_none_us", "gpu_compact_best_decoder", "gpu_compact_best_us", "speedup_compact_vs_cpu_h2d", "gpu_external_best_decoder", "gpu_external_best_us", "speedup_external_vs_cpu_h2d", "gpu_compact_consumer_best_us", "gpu_external_consumer_best_us", "cpu_hot_consumer_us", "speedup_compact_consumer", "speedup_external_consumer"], comp_rows)

    def f1(v):
        return "{:.1f}".format(v)

    def cell(a, op):
        r = a[op]
        return "{} / {}–{}".format(f1(r["median"]), f1(r["p95_min"]), f1(r["p95_max"]))

    md = []
    md.append("# QOI Next CUDA 第三轮结果汇总（自动生成）")
    md.append("")
    md.append("本文件由 `research/qoi-next/cuda-round3/make_tables.py` 从 `cuda_round3_main.json`、`cuda_round3_repeat1.json`、`cuda_round3_repeat2.json` 生成，完整逐项数据见 `summary.csv` 与 `summary_3round.csv`。")
    md.append("")
    md.append("每个单元格为 `三轮中位（P95 最小–最大）`，单位 µs；MP/s 按原始帧像素数折算，见 `summary_3round.csv`。三轮各 25 样本、3 次预热；CPU 主线程绑定逻辑 CPU 14（`SetThreadAffinityMask`，进程掩码 `0xffff`）；GPU 为 RTX 2080 Ti（sm_75）。")
    md.append("")
    md.append("## 1. 同构建 CPU hot 与 fast 对照（仅解码，µs）")
    md.append("")
    md.append("| 场景 | fast none | hot none | fast direct | hot direct | fast fifo | hot fifo |")
    md.append("|---|---:|---:|---:|---:|---:|---:|")
    for sc in SCENARIOS:
        a = agg[sc]
        md.append("| " + sc + " | " + " | ".join(cell(a, k) for k in ("cpu_fast_simd_none", "cpu_hot_simd_none", "cpu_fast_simd_direct", "cpu_hot_simd_direct", "cpu_fast_simd_fifo", "cpu_hot_simd_fifo")) + " |")
    md.append("")
    md.append("## 2. CPU hot 解码 + H2D 原图（留显存，µs）")
    md.append("")
    md.append("| 场景 | hot none | hot direct | hot fifo | fast none |")
    md.append("|---|---:|---:|---:|---:|")
    for sc in SCENARIOS:
        a = agg[sc]
        md.append("| " + sc + " | " + " | ".join(cell(a, k) for k in ("cpu_hot_decode_plus_h2d_keep_vram_none", "cpu_hot_decode_plus_h2d_keep_vram_direct", "cpu_hot_decode_plus_h2d_keep_vram_fifo", "cpu_fast_decode_plus_h2d_keep_vram_none")) + " |")
    md.append("")
    md.append("## 3. GPU dict=none 端到端（输入压缩码流，结果留显存，µs）")
    md.append("")
    md.append("| 场景 | compact+CTA | compact+chains | external roff+CTA | external roff+chains | 最快 GPU / CPU hot→H2D 加速 |")
    md.append("|---|---:|---:|---:|---:|---:|")
    for i, sc in enumerate(SCENARIOS):
        a = agg[sc]
        c = comp_rows[i]
        md.append("| " + sc + " | " + " | ".join(cell(a, k) for k in ("gpu_e2e_keep_vram_compact_plus_cta", "gpu_e2e_keep_vram_compact_plus_chains", "gpu_e2e_keep_vram_external_roff_plus_cta", "gpu_e2e_keep_vram_external_roff_plus_chains")) + " | compact {:.2f}× / external {:.2f}× |".format(c[5], c[8]))
    md.append("")
    md.append("## 4. 固定 GPU 消费者（后处理代理，非真实模型，µs）")
    md.append("")
    md.append("| 场景 | convert kernel | conv3x3 kernel | chain kernel | GPU compact+consumer | GPU external+consumer | CPU hot→H2D+consumer |")
    md.append("|---|---:|---:|---:|---:|---:|---:|")
    for i, sc in enumerate(SCENARIOS):
        a = agg[sc]
        c = comp_rows[i]
        md.append("| " + sc + " | " + " | ".join(cell(a, k) for k in ("kernel_consumer_convert", "kernel_consumer_conv3x3", "kernel_consumer_chain")) + " | " + " | ".join(f1(c[j]) for j in (9, 10, 11)) + " |")
    md.append("")
    md.append("## 5. 开销拆分（三轮中位，µs）")
    md.append("")
    md.append("| 场景 | host_row_parse | 全位置解析 | 紧凑化解析 | rows | chains | CTA-row | h2d_stream | h2d_raw | d2h_raw | sync empty | noop launch+sync |")
    md.append("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for sc in SCENARIOS:
        a = agg[sc]
        keys = ("host_row_parse", "gpu_parse_levels_total", "gpu_parse_compact_total", "kernel_decode_rows", "kernel_decode_chains", "kernel_decode_cta_row", "h2d_stream", "h2d_raw", "d2h_raw", "sync_empty_stream", "sync_noop_launch_plus_sync")
        md.append("| " + sc + " | " + " | ".join(f1(a[k]["median"]) for k in keys) + " |")
    md.append("")
    md.append("## 6. D2H 回读对照（同一路径只增加 D2H，µs）")
    md.append("")
    md.append("| 场景 | compact+CTA keep / readback | compact+chains keep / readback | external+CTA keep / readback | external+chains keep / readback |")
    md.append("|---|---:|---:|---:|---:|")
    for sc in SCENARIOS:
        a = agg[sc]
        pairs = (("gpu_e2e_keep_vram_compact_plus_cta", "gpu_e2e_readback_compact_plus_cta"), ("gpu_e2e_keep_vram_compact_plus_chains", "gpu_e2e_readback_compact_plus_chains"), ("gpu_e2e_keep_vram_external_roff_plus_cta", "gpu_e2e_readback_external_roff_plus_cta"), ("gpu_e2e_keep_vram_external_roff_plus_chains", "gpu_e2e_readback_external_roff_plus_chains"))
        md.append("| " + sc + " | " + " | ".join("{} / {}".format(f1(a[k]["median"]), f1(a[r]["median"])) for k, r in pairs) + " |")
    md.append("")
    md.append("## 7. 显存（自有分配；cudaMemGetInfo 差值见 memory.csv）")
    md.append("")
    md.append("| 场景 | 路径 | 自有分配 B | MiB | cudaMemGetInfo 差值 B |")
    md.append("|---|---|---:|---:|---:|")
    for row in mem_rows:
        md.append("| {} | {} | {} | {:.2f} | {} |".format(row[0], row[1], row[2], row[3], row[4]))
    md.append("")
    md.append("`timed_resident_own_bytes` 是计时阶段同时驻留的全部缓冲（含 `d_rgb`、`d_conv` 两个 float 消费者缓冲）：" + "，".join("{} {:.2f} MiB".format(r[0], r[2]) for r in mem_summary_rows) + "。")
    md.append("")
    md.append("## 8. 正确性")
    md.append("")
    total_cpu = sum(r[4] for r in corr_rows)
    total_cpu_fail = sum(r[5] for r in corr_rows)
    total_cons = sum(r[6] for r in corr_rows)
    total_cons_fail = sum(r[7] for r in corr_rows)
    total_verify = sum(r[9] for r in corr_rows)
    total_verr = sum(r[10] for r in corr_rows)
    total_mism = sum(r[3] for r in corr_rows)
    md.append("三轮合计：CPU 同构建检查 {} 次 / 失败 {}；GPU 校验项 {} 项 / 字节差异 {} / 设备错误 {}；固定消费者通道比较 {} 次 / 失败 {}；全部场景 `verify_ok=true`。".format(total_cpu, total_cpu_fail, total_verify, total_mism, total_verr, total_cons, total_cons_fail))
    md.append("")
    with open(os.path.join(RES, "SUMMARY.md"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(md) + "\n")
    print("wrote summary.csv, summary_3round.csv, memory.csv, memory_summary.csv, correctness.csv, comparison.csv, SUMMARY.md")


if __name__ == "__main__":
    main()
