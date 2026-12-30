#!/usr/bin/env python3
"""420 zero-regression verification: 8 YUV perf14 manifests / 506 items, bytes vs exp19_yuv,
stream byte-identity via dumps, bidirectional cross-decode, QOY3 wins, LZ4 reference bytes."""
import csv, hashlib, json, subprocess as sp, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/c99ref21_yuv"
B = ROOT / "bin/qoi-next-research/build-c99ref21-yuv"
P = ROOT / "research/qoi-next/perf14"
RES = E / "results"
MANIFESTS = [
    ("i420_full320", "i420", "yuv"), ("i420_strat", "i420", "yuv"),
    ("new4_i420", "i420", "yuv"), ("bear_i420", "i420", "yuv"),
    ("yuva_full119", "yuva", "yuv"), ("yuva_strat", "yuva", "yuv"),
    ("new4_yuva", "yuva", "yuv"), ("bear_yuva", "yuva", "yuv"),
]
def rel(p):
    return Path(p).resolve().relative_to(ROOT).as_posix()
def driver(tag, name, fmt, plugins, cross, dump, cross_labels, dump_labels):
    d = B / "verify" / tag / name
    d.mkdir(parents=True, exist_ok=True)
    args = [str(B / "perf_driver"), "--manifest", f"{P}/manifests/{name}.tsv", "--format", fmt,
            "--cpu", "9", "--modes", "public", "--ops", "encode,decode", "--samples", "0",
            "--target-ms", "80", "--warmup-ms", "20", "--seed", "1607",
            "--out", rel(d / "raw_samples.csv"), "--verify-out", rel(d / "verify.csv")]
    for label, so in plugins:
        args += ["--plugin", rel(B / "plugins" / so) + ":" + label]
    if cross:
        args += ["--cross-decoder", cross, "--cross-labels", cross_labels]
    if dump:
        args += ["--dump-dir", rel(d / "dump"), "--dump-labels", dump_labels]
    log = d / "driver.log"
    t0 = time.time()
    with log.open("w") as f:
        r = sp.run(args, cwd=ROOT, stdout=f, stderr=f)
    print(f"[{tag}/{name}] rc={r.returncode} {time.time()-t0:.1f}s", flush=True)
    if r.returncode != 0:
        print(log.read_text(errors="replace")[-2000:])
        raise SystemExit(1)
    return list(csv.DictReader((d / "verify.csv").open()))
