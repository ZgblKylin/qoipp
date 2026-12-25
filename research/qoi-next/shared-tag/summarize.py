#!/usr/bin/env python3
"""Summarize QOI Next shared-tag benchmark JSON files into CSV and Markdown."""
import csv
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_INPUTS = [
    os.path.join(HERE, "results", "bench_round1.json"),
    os.path.join(HERE, "results", "bench_round2.json"),
    os.path.join(HERE, "results", "bench_round3.json"),
    os.path.join(HERE, "results", "bench_supplementary.json"),
]


def label_for(path):
    base = os.path.basename(path)
    if base.startswith("bench_"):
        base = base[len("bench_"):]
    if base.endswith(".json"):
        base = base[:-5]
    return base


def load(paths):
    docs = []
    for p in paths:
        if not os.path.exists(p):
            continue
        with open(p, "r", encoding="utf-8") as f:
            docs.append((label_for(p), p, json.load(f)))
    return docs


def op_map(scenario):
    return {op["name"]: op for op in scenario.get("ops", [])}


def row_for(doc_label, doc, sc, op, direction):
    d = op.get(direction)
    if not d or not d.get("valid"):
        return None
    return {
        "round": doc_label,
        "scenario": sc["id"],
        "content": sc.get("content", ""),
        "layout": sc.get("layout", ""),
        "width": sc.get("width", 0),
        "height": sc.get("height", 0),
        "op": op["name"],
        "group": op.get("group", ""),
        "direction": direction,
        "encoded_bytes": op.get("encoded_bytes", 0),
        "bpp": round(op.get("bpp", 0.0), 6),
        "input_bytes": op.get("input_bytes", 0),
        "pixels": op.get("pixels", 0),
        "samples": d.get("samples", 0),
        "median_ns": d.get("median_ns", 0.0),
        "min_ns": d.get("min_ns", 0.0),
        "p5_ns": d.get("p5_ns", 0.0),
        "p95_ns": d.get("p95_ns", 0.0),
        "max_ns": d.get("max_ns", 0.0),
        "mpps": round(d.get("mpps", 0.0), 4),
        "tsc_per_input_byte": round(d.get("tsc_cycles_per_input_byte", 0.0), 4),
        "hw_cycles_per_input_byte": round(d.get("hw_cycles_per_input_byte", -1), 4),
        "instr_per_input_byte": round(d.get("instr_per_input_byte", -1), 4),
        "branches_per_input_byte": round(d.get("branches_per_input_byte", -1), 5),
        "branch_misses_per_input_byte": round(d.get("branch_misses_per_input_byte", -1), 5),
    }


def all_rows(docs):
    rows = []
    for label, _path, doc in docs:
        for sc in doc.get("scenarios", []):
            for op in sc.get("ops", []):
                for direction in ("decode", "encode"):
                    r = row_for(label, doc, sc, op, direction)
                    if r:
                        rows.append(r)
    return rows


