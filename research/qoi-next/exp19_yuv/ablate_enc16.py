#!/usr/bin/env python3
"""Byte ablation for exp19 enc16: variants of qoi_yuv.h on i420_strat / bear_i420 / new4_i420."""
import csv, os, shutil, subprocess as sp, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/exp19_yuv"
B = ROOT / "bin/qoi-next-research/build-exp19-yuv"
P = ROOT / "research/qoi-next/perf14"
AB = B / "ablation"
AB.mkdir(parents=True, exist_ok=True)
base = (E / "qoi_yuv.h").read_text()
variants = {}
variants["base19"] = base
variants["esc2_w3"] = base.replace("if (w == 4u && c > 6u) {", "if ((w == 3u || w == 4u) && c > 6u) {", 1)
variants["half_always"] = base.replace("if (!(m0 & hm) || !(m1 & hm)) {", "(void)hm; if (1) {", 1)
variants["tie35_old"] = base.replace("if (w >= 3u && w <= 4u) {", "if (w >= 3u) {", 1)
variants["tail_old"] = base.replace("if (pw == 32u && rows == 2u) {", "if (0 && pw == 32u && rows == 2u) {", 1)
def run(name, text):
    d = AB / name
    d.mkdir(parents=True, exist_ok=True)
    (d / "qoi_yuv.h").write_text(text)
    (d / "qoi_yuv_api.h").write_bytes((E / "qoi_yuv_api.h").read_bytes())
    (d / "plugin.c").write_bytes((E / "exp19_plugin.c").read_bytes())
    so = d / "v.so"
    r = sp.run(["gcc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-fPIC", "-shared",
                "-I" + str(d), "-I" + str(P / "plugins"), "-DQY_NAME=\"" + name + "\"", str(d / "plugin.c"), "-o", str(so)], capture_output=True, text=True)
    if r.returncode != 0:
        print(name, "COMPILE FAIL", r.stderr[-500:])
        return None
    out = {}
    for m in ["i420_strat", "bear_i420", "new4_i420"]:
        ver = d / (m + ".verify.csv")
        raw = d / (m + ".raw.csv")
        args = [str(B / "perf_driver"), "--manifest", str(P / "manifests" / (m + ".tsv")), "--format", "i420",
                "--cpu", "9", "--modes", "public", "--ops", "encode", "--samples", "0", "--no-verify",
                "--out", str(raw), "--verify-out", str(ver), "--plugin", str(so) + ":" + name]
        r = sp.run(args, capture_output=True, text=True)
        if r.returncode != 0:
            print(name, m, "RUN FAIL", r.stderr[-300:])
            return None
        rows = list(csv.DictReader(ver.open()))
        out[m] = sum(int(x["stream_bytes"]) for x in rows)
    return out
res = {}
for name, text in variants.items():
    v = run(name, text)
    if v is not None:
        res[name] = v
        print(name, v, flush=True)
print("--- deltas vs base19 ---")
b = res["base19"]
for name, v in res.items():
    if name == "base19":
        continue
    print(name, {m: v[m] - b[m] for m in v})
