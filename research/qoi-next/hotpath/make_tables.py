#!/usr/bin/env python3
"""Generate SUMMARY.md tables for the QOI Next hot-path report.

Reads results/hotpath_bench_o2_sse2*.json (main + repeats) and, when present,
../fastpath/results/bench_o2_sse2.json as the published fastpath reference.
"""
import glob
import json
import os
import statistics

HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(HERE, "results")
OUT = os.path.join(RES, "SUMMARY.md")
OLD = os.path.join(HERE, "..", "fastpath", "results", "bench_o2_sse2.json")

TAGS = ["run", "index", "diff2", "diff4", "raw"]


def load_runs():
    files = [os.path.join(RES, "hotpath_bench_o2_sse2.json")]
    files += sorted(glob.glob(os.path.join(RES, "hotpath_bench_o2_sse2_repeat*.json")))
    runs = []
    for f in files:
        if os.path.exists(f):
            runs.append((os.path.basename(f), json.load(open(f))))
    return runs


def ops_of(scn, name):
    for o in scn["ops"]:
        if o["name"] == name:
            return o
    return None


def main():
    runs = load_runs()
    if not runs:
        raise SystemExit("no result json")
    ids = [s["id"] for s in runs[0][1]["scenarios"]]
    old = json.load(open(OLD)) if os.path.exists(OLD) else None
    old_by = {}
    if old:
        for s in old["scenarios"]:
            old_by[s["id"]] = s
    L = []
    A = L.append
    A("# QOI Next hot-path 自动汇总表")
    A("")
    A("由 make_tables.py 从 results JSON 生成，勿手改。")
    A("")
    A("## 1. 运行信息")
    A("")
    A("| run | generated_utc | loadavg at start | loadavg at end | samples | cpu_pinned | tsc_ghz |")
    A("| --- | --- | --- | --- | ---: | ---: | ---: |")
    for fn, r in runs:
        A("| %s | %s | %s | %s | %d | %s | %.4f |" % (
            fn, r.get("generated_utc", "?"), r.get("loadavg_at_start", "?"),
            r.get("loadavg_at_end", "?"), r.get("samples", -1),
            r.get("cpu_pinned", "?"), r.get("tsc_ghz", 0)))
    r0 = runs[0][1]
    A("")
    A("compiler: %s; build_flags: %s" % (r0.get("compiler"), r0.get("build_flags")))
    A("")
    A("## 2. 场景、bpp 与标签分布（主码流，首轮 JSON）")
    A("")
    A("| 场景 | 尺寸 | bpp direct | bpp fifo | bpp none | 满块数 | RUN | INDEX | DIFF2 | DIFF4 | RAW |")
    A("| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |")
    s0 = runs[0][1]["scenarios"]
    for s in s0:
        tag = s["tags_direct"]
        fb = tag["full_blocks"]
        pct = [(100.0 * tag[t] / fb if fb else 0.0) for t in TAGS]
        A("| %s | %dx%d/%s | %.3f | %.3f | %.3f | %d | %s |" % (
            s["id"], s["width"], s["height"], s["layout"], s["bps"], s["fifo_bps"],
            s["none_bps"], fb, " | ".join("%.2f%%" % p for p in pct)))
    A("")
    A("## 3. 主表（25-sample 各轮中位；MP/s 为各轮中位数再取三轮中位）")
    A("")
    A("fast-* 为同轮同数据 fastpath 基线（qnfast），hot-* 为新的 qnhot 解码器。")
    A("")
    A("| 场景 | 操作 | MP/s(中位) | MP/s 各轮 | TSC cyc/B | HW cyc/B | instr/B | branch miss/B | vs fast |")
    A("| --- | --- | ---: | --- | ---: | ---: | ---: | ---: | ---: |")
    agg = {}
    for sid in ids:
        for base in ["fast", "hot"]:
            for dk in ["direct", "fifo", "none"]:
                name = "%s-simd-%s" % (base, dk)
                for fn, r in runs:
                    s = [x for x in r["scenarios"] if x["id"] == sid][0]
                    o = ops_of(s, name)
                    if not o or not o.get("decode"):
                        continue
                    agg.setdefault((sid, name), []).append(o["decode"])
        for base in ["fast", "hot"]:
            for dk in ["direct", "fifo", "none"]:
                name = "%s-simd-%s" % (base, dk)
                ds = agg.get((sid, name))
                if not ds:
                    continue
                med = statistics.median(d["mpps"] for d in ds)
                ins = statistics.median(d["instr_per_input_byte"] for d in ds)
                ts = statistics.median(d["tsc_cycles_per_input_byte"] for d in ds)
                hw = statistics.median(d["hw_cycles_per_input_byte"] for d in ds)
                mi = statistics.median(d["branch_misses_per_input_byte"] for d in ds)
                agg[(sid, name + "::sum")] = (med, ins, ts, hw, mi)
                if name == "hot-simd-none":
                    agg[(sid, name + "::sum2")] = (ins, ts, hw, mi)
                sp = "-"
                if base == "hot":
                    fm = agg.get((sid, "fast-simd-%s::sum" % dk))
                    if fm and fm[0]:
                        sp = "%.2fx" % (med / fm[0])
                A("| %s | %s | %.1f | %s | %.3f | %.3f | %.2f | %.4f | %s |" % (
                    sid, name, med, "/".join("%.0f" % d["mpps"] for d in ds),
                    ts, hw, ins, mi, sp))
        A("| | | | | | | | | |")
    A("")
    A("## 4. 基线 op（参考，各轮中位 MP/s）")
    A("")
    A("| 场景 | op | MP/s(中位) | TSC cyc/B | instr/B |")
    A("| --- | --- | ---: | ---: | ---: |")
    for sid in ids:
        for name in ["memcpy", "LZ4", "qoipp", "qoypp", "proto-default"]:
            vals = []
            for fn, r in runs:
                s = [x for x in r["scenarios"] if x["id"] == sid][0]
                o = ops_of(s, name)
                if o and o.get("decode"):
                    vals.append(o["decode"])
            if vals:
                A("| %s | %s | %.1f | %.3f | %.2f |" % (
                    sid, name,
                    statistics.median(v["mpps"] for v in vals),
                    statistics.median(v["tsc_cycles_per_input_byte"] for v in vals),
                    statistics.median(v["instr_per_input_byte"] for v in vals)))
    A("")
    A("## 5. 每块成本（hot-simd-none，按 16 字节满块折算；三轮中位）")
    A("")
    A("| 场景 | 满块数 | instr/块 | TSC cyc/块 | HW cyc/块 | miss/块 | miss 占 TSC 周期(按 15 cyc/miss 粗估) |")
    A("| --- | ---: | ---: | ---: | ---: | ---: | ---: |")
    for sid in ids:
        s = [x for x in runs[0][1]["scenarios"] if x["id"] == sid][0]
        o = ops_of(s, "hot-simd-none")
        if not o:
            continue
        ds = agg.get((sid, "hot-simd-none::sum2"))
        if not ds:
            continue
        ib = ds[0] * 16.0
        tc = ds[1] * 16.0
        hc = ds[2] * 16.0
        mb = ds[3] * 16.0
        fb = s["tags_none"]["full_blocks"]
        share = 100.0 * (mb * 15.0) / tc if tc else 0.0
        A("| %s | %d | %.1f | %.1f | %.1f | %.3f | %.0f%% |" % (sid, fb, ib, tc, hc, mb, share))
    A("")
    if old:
        A("## 6. 与 fastpath 已发布轮次（旧 JSON）对照：fast-simd -> hot-simd（MP/s）")
        A("")
        A("| 场景 | 模式 | fastpath 旧轮 | hot 本轮(三轮中位) | 倍数 | 旧 instr/B | 新 instr/B |")
        A("| --- | --- | ---: | ---: | ---: | ---: | ---: |")
        for sid in ids:
            os_ = old_by.get(sid)
            if not os_:
                continue
            for dk in ["direct", "fifo", "none"]:
                oo = ops_of(os_, "fast-simd-%s" % dk)
                nh = agg.get((sid, "hot-simd-%s::sum" % dk))
                if not oo or not oo.get("decode") or not nh:
                    continue
                A("| %s | %s | %.1f | %.1f | %.2fx | %.2f | %.2f |" % (
                    sid, dk, oo["decode"]["mpps"], nh[0], nh[0] / oo["decode"]["mpps"],
                    oo["decode"]["instr_per_input_byte"], nh[1]))
        A("")
    open(OUT, "w").write("\n".join(L) + "\n")
    print("[written]", OUT, "runs:", [fn for fn, _ in runs])


if __name__ == "__main__":
    main()