def main():
    items = []
    dump_diffs = []
    cross_fail = []
    sha_a = hashlib.sha256()
    sha_b = hashlib.sha256()
    manifest_summary = {}
    for name, fmt, kind in MANIFESTS:
        plugs = [("ref21yuv", "ref21yuv.so"), ("exp19yuv", "exp19yuv.so"), ("ref16", "ref16.so"),
                 ("qoy_e2e", "qoy_e2e.so"), ("lz4_fast", "lz4_fast.so")]
        rows = driver("main", name, fmt, plugs, "exp19yuv", True, "ref21yuv", "ref21yuv,exp19yuv")
        for r in rows:
            if int(r["own_public_ok"]) != 1:
                raise SystemExit(f"own_public fail {name} {r['label']} {r['item']}")
            if r["label"] == "ref21yuv" and int(r["cross_decode_ok"]) != 1:
                cross_fail.append((name, r["item"], "exp19-decodes-ref21"))
        da = B / "verify" / "main" / name / "dump" / "ref21yuv"
        db = B / "verify" / "main" / name / "dump" / "exp19yuv"
        fa = sorted(p.name for p in da.iterdir())
        fb = sorted(p.name for p in db.iterdir())
        if fa != fb:
            raise SystemExit(f"dump lists differ {name}")
        for fn in fa:
            xa = (da / fn).read_bytes()
            xb = (db / fn).read_bytes()
            sha_a.update(fn.encode()); sha_a.update(xa)
            sha_b.update(fn.encode()); sha_b.update(xb)
            if xa != xb:
                dump_diffs.append((name, fn, len(xa), len(xb)))
        # reverse cross-decode: exp19 streams decoded by ref21 decoder
        rows2 = driver("reverse", name, fmt, [("exp19yuv", "exp19yuv.so"), ("ref21yuv", "ref21yuv.so")],
                       "ref21yuv", False, "exp19yuv", "")
        for r in rows2:
            if r["label"] == "exp19yuv" and int(r["cross_decode_ok"]) != 1:
                cross_fail.append((name, r["item"], "ref21-decodes-exp19"))
        by = {}
        for r in rows:
            by.setdefault(r["item"], {"layout": r["fmt"]})[r["label"]] = int(r["stream_bytes"])
        for iid, d in by.items():
            rec = {"manifest": name, "item": iid, "layout": d["layout"]}
            for k, v in d.items():
                if k != "layout":
                    rec[k + "_bytes"] = v
            items.append(rec)
        recs = [x for x in items if x["manifest"] == name]
        m = {"items": len(recs)}
        for lab in ["ref21yuv", "exp19yuv", "ref16", "qoy_e2e", "lz4_fast"]:
            m[lab] = sum(x.get(lab + "_bytes", 0) for x in recs)
        m["diffs"] = sum(1 for df in dump_diffs if df[0] == name)
        m["vs_exp19_delta"] = m["ref21yuv"] - m["exp19yuv"]
        if kind == "yuv" and name.startswith(("i420", "new4_i420", "bear_i420")):
            m["wins_qoy3"] = sum(1 for x in recs if x["ref21yuv_bytes"] < x["qoy_e2e_bytes"])
            m["ties_qoy3"] = sum(1 for x in recs if x["ref21yuv_bytes"] == x["qoy_e2e_bytes"])
            m["losses_qoy3"] = sum(1 for x in recs if x["ref21yuv_bytes"] > x["qoy_e2e_bytes"])
        manifest_summary[name] = m
    i420_names = ["i420_full320", "i420_strat", "new4_i420", "bear_i420"]
    yuva_names = ["yuva_full119", "yuva_strat", "new4_yuva", "bear_yuva"]
    i420 = {k: sum(manifest_summary[n][k] for n in i420_names) for k in ["items", "ref21yuv", "exp19yuv", "ref16", "qoy_e2e", "lz4_fast", "diffs", "wins_qoy3", "ties_qoy3", "losses_qoy3"]}
    yuva = {k: sum(manifest_summary[n][k] for n in yuva_names) for k in ["items", "ref21yuv", "exp19yuv", "ref16", "qoy_e2e", "lz4_fast", "diffs"]}
    tot = {k: i420[k] + yuva[k] for k in ["items", "ref21yuv", "exp19yuv", "ref16", "qoy_e2e", "lz4_fast", "diffs"]}
    summary = {
        "note": "14 perf14 manifests contain 506 YUV items; all 8 YUV manifests verified here (256 RGB/RGBA items unaffected / out of scope)",
        "manifests": manifest_summary, "i420": i420, "yuva": yuva, "total": tot,
        "stream_diffs": len(dump_diffs), "stream_diff_examples": dump_diffs[:10],
        "cross_decode_failures": cross_fail,
        "stream_sha_ref21yuv": sha_a.hexdigest(), "stream_sha_exp19yuv": sha_b.hexdigest(),
        "accept_stream_diffs_zero": len(dump_diffs) == 0,
        "accept_i420_350_of_350_wins_qoy3": i420["wins_qoy3"] == 350 and i420["losses_qoy3"] == 0,
        "accept_cross_bidirectional": len(cross_fail) == 0,
    }
    (RES / "verify_420.json").write_text(json.dumps(summary, indent=1), encoding="utf-8")
    with (RES / "verify_420_items.csv").open("w", newline="") as f:
        cols = ["manifest", "item", "layout", "ref21yuv_bytes", "exp19yuv_bytes", "ref16_bytes", "qoy_e2e_bytes", "lz4_fast_bytes"]
        wr = csv.DictWriter(f, fieldnames=cols)
        wr.writeheader()
        for it in items:
            wr.writerow({c: it.get(c, "") for c in cols})
    lines = []
    lines.append("=== 420 verification: 8 YUV manifests / 506 items ===")
    for name in manifest_summary:
        m = manifest_summary[name]
        lines.append(f"{name:14s} items={m['items']:3d} ref21={m['ref21yuv']:12d} exp19={m['exp19yuv']:12d} "
                     f"delta={m['vs_exp19_delta']} diffs={m['diffs']} qoy={m['qoy_e2e']} lz4={m['lz4_fast']}")
    lines.append(f"I420 total: items={i420['items']} ref21={i420['ref21yuv']} exp19={i420['exp19yuv']} delta={i420['ref21yuv']-i420['exp19yuv']} "
                 f"diffs={i420['diffs']} wins/ties/losses vs QOY3={i420['wins_qoy3']}/{i420['ties_qoy3']}/{i420['losses_qoy3']} lz4={i420['lz4_fast']}")
    lines.append(f"YUVA total: items={yuva['items']} ref21={yuva['ref21yuv']} exp19={yuva['exp19yuv']} delta={yuva['ref21yuv']-yuva['exp19yuv']} diffs={yuva['diffs']} lz4={yuva['lz4_fast']}")
    lines.append(f"TOTAL: items={tot['items']} ref21={tot['ref21yuv']} exp19={tot['exp19yuv']} delta={tot['ref21yuv']-tot['exp19yuv']} diffs={tot['diffs']} lz4={tot['lz4_fast']}")
    lines.append(f"stream sha ref21={sha_a.hexdigest()} exp19={sha_b.hexdigest()} match={sha_a.hexdigest()==sha_b.hexdigest()}")
    lines.append(f"cross_decode_failures={len(cross_fail)} {cross_fail[:5]}")
    text = "\n".join(lines)
    print(text)
    (RES / "verify_420.txt").write_text(text + "\n", encoding="utf-8")
    if dump_diffs or cross_fail:
        raise SystemExit(1)
if __name__ == "__main__":
    main()