def write_csv(rows, path):
    fields = ["round", "scenario", "content", "layout", "width", "height", "op", "group",
              "direction", "encoded_bytes", "bpp", "input_bytes", "pixels", "samples",
              "median_ns", "min_ns", "p5_ns", "p95_ns", "max_ns", "mpps", "tsc_per_input_byte",
              "hw_cycles_per_input_byte", "instr_per_input_byte", "branches_per_input_byte",
              "branch_misses_per_input_byte"]
    with open(path, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        for r in rows:
            w.writerow(r)


def fnum(x, nd=1):
    if x is None:
        return "-"
    return f"{x:,.{nd}f}"


def get_metric(docs, label, scenario, opname, direction, field):
    for lbl, _p, doc in docs:
        if lbl != label:
            continue
        for sc in doc.get("scenarios", []):
            if sc["id"] != scenario:
                continue
            om = op_map(sc)
            if opname not in om:
                return None
            d = om[opname].get(direction)
            if not d:
                return None
            return d.get(field)
    return None


def get_bpp(docs, label, scenario, opname):
    for lbl, _p, doc in docs:
        if lbl != label:
            continue
        for sc in doc.get("scenarios", []):
            if sc["id"] != scenario:
                continue
            om = op_map(sc)
            if opname not in om:
                return None
            return om[opname].get("bpp")
    return None


def main(argv):
    paths = argv[1:] if len(argv) > 1 else DEFAULT_INPUTS
    paths = [p if os.path.isabs(p) else os.path.abspath(p) for p in paths]
    docs = load(paths)
    if not docs:
        print("no input JSON found", file=sys.stderr)
        return 2
    rows = all_rows(docs)
    write_csv(rows, os.path.join(HERE, "results", "bench_rounds.csv"))
    # Stream/geometry table (identical across rounds; take the first occurrence per scenario).
    stream_rows = []
    seen_ids = set()
    for _lbl, _p, doc in docs:
        for sc in doc.get("scenarios", []):
            if sc["id"] in seen_ids:
                continue
            seen_ids.add(sc["id"])
            for st in sc.get("streams", []):
                ss = st.get("stats", {})
                stream_rows.append({
                    "scenario": sc["id"], "label": st["label"], "bytes": st["bytes"],
                    "bpp": round(st["bpp"], 6), "input_bytes": sc.get("input_bytes", 0),
                    "pixels": sc.get("pixels", 0), "blocks": ss.get("blocks", 0),
                    "run": ss.get("run", 0), "diff2": ss.get("diff2", 0),
                    "diff4": ss.get("diff4", 0), "raw": ss.get("raw", 0),
                    "groups": ss.get("groups", 0), "group_diff4": ss.get("group_diff4", 0),
                    "group_mixed": ss.get("group_mixed", 0), "group_raw": ss.get("group_raw", 0),
                    "explicit_tags": ss.get("explicit_tags", 0),
                })
    if stream_rows:
        with open(os.path.join(HERE, "results", "streams.csv"), "w", encoding="utf-8", newline="") as f:
            w = csv.DictWriter(f, fieldnames=list(stream_rows[0].keys()))
            w.writeheader()
            for r in stream_rows:
                w.writerow(r)

    labels = [d[0] for d in docs]
    lines = []
    lines.append("# QOI Next 第三轮共享标签实验：自动汇总")
    lines.append("")
    lines.append("本文件由 [summarize.py](../summarize.py) 从原始 JSON 自动生成；结论与局限见 [REPORT.md](../REPORT.md)。")
    lines.append("")
    lines.append("## 运行元数据")
    lines.append("")
    lines.append("| 运行 | 生成时间 (UTC) | 样本/预热 | CPU 绑核 | TSC GHz | perf | 起始 loadavg | 结束 loadavg | 编译器 | 构建参数 |")
    lines.append("|---|---|---:|---:|---:|---|---|---|---|---|")
    for label, _path, doc in docs:
        lines.append("| {} | {} | {}/{} | {} | {:.4f} | {} | {} | {} | {} | {} |".format(
            label, doc.get("generated_utc", ""), doc.get("samples", ""), doc.get("warmup", ""),
            doc.get("cpu_pinned", ""), doc.get("tsc_ghz", 0.0),
            "yes" if doc.get("perf_available") else "no", doc.get("loadavg_at_start", ""),
            doc.get("loadavg_at_end", ""), doc.get("compiler", ""), doc.get("build_flags", "")))
    lines.append("")
    lines.append("硬件：{}. perf multiplexed any: {}。".format(
        docs[0][2].get("host", {}).get("cpu_model", "unknown"),
        ", ".join("{}={}".format(lbl, doc.get("perf_multiplexed_any", doc.get("perf_multiplexed"))) for lbl, _p, doc in docs)))
    lines.append("")

    # Streams table (take from the first document that has each scenario; numbers are geometry/stream deterministic)
    lines.append("## 码流字节与标签/组统计")
    lines.append("")
    lines.append("| 场景 | base24 B | bpp | shared6 B | bpp | shared6+groupraw B | bpp | 组数 | 全 DIFF4 组 | 混合组 | 全 RAW 组 | 显式标签(shared) |")
    lines.append("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    seen = set()
    for _label, _path, doc in docs:
        for sc in doc.get("scenarios", []):
            if sc["id"] in seen:
                continue
            seen.add(sc["id"])
            sm = {s["label"]: s for s in sc.get("streams", [])}
            a = sm.get("base24", {})
            b = sm.get("shared6", {})
            c = sm.get("shared6_groupraw", {})
            s = b.get("stats", {})
            lines.append("| {} | {} | {:.4f} | {} | {:.4f} | {} | {:.4f} | {} | {} | {} | {} | {} |".format(
                sc["id"], a.get("bytes", 0), a.get("bpp", 0.0), b.get("bytes", 0), b.get("bpp", 0.0),
                c.get("bytes", 0), c.get("bpp", 0.0), s.get("groups", 0), s.get("group_diff4", 0),
                s.get("group_mixed", 0), s.get("group_raw", 0), s.get("explicit_tags", 0)))
    lines.append("")

    dec_ops = ["memcpy", "lz4-dec", "qoypp", "base-dec", "shared-dec", "sharedraw-dec", "base-scalar-dec", "shared-scalar-dec"]
    enc_ops = ["lz4-enc", "qoypp", "base-enc", "shared-enc", "sharedraw-enc"]

    for label in labels:
        lines.append("## 解码中位数 MP/s — {}（括号内为 P95 ns；instr/B、br-miss/B 见 CSV）".format(label))
        lines.append("")
        header = "| 场景 | bpp(base/shared/graw) | " + " | ".join(dec_ops) + " |"
        lines.append(header)
        lines.append("|---|---:|" + "---:|" * len(dec_ops))
        for _lbl, _p, doc in docs:
            if _lbl != label:
                continue
            for sc in doc.get("scenarios", []):
                om = op_map(sc)
                bpps = []
                for nm in ("base-dec", "shared-dec", "sharedraw-dec"):
                    bpps.append("{:.4f}".format(om[nm]["bpp"]) if nm in om else "-")
                cells = []
                for nm in dec_ops:
                    d = om.get(nm, {}).get("decode")
                    if d:
                        cells.append("{} ({:.0f})".format(fnum(d["mpps"]), d["p95_ns"]))
                    else:
                        cells.append("-")
                lines.append("| {} | {} | {} |".format(sc["id"], "/".join(bpps), " | ".join(cells)))
        lines.append("")
        lines.append("## 编码中位数 MP/s — {}（括号内为 instr/B；流字节见码流表）".format(label))
        lines.append("")
        lines.append("| 场景 | " + " | ".join(enc_ops) + " |")
        lines.append("|---|" + "---:|" * len(enc_ops))
        for _lbl, _p, doc in docs:
            if _lbl != label:
                continue
            for sc in doc.get("scenarios", []):
                om = op_map(sc)
                cells = []
                for nm in enc_ops:
                    e = om.get(nm, {}).get("encode")
                    if e:
                        cells.append("{} ({:.2f})".format(fnum(e["mpps"]), e["instr_per_input_byte"]))
                    else:
                        cells.append("-")
                lines.append("| {} | {} |".format(sc["id"], " | ".join(cells)))
        lines.append("")

    # Acceptance
    lines.append("## 稳定性验收（三轮）")
    lines.append("")
    rounds = [l for l in labels if l.startswith("round")]
    lines.append("判据：三轮解码中位数均 ≥ 2,000 MP/s 且同一码流 6–7 bpp；编码需耗时、instr/B、码流字节三项均低于同轮 LZ4 Frame level 0。")
    lines.append("")
    lines.append("| 场景 | 实现 | 每轮 bpp | 每轮解码中位数 MP/s | 三轮均 ≥2000 且 6–7 bpp |")
    lines.append("|---|---|---:|---|---|")
    for scenario in ["photo/nv12", "photo/i420"]:
        for opname in ["base-dec", "shared-dec", "sharedraw-dec"]:
            vals, bpps = [], []
            for lbl in rounds:
                vals.append(get_metric(docs, lbl, scenario, opname, "decode", "mpps"))
                bpps.append(get_bpp(docs, lbl, scenario, opname))
            if not vals or any(v is None for v in vals):
                continue
            ok = all(v >= 2000.0 for v in vals) and all(6.0 <= b <= 7.0 for b in bpps if b is not None)
            lines.append("| {} | {} | {} | {} | {} |".format(
                scenario, opname, " / ".join("-" if b is None else "{:.4f}".format(b) for b in bpps),
                " / ".join(fnum(v) for v in vals), "是" if ok else "否"))
    lines.append("")
    lines.append("| 输入 | 我方编码 | LZ4 编码 | 每轮 我方 ns / LZ4 ns | 每轮 我方 instr/B / LZ4 | 我方 B / LZ4 B | 三轮三项均低 |")
    lines.append("|---|---|---|---|---|---|---|")
    for scenario in ["photo/nv12", "photo/i420", "noise/nv12"]:
        for opname in ["base-enc", "shared-enc", "sharedraw-enc"]:
            ok_all = True
            ns_pairs, ins_pairs, b_pairs = [], [], []
            have = True
            for lbl in rounds:
                ours_ns = get_metric(docs, lbl, scenario, opname, "encode", "median_ns")
                lz_ns = get_metric(docs, lbl, scenario, "lz4-enc", "encode", "median_ns")
                ours_in = get_metric(docs, lbl, scenario, opname, "encode", "instr_per_input_byte")
                lz_in = get_metric(docs, lbl, scenario, "lz4-enc", "encode", "instr_per_input_byte")
                ours_b = None
                lz_b = None
                for _lbl, _p, doc in docs:
                    if _lbl != lbl:
                        continue
                    for sc in doc.get("scenarios", []):
                        if sc["id"] == scenario:
                            om = op_map(sc)
                            ours_b = om.get(opname, {}).get("encoded_bytes")
                            lz_b = om.get("lz4-enc", {}).get("encoded_bytes")
                if None in (ours_ns, lz_ns, ours_in, lz_in, ours_b, lz_b):
                    have = False
                    break
                ns_pairs.append("{} / {}".format(fnum(ours_ns, 0), fnum(lz_ns, 0)))
                ins_pairs.append("{:.2f} / {:.2f}".format(ours_in, lz_in))
                b_pairs.append("{} / {}".format(ours_b, lz_b))
                if not (ours_ns < lz_ns and ours_in < lz_in and ours_b < lz_b):
                    ok_all = False
            if not have:
                continue
            lines.append("| {} | {} | lz4-enc | {} | {} | {} | {} |".format(
                scenario, opname, " ; ".join(ns_pairs), " ; ".join(ins_pairs), " ; ".join(b_pairs),
                "是" if ok_all else "否"))
    lines.append("")

    # Noise diagnostic
    lines.append("## 噪声（noise/nv12）膨胀与相对 memcpy 速度")
    lines.append("")
    lines.append("| 运行 | 流 | 字节 | bpp | 相对原始帧膨胀 | 解码中位数 MP/s | p95 ns | 相对同轮 memcpy |")
    lines.append("|---|---|---:|---:|---:|---:|---:|---:|")
    for label in labels:
        for _lbl, _p, doc in docs:
            if _lbl != label:
                continue
            for sc in doc.get("scenarios", []):
                if sc["id"] != "noise/nv12":
                    continue
                om = op_map(sc)
                mem_mpps = om.get("memcpy", {}).get("decode", {}).get("mpps")
                raw_b = sc.get("input_bytes", 0)
                for opname in ["base-dec", "shared-dec", "sharedraw-dec"]:
                    op = om.get(opname)
                    if not op or not op.get("decode"):
                        continue
                    d = op["decode"]
                    lines.append("| {} | {} | {} | {:.4f} | {:.4f}x | {} | {} | {} |".format(
                        label, opname, op["encoded_bytes"], op["bpp"], op["encoded_bytes"] / raw_b,
                        fnum(d["mpps"]), fnum(d["p95_ns"], 0),
                        "{:.3f}x".format(d["mpps"] / mem_mpps) if mem_mpps else "-"))
    lines.append("")
    out = os.path.join(HERE, "results", "SUMMARY.md")
    with open(out, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote", out, "and bench_rounds.csv;", len(rows), "rows")
    for label, _p, doc in docs:
        print(" ", label, ":", "; ".join(s["id"] for s in doc.get("scenarios", [])))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
