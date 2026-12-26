#!/usr/bin/env python3
"""Summarize the round-6 headerless benchmark JSON rounds into CSV/JSON/MD.

Reads research/qoi-next/headerless/results/bench_round{1,2,3}.json and writes
bench_all.csv, streams.csv, summary.json and SUMMARY.md next to them.
"""
import csv
import json
import os
import statistics
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(HERE, "results")
# Optional prefix argument: "quiet" reads quiet_round{1,2,3}.json and writes
# quiet_bench_all.csv / quiet_streams.csv / quiet_summary.json / QUIET_SUMMARY.md.
TAG = sys.argv[1] if len(sys.argv) > 1 else ""
ROUND_FMT = (TAG + "_round%d.json") if TAG else "bench_round%d.json"


def out_name(name):
    if not TAG:
        return name
    if name == "SUMMARY.md":
        return TAG.upper() + "_SUMMARY.md"
    return TAG + "_" + name

SCEN_ORDER = [
    "photo/nv12", "photo/i420", "ui/nv12", "gradient/nv12", "noise/nv12",
    "real/win_img28/nv12", "real/win_img28/i420",
]
DEC_OPS = ["dec-simd-base245", "dec-simd-hl245", "dec-simd-hl245raw",
           "dec-simd-old-shared245", "dec-simd-old-shared245raw"]
ENC_OPS = ["enc-base245", "enc-hl245", "enc-hl245raw", "enc-old-shared245", "enc-old-shared245raw"]
POLICIES = ["base245", "hl245", "hl245raw", "old-shared245", "old-shared245raw"]


def load_rounds():
    rounds = []
    for r in (1, 2, 3):
        p = os.path.join(RES, ROUND_FMT % r)
        if not os.path.exists(p):
            continue
        with open(p, "r", encoding="utf-8") as f:
            rounds.append((r, json.load(f)))
    return rounds


def med(xs):
    xs = [x for x in xs if x is not None]
    return statistics.median(xs) if xs else None


def rnd(x, n=4):
    return None if x is None else round(x, n)


