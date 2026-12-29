#!/usr/bin/env python3
"""Byte ablations of exp18_yuv encoder decisions (variants generated into ignored build dir)."""
import csv, json, os, subprocess as sp
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/exp18_yuv"
B = ROOT / "bin/qoi-next-research/build-exp18-yuv"
P = ROOT / "research/qoi-next/perf14"
W = B / "ablation" / "work"
W.mkdir(parents=True, exist_ok=True)
src = (E / "qoi_yuv_api.h").read_text()
base = (E / "qoi_yuv.h").read_text()
esc_old = """    if ((w == 3u || w == 4u) && c > 6u) {
        costs[6] = ((2u * n + 7u) >> 3) + qn_count_ge2(d0, d1, 2u, 3u);
    } else if (w >= 5u && c >= 4u) {
        if (c <= 8u) costs[6] = ((2u * n + 7u) >> 3) + qn_count_ge2(d0, d1, 2u, 3u);
        else costs[7] = ((4u * n + 7u) >> 3) + qn_count_ge2(d0, d1, 8u, 15u);
    }"""
esc_new = """    if ((w == 3u || w == 4u) && c > 6u) {
        costs[6] = ((2u * n + 7u) >> 3) + qn_count_ge2(d0, d1, 2u, 3u);
    } else if (w >= 5u && c >= 4u) {
        costs[6] = ((2u * n + 7u) >> 3) + qn_count_ge2(d0, d1, 2u, 3u);
        costs[7] = ((4u * n + 7u) >> 3) + qn_count_ge2(d0, d1, 8u, 15u);
    }"""
variants = {}
variants["base"] = base
v = base.replace(esc_old, esc_new)
assert v != base
variants["fullesc"] = v
v2 = base.replace("        int eval = 0;", "        int eval = 1;").replace("        if (eval) {\n            qn_plan(&pl, d0, d1, m0, m1, n, wl);", "        if (eval) {\n            pred = 0;\n            qn_plan(&pl, d0, d1, m0, m1, n, wl);")
assert v2 != base
variants["fullpred"] = v2
v3 = v.replace("        int eval = 0;", "        int eval = 1;").replace("        if (eval) {\n            qn_plan(&pl, d0, d1, m0, m1, n, wl);", "        if (eval) {\n            pred = 0;\n            qn_plan(&pl, d0, d1, m0, m1, n, wl);")
variants["fullboth"] = v3
for name, hdr in variants.items():
    d = W / name
    d.mkdir(exist_ok=True)
    (d / "qoi_yuv.h").write_text(hdr)
    shutil_copy = src
    (d / "qoi_yuv_api.h").write_text(shutil_copy)
    (d / "exp18_plugin.c").write_text((E / "exp18_plugin.c").read_text())
    sp.run(["gcc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-fPIC", "-shared",
            "-I" + str(d), "-I" + str(P / "plugins"), "-DQY_NAME=\"" + name + "\"",
            str(d / "exp18_plugin.c"), "-o", str(B / "plugins" / ("ab_" + name + ".so"))], check=True)
manifests = [("yuva_full119", "yuva"), ("yuva_strat", "yuva"), ("i420_strat", "i420"),
             ("new4_i420", "i420"), ("new4_yuva", "yuva"), ("bear_i420", "i420"), ("bear_yuva", "yuva")]
out = {}
for name in variants:
    per = {}
    for m, fmt in manifests:
        od = B / "ablation" / ("run_" + name + "_" + m)
        od.mkdir(parents=True, exist_ok=True)
        ver = od / "verify.csv"
        args = [str(B / "perf_driver"), "--manifest", str(P / "manifests" / (m + ".tsv")), "--format", fmt,
                "--cpu", "9", "--modes", "public", "--ops", "encode,decode", "--samples", "0",
                "--out", str(od / "raw.csv"), "--verify-out", str(ver),
                "--plugin", str(B / "plugins" / ("ab_" + name + ".so")) + ":" + name]
        r = sp.run(args, cwd=ROOT, capture_output=True, text=True)
        if r.returncode != 0:
            raise SystemExit(name + " " + m + " rc=" + str(r.returncode) + r.stderr[-500:])
        rows = list(csv.DictReader(ver.open()))
        for row in rows:
            if int(row["own_public_ok"]) != 1:
                raise SystemExit("verify fail " + name + " " + m + " " + row["item"])
            per[(m, row["item"])] = int(row["stream_bytes"])
    out[name] = per
    print(name, "total yuv bytes", sum(per.values()), flush=True)
# compare
ref = out["base"]
summary = {}
for name in variants:
    per = out[name]
    yuvl = [k for k in ref]
    d = sum(per[k] - ref[k] for k in yuvl)
    flips = []
    for k in yuvl:
        if per[k] != ref[k]:
            flips.append({"manifest": k[0], "item": k[1], "base": ref[k], "variant": per[k], "delta": per[k] - ref[k]})
    summary[name] = {"delta_bytes": d, "changed_items": len(flips), "top": sorted(flips, key=lambda x: -abs(x["delta"]))[:12]}
print(json.dumps(summary, indent=1))
(E / "results" / "ablation_encoder.json").write_text(json.dumps(summary, indent=1))