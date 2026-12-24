#!/usr/bin/env python3
import argparse, json, os
ROOT = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(ROOT, "results")

def load(name):
    with open(os.path.join(RES, name)) as f:
        return json.load(f)

def get_op(s, name):
    for o in s["ops"]:
        if o["name"] == name:
            return o
    return None

def f(x, p=1):
    if x is None or x < 0:
        return "-"
    return ("%." + str(p) + "f") % x

def tab(headers, rows):
    out = ["| " + " | ".join(headers) + " |", "| " + " | ".join(["---"] * len(headers)) + " |"]
    for r in rows:
        out.append("| " + " | ".join(r) + " |")
    return "\n".join(out)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(RES, "SUMMARY.md"))
    args = ap.parse_args()
    main = load("bench_o2_sse2.json")
    repeat = load("bench_o2_sse2_photo_repeat.json")
    ssse3 = load("bench_o2_ssse3_photo.json")
    avx2 = load("bench_o2_avx2_photo.json")
    lines = []
    lines.append("# Fast-path 结果摘要（自动生成）")
    lines.append("")
    la = main["loadavg_at_start"].split()[0]
    lines.append("主文件 `bench_o2_sse2.json`：GCC -O2、x86-64 SSE2 基线、CPU1、25 样本中位数；loadavg 开头 " + la + "。")
    lines.append("")
    lines.append("## 1. photo 解码（主构建）")
    lines.append("")
    lines.append("cycles/B 与 instr/B 均除以原始帧字节数（RGB24 3,145,728；I420/NV12 1,572,864）。")
    lines.append("")
    dec_names = ["memcpy", "LZ4", "qoipp", "qoypp", "proto-default", "proto-swar", "fast-scalar-direct", "fast-swar-direct", "fast-simd-direct", "fast-scalar-fifo", "fast-swar-fifo", "fast-simd-fifo", "fast-scalar-none", "fast-swar-none", "fast-simd-none"]
    enc_names = ["memcpy", "LZ4", "qoipp", "qoypp", "proto-default", "fast-enc-direct", "fast-enc-none"]
    for sid in ["photo/rgb24", "photo/i420", "photo/nv12"]:
        s = next(x for x in main["scenarios"] if x["id"] == sid)
        lines.append("### " + sid + "（bpp %.3f）" % s["bps"])
        lines.append("")
        rows = []
        for name in dec_names:
            o = get_op(s, name)
            if not o or not o.get("decode"):
                continue
            d = o["decode"]
            rows.append([o["name"], f(d["mpps"]), f(d["tsc_cycles_per_input_byte"], 3), f(d["hw_cycles_per_input_byte"], 3), f(d["instr_per_input_byte"], 2), f(d["branch_misses_per_input_byte"], 3), f(o["bps"], 3), f(d["p95_ns"] / d["median_ns"] if d["median_ns"] else 0, 2)])
        lines.append(tab(["op", "MP/s", "TSC cyc/B", "HW cyc/B", "instr/B", "branch miss/B", "bpp", "p95/med"], rows))
        lines.append("")
    lines.append("## 2. photo 编码（主构建）")
    lines.append("")
    for sid in ["photo/rgb24", "photo/i420", "photo/nv12"]:
        s = next(x for x in main["scenarios"] if x["id"] == sid)
        lines.append("### " + sid)
        lines.append("")
        rows = []
        for name in enc_names:
            o = get_op(s, name)
            if not o or not o.get("encode"):
                continue
            e = o["encode"]
            rows.append([o["name"], f(e["mpps"]), f(e["tsc_cycles_per_input_byte"], 3), f(e["hw_cycles_per_input_byte"], 3), f(e["instr_per_input_byte"], 2), f(o["bps"], 3)])
        lines.append(tab(["op", "enc MP/s", "TSC cyc/B", "HW cyc/B", "instr/B", "bpp (出码)"], rows))
        lines.append("")
    lines.append("## 3. 全部场景 fast SIMD 与基线对照（解码）")
    lines.append("")
    rows = []
    names3 = ["qoipp", "qoypp", "LZ4", "memcpy", "proto-default", "fast-simd-direct", "fast-simd-fifo", "fast-simd-none"]
    for s in main["scenarios"]:
        for name in names3:
            o = get_op(s, name)
            if not o or not o.get("decode"):
                continue
            d = o["decode"]
            rows.append([s["id"], name, f(o["bps"], 3), f(d["mpps"]), f(d["tsc_cycles_per_input_byte"], 3), f(d["instr_per_input_byte"], 2), f(d["branch_misses_per_input_byte"], 3)])
    lines.append(tab(["scene", "op", "bpp", "dec MP/s", "TSC cyc/B", "instr/B", "br miss/B"], rows))
    lines.append("")
    lines.append("## 4. 标签分布（direct 默认码流）")
    lines.append("")
    rows = []
    for s in main["scenarios"]:
        t = s["tags_direct"]
        full = max(t["full_blocks"], 1)
        rows.append([s["id"], str(t["full_blocks"]), "%d (%.2f%%)" % (t["run"], 100.0 * t["run"] / full), "%d (%.2f%%)" % (t["index"], 100.0 * t["index"] / full), "%d (%.2f%%)" % (t["diff2"], 100.0 * t["diff2"] / full), "%d (%.2f%%)" % (t["diff4"], 100.0 * t["diff4"] / full), "%d (%.2f%%)" % (t["raw"], 100.0 * t["raw"] / full), str(t["tail_blocks"])])
    lines.append(tab(["scene", "full blocks", "RUN", "INDEX", "DIFF2", "DIFF4", "RAW", "tail blocks"], rows))
    lines.append("")
    lines.append("## 5. ISA 敏感性（photo，25 样本，CPU1；仅编译选项不同）")
    lines.append("")
    rows = []
    for label, data in [("O2 (SSE2)", main), ("O2+mssse3", ssse3), ("O2+mavx2", avx2)]:
        for sid in ["photo/rgb24", "photo/i420", "photo/nv12"]:
            s = next(x for x in data["scenarios"] if x["id"] == sid)
            for name in ["fast-simd-direct", "fast-simd-fifo", "fast-simd-none"]:
                d = get_op(s, name)["decode"]
                rows.append([label, sid, name, f(d["mpps"]), f(d["tsc_cycles_per_input_byte"], 3), f(d["instr_per_input_byte"], 2)])
    lines.append(tab(["build", "scene", "op", "MP/s", "TSC cyc/B", "instr/B"], rows))
    lines.append("")
    lines.append("## 6. 主构建重复测量（photo，25 样本）")
    lines.append("")
    rows = []
    for sid in ["photo/rgb24", "photo/i420", "photo/nv12"]:
        s1 = next(x for x in main["scenarios"] if x["id"] == sid)
        s2 = next(x for x in repeat["scenarios"] if x["id"] == sid)
        for name in ["fast-simd-direct", "fast-simd-fifo", "fast-simd-none", "fast-enc-direct", "fast-enc-none"]:
            o1 = get_op(s1, name)
            o2 = get_op(s2, name)
            k = "decode" if name.startswith("fast-simd") else "encode"
            if not o1.get(k) or not o2.get(k):
                continue
            rows.append([sid, name, f(o1[k]["mpps"]), f(o2[k]["mpps"]), f(o1[k]["instr_per_input_byte"], 2), f(o2[k]["instr_per_input_byte"], 2)])
    lines.append(tab(["scene", "op", "MP/s 主", "MP/s 重复", "instr/B 主", "instr/B 重复"], rows))
    lines.append("")
    with open(args.out, "w") as fh:
        fh.write("\n".join(lines) + "\n")
    print("wrote " + args.out)

if __name__ == "__main__":
    main()