def main():
    rounds = load_rounds()
    if not rounds:
        raise SystemExit("no bench round json found in %s (prefix %r)" % (RES, TAG))

    # ---- bench_all.csv (wide: decode + encode per op) ---------------------
    rows = []
    for r, data in rounds:
        for sc in data["scenarios"]:
            for op in sc["ops"]:
                de = op.get("decode")
                en = op.get("encode")
                rows.append({
                    "round": r, "scenario": sc["id"], "op": op["name"], "group": op["group"],
                    "policy": op["policy"], "bpp": round(op["bpp"], 6),
                    "encoded_bytes": op["encoded_bytes"], "input_bytes": op["input_bytes"],
                    "pixels": op["pixels"], "state_bytes": op["state_bytes"], "aux_bytes": op["aux_bytes"],
                    "dec_mpps": rnd(de["mpps"], 2) if de else "",
                    "dec_p95_us": rnd(de["p95_ns"] / 1000.0, 2) if de else "",
                    "dec_median_us": rnd(de["median_ns"] / 1000.0, 2) if de else "",
                    "dec_instr_per_B": rnd(de["instr_per_input_byte"], 4) if de else "",
                    "dec_branches_per_B": rnd(de["branches_per_input_byte"], 4) if de else "",
                    "dec_branch_misses_per_B": rnd(de["branch_misses_per_input_byte"], 6) if de else "",
                    "dec_hw_cycles_per_B": rnd(de["hw_cycles_per_input_byte"], 4) if de else "",
                    "dec_tsc_per_B": rnd(de["tsc_cycles_per_input_byte"], 4) if de else "",
                    "enc_mpps": rnd(en["mpps"], 2) if en else "",
                    "enc_p95_us": rnd(en["p95_ns"] / 1000.0, 2) if en else "",
                    "enc_median_us": rnd(en["median_ns"] / 1000.0, 2) if en else "",
                    "enc_instr_per_B": rnd(en["instr_per_input_byte"], 4) if en else "",
                    "enc_branch_misses_per_B": rnd(en["branch_misses_per_input_byte"], 6) if en else "",
                    "enc_hw_cycles_per_B": rnd(en["hw_cycles_per_input_byte"], 4) if en else "",
                    "enc_tsc_per_B": rnd(en["tsc_cycles_per_input_byte"], 4) if en else "",
                })
    if rows:
        with open(os.path.join(RES, out_name("bench_all.csv")), "w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
            w.writeheader()
            w.writerows(rows)

    # ---- streams.csv ------------------------------------------------------
    stream_rows = []
    for scid in SCEN_ORDER:
        for r, data in rounds:
            for sc in data["scenarios"]:
                if sc["id"] != scid:
                    continue
                for st in sc["streams"]:
                    tg = st["tags"]
                    stream_rows.append({
                        "round": r, "scenario": scid, "policy": st["policy"],
                        "flags_dec": st["flags"], "flags_hex": "0x%X" % st["flags"],
                        "headerless": int(bool(st.get("headerless"))),
                        "sharedraw": int(bool(st.get("sharedraw"))),
                        "old_group_header": int(bool(st.get("old_group_header"))),
                        "stream_bytes": st["stream_bytes"], "payload_bytes": st["payload_bytes"],
                        "bpp": round(st["bpp"], 6),
                        "full_blocks": tg["full_blocks"], "run": tg["run"], "diff2": tg["t2"],
                        "diff4": tg["t4"], "diff5": tg["t5"], "raw": tg["raw"],
                        "tail_blocks": tg["tail_blocks"], "tail_samples": tg["tail_samples"],
                        "groups": tg["groups"], "group_mixed": tg["group_mixed"],
                        "group_diff4": tg["group_diff4"], "group_raw": tg["group_raw"],
                        "ordinary_tags": tg["ordinary_tags"], "shared_tags": tg["shared_tags"],
                        "total_tags": tg["total_tags"],
                    })
    if stream_rows:
        with open(os.path.join(RES, out_name("streams.csv")), "w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=list(stream_rows[0].keys()))
            w.writeheader()
            w.writerows(stream_rows)

    # ---- per-scenario merged summary --------------------------------------
    scenarios = {}
    for scid in SCEN_ORDER:
        per_round = []
        for r, data in rounds:
            for sc in data["scenarios"]:
                if sc["id"] == scid:
                    per_round.append((r, data, sc))
        if not per_round:
            continue
        first = per_round[0][2]
        entry = {
            "input_bytes": first["input_bytes"], "pixels": first["pixels"],
            "layout": first["layout"], "width": first["width"], "height": first["height"],
            "expected_full_blocks": first["expected_full_blocks"],
            "complete_groups": first["complete_groups"],
            "loadavg": {}, "round_header": {}, "streams": {}, "ops": {},
        }
        for r, data, sc in per_round:
            entry["loadavg"]["r%d" % r] = data.get("loadavg_at_start")
            entry["round_header"]["r%d" % r] = {
                "generated_utc": data.get("generated_utc"), "tsc_ghz": data.get("tsc_ghz"),
                "cpu_pinned": data.get("cpu_pinned"), "sched_getcpu_start": data.get("sched_getcpu_start"),
                "loadavg_at_start": data.get("loadavg_at_start"), "loadavg_at_end": data.get("loadavg_at_end"),
                "perf_multiplexed": data.get("perf_multiplexed_any"),
                "scenario_loadavg_decode": [sc.get("loadavg_before_decode"), sc.get("loadavg_after_decode")],
                "scenario_loadavg_encode": [sc.get("loadavg_before_encode"), sc.get("loadavg_after_encode")],
            }
        for st in first["streams"]:
            entry["streams"][st["policy"]] = {
                "flags": st["flags"], "stream_bytes": st["stream_bytes"],
                "payload_bytes": st["payload_bytes"], "bpp": round(st["bpp"], 6),
                "headerless": bool(st.get("headerless")), "sharedraw": bool(st.get("sharedraw")),
                "old_group_header": bool(st.get("old_group_header")),
                "tags": st["tags"],
            }
        names = []
        for _, _, sc in per_round:
            for op in sc["ops"]:
                if op["name"] not in names:
                    names.append(op["name"])
        for name in names:
            de_acc = {"mpps": [], "p95_us": [], "instr": [], "bmiss": [], "branches": [], "cycles": [], "median_us": []}
            en_acc = {"mpps": [], "p95_us": [], "instr": [], "bmiss": [], "branches": [], "cycles": [], "median_us": []}
            meta = {}
            for r, data, sc in per_round:
                op = next((o for o in sc["ops"] if o["name"] == name), None)
                if op is None:
                    continue
                meta = {"group": op["group"], "policy": op["policy"], "bpp": round(op["bpp"], 6),
                        "encoded_bytes": op["encoded_bytes"], "state_bytes": op["state_bytes"],
                        "aux_bytes": op["aux_bytes"]}
                for key, acc in (("decode", de_acc), ("encode", en_acc)):
                    d = op.get(key)
                    if d and d.get("valid"):
                        acc["mpps"].append(d["mpps"])
                        acc["p95_us"].append(d["p95_ns"] / 1000.0)
                        acc["median_us"].append(d["median_ns"] / 1000.0)
                        acc["instr"].append(d["instr_per_input_byte"])
                        acc["bmiss"].append(d["branch_misses_per_input_byte"])
                        acc["branches"].append(d["branches_per_input_byte"])
                        acc["cycles"].append(d["hw_cycles_per_input_byte"])
            o = dict(meta)
            for key, acc in (("decode", de_acc), ("encode", en_acc)):
                if acc["mpps"]:
                    o[key] = {
                        "rounds": len(acc["mpps"]),
                        "mpps_rounds": [rnd(x, 2) for x in acc["mpps"]],
                        "median_mpps": rnd(med(acc["mpps"]), 2),
                        "p95_us_rounds": [rnd(x, 2) for x in acc["p95_us"]],
                        "median_p95_us": rnd(med(acc["p95_us"]), 2),
                        "median_us_rounds": [rnd(x, 2) for x in acc["median_us"]],
                        "instr_per_B_rounds": [rnd(x, 4) for x in acc["instr"]],
                        "median_instr_per_B": rnd(med(acc["instr"]), 4),
                        "branch_misses_per_B_rounds": [rnd(x, 6) for x in acc["bmiss"]],
                        "median_branch_misses_per_B": rnd(med(acc["bmiss"]), 6),
                        "branches_per_B_rounds": [rnd(x, 4) for x in acc["branches"]],
                        "hw_cycles_per_B_rounds": [rnd(x, 4) for x in acc["cycles"]],
                    }
                else:
                    o[key] = None
            entry["ops"][name] = o
        scenarios[scid] = entry

    summary = {
        "schema": "qoi-next-headerless-summary-v1",
        "rounds": [r for r, _ in rounds],
        "scenarios": scenarios,
        "definitions": {
            "bpp": "8*stream_bytes/pixels, includes the 32 B header",
            "instr_per_B": "perf instructions / raw input frame bytes (1024^2 420 = 1,572,864 B; 3840x2400 = 13,824,000 B)",
            "branch_misses_per_B": "branch-misses / raw input frame bytes",
            "mpps": "pixels / median time (25 samples)",
            "p95_us": "linear-interpolated 95th percentile of 25 samples, microseconds",
            "total_tags": "payload tag bytes consumed = ordinary block tags + one per shared group tag (0x10/0x11); header and raw tails excluded",
            "old-shared245": "round-4 group-header syntax (namespace qnhybrid): group header byte 0x00/0x01/0x02; ordinary_tags = its explicit block tags, group headers are not tags",
        },
    }
    with open(os.path.join(RES, out_name("summary.json")), "w", encoding="utf-8") as f:
        json.dump(summary, f, indent=1, ensure_ascii=False)

    # ---- SUMMARY.md -------------------------------------------------------
    L = []
    A = L.append
    A("# QOI Next 第六轮 headerless 基准汇总（自动生成）" + (" — 低负载 quiet 复测" if TAG == "quiet" else ""))
    A("")
    if TAG:
        A("文件前缀：%s_（输入 %s_round1..3.json）。" % (TAG, TAG))
        A("")
    A("由 summarize.py 从 %s 生成；逐样本原始值见 JSON，逐轮逐算子见 bench_all.csv，码流统计见 streams.csv。" % (ROUND_FMT % 1).replace("1.json", "1..3.json"))
    A("")
    A("指标：bpp=8×码流字节/像素（含 32 B 头）；MP/s=像素数/中位耗时；P95 为 25 样本线性插值；instr/B、branch-miss/B、cycles/B 按原始输入帧字节归一。旧 old-shared245* 为第四轮组头语法的同轮对照。")
    A("")
    for r, data in rounds:
        A("- 第 %d 轮：%s，loadavg 起 %s，毕 %s，TSC %.4f GHz，CPU %s，perf multiplexed=%s" % (
            r, data.get("generated_utc"), data.get("loadavg_at_start"), data.get("loadavg_at_end"),
            data.get("tsc_ghz", 0), data.get("cpu_pinned"), data.get("perf_multiplexed_any")))
    A("")

    A("## 1. 码流字节与 total_tags")
    A("")
    for scid, e in scenarios.items():
        A("### %s（输入 %d B，%d 像素，完整块 %d，完整组 %d）" % (
            scid, e["input_bytes"], e["pixels"], e["expected_full_blocks"], e["complete_groups"]))
        A("")
        A("| 策略 | flags | 码流 B | bpp | 全DIFF4组 | 全RAW组 | 混合组 | 普通标签 | 共享标签 | total_tags | 相对 base245 | 相对旧 shared245 |")
        A("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
        base = e["streams"].get("base245")
        old = e["streams"].get("old-shared245")
        for p in POLICIES:
            st = e["streams"].get(p)
            if st is None:
                continue
            tg = st["tags"]
            db = st["stream_bytes"] - base["stream_bytes"] if base else None
            do = (st["stream_bytes"] - old["stream_bytes"]) if (old and p not in ("base245", "old-shared245")) else None
            A("| %s | 0x%X | %d | %.4f | %d | %d | %d | %d | %d | %d | %s | %s |" % (
                p, st["flags"], st["stream_bytes"], st["bpp"], tg["group_diff4"], tg["group_raw"],
                tg["group_mixed"], tg["ordinary_tags"], tg["shared_tags"], tg["total_tags"],
                ("%+d" % db) if (db is not None and p != "base245") else "-",
                ("%+d" % do) if do is not None else "-"))
        A("")

    A("## 2. 解码（SIMD，25 样本×3 轮）")
    A("")
    for scid, e in scenarios.items():
        A("### %s" % scid)
        A("")
        A("| 算子 | bpp | R1 MP/s（P95 µs） | R2 MP/s（P95 µs） | R3 MP/s（P95 µs） | 中位 MP/s | 中位 P95 µs | instr/B | branch-miss/B | hw cycles/B |")
        A("|---|---:|---|---|---|---:|---:|---:|---:|---:|")
        for name in DEC_OPS + ["memcpy", "LZ4", "qoypp"]:
            o = e["ops"].get(name)
            if not o or not o.get("decode"):
                continue
            d = o["decode"]
            cells = []
            for i in range(3):
                if i < len(d["mpps_rounds"]):
                    cells.append("%.1f（%.1f）" % (d["mpps_rounds"][i], d["p95_us_rounds"][i]))
                else:
                    cells.append("-")
            cyc = d["hw_cycles_per_B_rounds"]
            A("| %s | %.4f | %s | %s | %s | %.1f | %.1f | %.3f | %.5f | %s |" % (
                name, o["bpp"], cells[0], cells[1], cells[2], d["median_mpps"], d["median_p95_us"],
                d["median_instr_per_B"], d["median_branch_misses_per_B"],
                ("%.3f" % med(cyc)) if cyc else "-"))
        A("")

    A("## 3. 编码（25 样本×3 轮；对照同轮 LZ4 Frame level 0）")
    A("")
    for scid, e in scenarios.items():
        A("### %s" % scid)
        A("")
        lz4 = e["ops"].get("LZ4")
        if lz4 and lz4.get("encode"):
            le = lz4["encode"]
            A("LZ4：%d B（%.4f bpp）；instr/B %.3f；编码中位 %s µs" % (
                lz4["encoded_bytes"], lz4["bpp"], le["median_instr_per_B"],
                " / ".join("%.1f" % x for x in le["median_us_rounds"])))
        A("")
        A("| 算子 | bpp | 码流 B | R1/R2/R3 编码 MP/s | 中位 P95 µs | instr/B | branch-miss/B | 耗时比 vs LZ4 | instr 比 | 字节比 | 三项均低轮数 |")
        A("|---|---:|---:|---|---:|---:|---:|---|---:|---:|---:|")
        for name in ENC_OPS:
            o = e["ops"].get(name)
            if not o or not o.get("encode"):
                continue
            d = o["encode"]
            tr = " / ".join("%.2f" % (d["median_us_rounds"][i] / le["median_us_rounds"][i])
                            for i in range(min(len(d["median_us_rounds"]), len(le["median_us_rounds"])))) if lz4 and lz4.get("encode") else "-"
            ir = ("%.2f" % (d["median_instr_per_B"] / le["median_instr_per_B"])) if lz4 and lz4.get("encode") else "-"
            br = ("%.3f" % (o["bpp"] / lz4["bpp"])) if lz4 else "-"
            wins = 0
            if lz4 and lz4.get("encode"):
                for i in range(min(len(d["median_us_rounds"]), len(le["median_us_rounds"]))):
                    if (d["median_us_rounds"][i] < le["median_us_rounds"][i]
                            and d["instr_per_B_rounds"][i] < le["instr_per_B_rounds"][i]
                            and o["encoded_bytes"] < lz4["encoded_bytes"]):
                        wins += 1
            A("| %s | %.4f | %d | %s | %.1f | %.3f | %.5f | %s | %s | %s | %d/3 |" % (
                name, o["bpp"], o["encoded_bytes"],
                " / ".join("%.0f" % x for x in d["mpps_rounds"]), d["median_p95_us"],
                d["median_instr_per_B"], d["median_branch_misses_per_B"], tr, ir, br, wins))
        A("")

    A("## 4. 对照比值（三轮中位数）")
    A("")
    A("| 场景 | hl245/base245 解码吞吐 | hl245/旧shared245 解码吞吐 | hl245 instr/B | base245 instr/B | 旧shared245 instr/B | hl245 branch-miss/B | base245 branch-miss/B | 旧shared245 branch-miss/B |")
    A("|---|---:|---:|---:|---:|---:|---:|---:|---:|")
    for scid, e in scenarios.items():
        hl = e["ops"].get("dec-simd-hl245", {}).get("decode")
        ba = e["ops"].get("dec-simd-base245", {}).get("decode")
        ol = e["ops"].get("dec-simd-old-shared245", {}).get("decode")
        if not (hl and ba and ol):
            continue
        A("| %s | %.3f | %.3f | %.3f | %.3f | %.3f | %.5f | %.5f | %.5f |" % (
            scid, hl["median_mpps"] / ba["median_mpps"], hl["median_mpps"] / ol["median_mpps"],
            hl["median_instr_per_B"], ba["median_instr_per_B"], ol["median_instr_per_B"],
            hl["median_branch_misses_per_B"], ba["median_branch_misses_per_B"], ol["median_branch_misses_per_B"]))
    A("")

    A("## 5. 关键验收")
    A("")
    for scid in ("photo/nv12", "photo/i420"):
        e = scenarios.get(scid)
        if not e:
            continue
        for p in ("hl245", "base245"):
            o = e["ops"].get("dec-simd-" + p)
            if not o:
                continue
            d = o["decode"]
            ok = d["rounds"] == 3 and all(x >= 2000.0 for x in d["mpps_rounds"])
            A("- %s / %s：bpp %.4f（6–7 内：%s）；解码逐轮 %s MP/s；三轮均 ≥2,000：%s" % (
                scid, p, o["bpp"], "是" if 6.0 <= o["bpp"] <= 7.0 else "否",
                " / ".join("%.1f" % x for x in d["mpps_rounds"]), "是" if ok else "否"))
    A("")
    A("## 6. 字节恒等式复核")
    A("")
    A("| 场景 | base245 | hl245 | base245−5×全DIFF4组 | 旧 shared245 | hl245+混合组 | hl245raw |")
    A("|---|---:|---:|---:|---:|---:|---:|")
    for scid, e in scenarios.items():
        s = e["streams"]
        b = s["base245"]["stream_bytes"]
        hl = s["hl245"]["stream_bytes"]
        tg = s["hl245"]["tags"]
        old = s["old-shared245"]["stream_bytes"]
        hr = s["hl245raw"]["stream_bytes"]
        A("| %s | %d | %d | %d | %d | %d | %d |" % (
            scid, b, hl, b - 5 * tg["group_diff4"], old, hl + tg["group_mixed"], hr))
    A("")
    with open(os.path.join(RES, out_name("SUMMARY.md")), "w", encoding="utf-8") as f:
        f.write("\n".join(L) + "\n")
    print("wrote %s (%d rows), %s (%d rows), %s, %s" % (
        out_name("bench_all.csv"), len(rows), out_name("streams.csv"), len(stream_rows),
        out_name("summary.json"), out_name("SUMMARY.md")))


if __name__ == "__main__":
    main()
