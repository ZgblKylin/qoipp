#!/usr/bin/env python3
"""420 short screening (NON-FINAL): CPU9, public, 3x80ms, 20ms warmup, seed 1607.
Runs ref21yuv vs exp19yuv vs ref16 vs qoy_e2e vs lz4_fast in one driver window."""
import csv, json, os, subprocess as sp, statistics as st, sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-c99ref21-yuv"
P = ROOT / "research/qoi-next/perf14"
E = ROOT / "research/qoi-next/c99ref21_yuv"
RES = E / "results"
def manifest_format(manifest):
    for line in (ROOT / manifest).read_text().splitlines()[1:]:
        if line.strip():
            lay = line.split("\t")[1]
            return {"rgb24": "rgb", "rgba32": "rgba", "i420": "i420", "yuva420p": "yuva"}[lay]
    return "i420"
def driver(tag, manifest, fmt, samples, target_ms=80, warmup_ms=20, seed=1607):
    outdir = B / ("run_" + tag)
    outdir.mkdir(parents=True, exist_ok=True)
    ver = outdir / "verify.csv"
    raw = outdir / "raw_samples.csv"
    log = outdir / "driver.log"
    cpu = int(os.environ.get("EXP21_CPU", "9"))
    labels = [("ref21yuv", "ref21yuv.so"), ("exp19yuv", "exp19yuv.so"), ("ref16", "ref16.so"),
              ("qoy_e2e", "qoy_e2e.so"), ("lz4_fast", "lz4_fast.so")]
    args = [str(B / "perf_driver"), "--manifest", manifest, "--format", fmt, "--cpu", str(cpu),
            "--modes", "public", "--ops", "encode,decode", "--hw-counters", "--samples", str(samples),
            "--target-ms", str(target_ms), "--warmup-ms", str(warmup_ms), "--seed", str(seed),
            "--out", str(raw), "--verify-out", str(ver)]
    for label, so in labels:
        args += ["--plugin", str(B / "plugins" / so) + ":" + label]
    info = {"tag": tag, "manifest": manifest, "format": fmt, "samples": samples, "target_ms": target_ms,
            "warmup_ms": warmup_ms, "seed": seed, "cpu": cpu, "start": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
            "loadavg_before": Path("/proc/loadavg").read_text().strip()}
    t0 = time.time()
    with log.open("w") as f:
        r = sp.run(args, cwd=ROOT, stdout=f, stderr=f)
    info["elapsed_s"] = round(time.time() - t0, 2)
    info["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    if r.returncode != 0:
        print(log.read_text(errors="replace")[-1500:])
        raise SystemExit(1)
    (outdir / "run_info.json").write_text(json.dumps(info, indent=1))
    rows = list(csv.DictReader(raw.open()))
    labels_seen = []
    for row in rows:
        if row["label"] not in labels_seen:
            labels_seen.append(row["label"])
    data = {}
    for lab in labels_seen:
        data[lab] = {}
        for op in ["encode", "decode"]:
            rr = [row for row in rows if row["label"] == lab and row["op"] == op and row["mode"] == "public"]
            rr.sort(key=lambda row: int(row["round"]))
            mbps = [float(row["mbps"]) for row in rr]
            ib = [int(row["instructions"]) / int(row["total_bytes"]) for row in rr]
            cb = [int(row["cycles"]) / int(row["total_bytes"]) for row in rr]
            data[lab][op] = {"rounds": len(rr), "mbps_median": st.median(mbps), "instr_per_B_median": st.median(ib),
                             "cycles_per_B_median": st.median(cb), "mbps_all": mbps,
                             "all_hw_ok": all(int(row["hw_ok"]) == 1 for row in rr),
                             "cpu": sorted(set(row["cpu"] for row in rr))}
    rep = {"tag": tag, **info, "data": data, "note": "SHORT SCREENING NOT FINAL; CPU-pinned public API"}
    out = RES / ("timing_" + tag + ".json")
    out.write_text(json.dumps(rep, indent=1))
    print("SCREENING (NON-FINAL)", tag, "loadavg", info["loadavg_before"], "->", info["loadavg_after"])
    print("label        op       MB/s   instr/B cyc/B  hw_ok")
    for lab in labels_seen:
        for op in ["encode", "decode"]:
            d = data[lab][op]
            print(f"{lab:12s} {op:6s} {d['mbps_median']:8.2f} {d['instr_per_B_median']:8.2f} {d['cycles_per_B_median']:6.2f}  {d['all_hw_ok']}")
    if "ref21yuv" in data:
        for ref in ["exp19yuv", "qoy_e2e", "ref16", "lz4_fast"]:
            if ref in data:
                for op in ["encode", "decode"]:
                    a = data["ref21yuv"][op]
                    b = data[ref][op]
                    print(f"paired {tag} {op} ref21yuv/{ref}: {a['mbps_median']/b['mbps_median']:.3f}x  instr {a['instr_per_B_median']:.2f} vs {b['instr_per_B_median']:.2f}")
    return data
def build_422_subset():
    import collections
    md = B / "derived/manifests"
    rows = list(csv.DictReader((md / "i422.tsv").open(), delimiter="\t"))
    by = collections.defaultdict(list)
    for r in rows:
        by[r["category"]].append(r)
    pools = {k: sorted(v, key=lambda r: (int(r["raw_bytes"]), r["id"])) for k, v in by.items()}
    idx = {k: 0 for k in pools}
    sel = []
    tot = 0
    while tot < 80_000_000:
        progress = False
        for k in sorted(pools):
            arr = pools[k]
            while idx[k] < len(arr) and int(arr[idx[k]]["raw_bytes"]) > 4_000_000:
                idx[k] += 1
            if idx[k] < len(arr):
                it = arr[idx[k]]
                idx[k] += 1
                sel.append(it)
                tot += int(it["raw_bytes"])
                progress = True
                if tot >= 80_000_000:
                    break
        if not progress:
            break
    ids = [r["id"] for r in sel]
    subdir = B / "subset_manifests"
    subdir.mkdir(parents=True, exist_ok=True)
    out = {}
    for lay in ["i420", "yuva420p", "i422", "yuva422p"]:
        allrows = {r["id"]: r for r in csv.DictReader((md / (lay + ".tsv")).open(), delimiter="\t")}
        header = ["id", "layout", "stratum", "category", "width", "height", "raw_path", "raw_bytes", "raw_sha256"]
        with (subdir / (lay + ".tsv")).open("w", encoding="utf-8", newline="\n") as f:
            f.write("\t".join(header) + "\n")
            for iid in ids:
                r = allrows[iid]
                f.write("\t".join(str(r[k]) for k in header) + "\n")
        out[lay] = sum(int(allrows[i]["raw_bytes"]) for i in ids)
    pixels = sum(int(r["width"]) * int(r["height"]) for r in sel)
    summary = {"subset_items": len(ids), "subset_categories": len({r["category"] for r in sel}),
               "subset_pixels": pixels, "subset_i422_raw_bytes": tot, "subset_raw_bytes": out,
               "selection": "round-robin across all 30 derived categories, sorted by i422 raw size, items <= 4 MB, until >= 80 MB i422 raw",
               "ids": ids}
    (RES / "timing_422_subset.json").write_text(json.dumps(summary, indent=1), encoding="utf-8")
    (RES / "timing_422_subset_ids.txt").write_text("\n".join(ids) + "\n", encoding="utf-8")
    return ids, pixels, summary
def run_422(samples=3, target_ms=80, warmup_ms=20, cpu=9):
    ids, pixels, subset = build_422_subset()
    med = {}
    raw = {}
    stream = {}
    lz4stream = {}
    for lay, flag in [("i420", 1), ("i422", 65), ("yuva420p", 21), ("yuva422p", 85)]:
        outj = RES / ("timing_422_" + lay + ".json")
        log = RES / ("timing_422_" + lay + ".txt")
        args = [str(B / "bench_yuv"), str(B / "subset_manifests" / (lay + ".tsv")), str(flag),
                str(outj), str(samples), str(target_ms), str(warmup_ms), str(cpu)]
        t0 = time.time()
        r = sp.run(args, cwd=ROOT, stdout=sp.PIPE, stderr=sp.STDOUT, text=True)
        log.write_text(" ".join(args) + "\n" + r.stdout, encoding="utf-8")
        if r.returncode != 0:
            print(r.stdout[-2000:])
            raise SystemExit(1)
        j = json.loads(outj.read_text())
        med[lay] = j["medians"]
        raw[lay] = j["raw_bytes"]
        stream[lay] = j["stream_bytes"]
        lz4stream[lay] = j["lz4_stream_bytes"]
        print(f"[422 {lay}] {time.time()-t0:.1f}s {r.stdout.strip()}", flush=True)
    summary = {
        "note": "SHORT SCREENING NOT FINAL; CPU9 public 3x80ms warmup 20ms; derived data not native 4:2:2",
        "subset": {k: v for k, v in subset.items() if k != "ids"},
        "medians_mbps": med,
        "stream_bytes_subset": stream, "lz4_stream_bytes_subset": lz4stream,
        "raw_bytes_subset": raw,
        "bpp_subset": {k: round(8.0 * stream[k] / pixels, 4) for k in stream},
        "lz4_bpp_subset": {k: round(8.0 * lz4stream[k] / pixels, 4) for k in lz4stream},
        "savings_vs_lz4_pct_subset": {k: round(100.0 * (lz4stream[k] - stream[k]) / lz4stream[k], 2) for k in stream},
        "ratios": {
            "i422_vs_i420_encode": round(med["i422"]["codec_encode"] / med["i420"]["codec_encode"], 4),
            "i422_vs_i420_decode": round(med["i422"]["codec_decode"] / med["i420"]["codec_decode"], 4),
            "yuva422p_vs_yuva420p_encode": round(med["yuva422p"]["codec_encode"] / med["yuva420p"]["codec_encode"], 4),
            "yuva422p_vs_yuva420p_decode": round(med["yuva422p"]["codec_decode"] / med["yuva420p"]["codec_decode"], 4),
            "i422_vs_lz4_encode": round(med["i422"]["codec_encode"] / med["i422"]["lz4_encode"], 4),
            "i422_vs_lz4_decode": round(med["i422"]["codec_decode"] / med["i422"]["lz4_decode"], 4),
        },
        "accept_i422_encode_ge_0_85x_i420": med["i422"]["codec_encode"] >= 0.85 * med["i420"]["codec_encode"],
    }
    (RES / "timing_422_summary.json").write_text(json.dumps(summary, indent=1), encoding="utf-8")
    print(json.dumps({k: summary[k] for k in ["subset", "medians_mbps", "bpp_subset", "lz4_bpp_subset",
        "savings_vs_lz4_pct_subset", "ratios", "accept_i422_encode_ge_0_85x_i420"]}, indent=1))
def main():
    if len(sys.argv) > 1 and sys.argv[1] == "422":
        samples = int(sys.argv[2]) if len(sys.argv) > 2 else 3
        target_ms = int(sys.argv[3]) if len(sys.argv) > 3 else 80
        warmup_ms = int(sys.argv[4]) if len(sys.argv) > 4 else 20
        run_422(samples, target_ms, warmup_ms, int(os.environ.get("EXP21_CPU", "9")))
        return
    suite = sys.argv[1] if len(sys.argv) > 1 else "i420_strat"
    samples = int(sys.argv[2]) if len(sys.argv) > 2 else 3
    target_ms = int(sys.argv[3]) if len(sys.argv) > 3 else 80
    warmup_ms = int(sys.argv[4]) if len(sys.argv) > 4 else 20
    manifest = f"{P}/manifests/{suite}.tsv"
    fmt = manifest_format(manifest)
    driver(suite, manifest, fmt, samples, target_ms, warmup_ms, 1607)
main()
