#!/usr/bin/env python3
"""Build and test the geom13 geometry-extension prototype against c99ref12.

All generated raw/streams and binaries stay in ignored
bin/qoi-next-research/build-geom13/. Small summary JSON/CSV go to
research/qoi-next/geom13/results/. No performance measurements.
"""
import json
import os
import random
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
GEOM = HERE.parent
ROOT = GEOM.parents[2]
BUILD = ROOT / "bin" / "qoi-next-research" / "build-geom13"
RESULTS = GEOM / "results"
PROTO_INC = ROOT / "research" / "qoi-next" / "geom13" / "proto"
BASE_INC = ROOT / "research" / "qoi-next" / "c99ref12"

NAMES = ["RGB24", "RGBA32", "I420", "YUVA420P", "I422", "YUVA422P", "I444", "YUVA444P"]
FLAGS = [0x00, 0x24, 0x01, 0x15, 0x41, 0x55, 0x81, 0x95]
SX = [1, 1, 2, 2, 2, 2, 1, 1]
SY = [1, 1, 2, 2, 1, 1, 1, 1]
ALPHA = [0, 1, 0, 1, 0, 1, 0, 1]
ROW = [0, 0, 0, 1, 0, 1, 0, 1]


def run(cmd, check=False):
    p = subprocess.run(cmd, cwd=str(ROOT), stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if check and p.returncode != 0:
        raise RuntimeError("command failed (%d): %s\n%s\n%s" % (p.returncode, " ".join(map(str, cmd)), p.stdout, p.stderr))
    return p


def planes(fmt, w, h):
    if fmt < 2:
        return [("packed", w, h, 4 if fmt == 1 else 3)]
    cw = (w + SX[fmt] - 1) // SX[fmt]
    ch = (h + SY[fmt] - 1) // SY[fmt]
    out = [("Y", w, h, 1), ("U", cw, ch, 1), ("V", cw, ch, 1)]
    if ALPHA[fmt]:
        out.append(("A", w, h, 1))
    return out


def raw_size(fmt, w, h):
    if fmt < 2:
        return w * h * (4 if fmt == 1 else 3)
    cw = (w + SX[fmt] - 1) // SX[fmt]
    ch = (h + SY[fmt] - 1) // SY[fmt]
    return w * h + 2 * cw * ch + (w * h if ALPHA[fmt] else 0)


def sample(pat, x, y, c, seed, rng):
    if pat == "zero":
        return 0
    if pat == "const":
        return (0x31 + c * 17 + seed) & 255
    if pat == "gradient":
        return (x * 7 + y * 13 + c * 29 + seed) & 255
    if pat == "rowrep":
        yy = (y & 1) if y >= 2 else y
        return (0x400 + c * 0x100 + yy * 0x9E3779B9 + x * 0x85EBCA6B + seed) & 255
    if pat == "sparse":
        return ((x + y * 3 + c * 5 + (seed & 15)) % 11 == 0) * rng.randrange(256) & 255
    return rng.randrange(256)


def gen_raw(fmt, w, h, pat, seed=12345):
    rng = random.Random(seed * 65537 + fmt * 257 + w * 31 + h)
    buf = bytearray(raw_size(fmt, w, h))
    if fmt < 2:
        ch = 4 if fmt == 1 else 3
        off = 0
        for y in range(h):
            for x in range(w):
                for c in range(ch):
                    buf[off] = sample(pat, x, y, c, seed, rng)
                    off += 1
        return bytes(buf)
    off = 0
    for p, (_, pw, ph, _) in enumerate(planes(fmt, w, h)):
        for y in range(ph):
            for x in range(pw):
                if pat == "random":
                    buf[off] = rng.randrange(256)
                else:
                    buf[off] = sample(pat, x, y, p, seed + p * 0x9E3779B9, rng)
                off += 1
    return bytes(buf)


def compile_all():
    BUILD.mkdir(parents=True, exist_ok=True)
    common = ["gcc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Wpedantic", "-Wshadow", "-Werror"]
    cmds = [
        common + ["research/qoi-next/geom13/tests/geom13_test.c", "-o", "bin/qoi-next-research/build-geom13/geom13_test"],
        common + ["-I", str(PROTO_INC.relative_to(ROOT)), "research/qoi-next/geom13/tests/cli.c", "-o", "bin/qoi-next-research/build-geom13/cli_geom"],
        common + ["-I", str(BASE_INC.relative_to(ROOT)), "research/qoi-next/geom13/tests/cli.c", "-o", "bin/qoi-next-research/build-geom13/cli_base"],
    ]
    logs = []
    for c in cmds:
        p = run(c)
        logs.append("$ %s\nrc=%d\n%s%s" % (" ".join(c), p.returncode, p.stdout, p.stderr))
        if p.returncode != 0:
            (RESULTS / "compile.log").write_text("\n".join(logs), encoding="utf-8")
            raise RuntimeError("compile failed: " + " ".join(c))
    (RESULTS / "compile.log").write_text("\n".join(logs), encoding="utf-8")


def parse_count(text):
    out = {}
    for line in text.splitlines():
        if line.startswith("qoi_next.h:"):
            parts = line.replace(",", "").split()
            out["counted"] = int(parts[1])
            out["physical"] = int(parts[6])
        elif line.strip().startswith("module "):
            parts = line.split()
            out[parts[1]] = int(parts[2])
    return out


def flags_of(bin_path):
    p = run([str(bin_path), "flags"], check=True)
    acc = {}
    for line in p.stdout.splitlines():
        a = line.split()
        if len(a) == 4 and a[1] == "OK":
            acc[int(a[0], 16)] = (int(a[2].split("=")[1]), int(a[3].split("=")[1]))
    return acc


def main():
    RESULTS.mkdir(parents=True, exist_ok=True)
    compile_all()
    summary = {"task": "geom13", "baseline": "research/qoi-next/c99ref12/qoi_next.h", "tree": "tree-0d5c83f0c4888f01"}

    # Line counts.
    cp = run([sys.executable, "research/qoi-next/geom13/count_lines.py"], check=True)
    bp = run([sys.executable, "research/qoi-next/c99ref12/count_lines.py", "--functions"], check=True)
    cl, bl = parse_count(cp.stdout), parse_count(bp.stdout)
    summary["lines"] = {"baseline": bl, "prototype": cl, "delta_counted": cl["counted"] - bl["counted"],
                        "delta_physical": cl["physical"] - bl["physical"]}
    (RESULTS / "count_lines_proto.txt").write_text(cp.stdout, encoding="utf-8")
    (RESULTS / "count_lines_baseline.txt").write_text(bp.stdout, encoding="utf-8")

    # Built-in C tests.
    g = run([str(BUILD / "geom13_test")])
    (RESULTS / "geom13_test_stdout.txt").write_text(g.stdout + g.stderr, encoding="utf-8")
    summary["geom_test"] = {"returncode": g.returncode, "stdout": g.stdout.strip()}

    # Flags: each decoder must accept exactly its own known set.
    geom_flags = flags_of(BUILD / "cli_geom")
    base_flags = flags_of(BUILD / "cli_base")
    exp_geom = {FLAGS[i]: (i, ROW[i]) for i in range(8)}
    exp_base = {FLAGS[i]: (i, ROW[i]) for i in range(4)}
    summary["flags"] = {
        "geom_accepted": {("0x%02X" % k): v for k, v in sorted(geom_flags.items())},
        "baseline_accepted": {("0x%02X" % k): v for k, v in sorted(base_flags.items())},
        "geom_exact": geom_flags == exp_geom,
        "baseline_exact": base_flags == exp_base,
        "new_flags_rejected_by_baseline": all(FLAGS[i] not in base_flags for i in range(4, 8)),
    }

    tmp = BUILD / "tmp"
    tmp.mkdir(exist_ok=True)

    def write_raw(name, data):
        p = tmp / name
        p.write_bytes(data)
        return p

    # Cross-check old formats: byte-identical encoding + cross-decoding.
    old_dims = [(1, 1), (7, 5), (17, 5), (33, 3)]
    pats = ["zero", "const", "random", "rowrep"]
    old = {"cases": 0, "encode_equal": 0, "base_decodes_geom": 0, "geom_decodes_base": 0, "errors": []}
    for fmt in range(4):
        for (w, h) in old_dims:
            for pat in pats:
                old["cases"] += 1
                tag = "old_f%d_%dx%d_%s" % (fmt, w, h, pat)
                raw = gen_raw(fmt, w, h, pat)
                rp = write_raw(tag + ".raw", raw)
                base_st, geom_st = tmp / (tag + ".base.qnc2"), tmp / (tag + ".geom.qnc2")
                a = run([str(BUILD / "cli_base"), "encode", str(fmt), str(w), str(h), str(ROW[fmt]), str(rp), str(base_st)])
                b = run([str(BUILD / "cli_geom"), "encode", str(fmt), str(w), str(h), str(ROW[fmt]), str(rp), str(geom_st)])
                if a.returncode != 0 or b.returncode != 0:
                    old["errors"].append(tag + " encode rc %d/%d %s %s" % (a.returncode, b.returncode, a.stderr, b.stderr))
                    continue
                if base_st.read_bytes() == geom_st.read_bytes():
                    old["encode_equal"] += 1
                else:
                    old["errors"].append(tag + " streams differ")
                d1 = tmp / (tag + ".base_dec.raw")
                p1 = run([str(BUILD / "cli_base"), "decode", str(geom_st), str(d1)])
                if p1.returncode == 0 and d1.exists() and d1.read_bytes() == raw:
                    old["base_decodes_geom"] += 1
                else:
                    old["errors"].append(tag + " base decode geom rc=%d %s" % (p1.returncode, p1.stdout))
                d2 = tmp / (tag + ".geom_dec.raw")
                p2 = run([str(BUILD / "cli_geom"), "decode", str(base_st), str(d2)])
                if p2.returncode == 0 and d2.exists() and d2.read_bytes() == raw:
                    old["geom_decodes_base"] += 1
                else:
                    old["errors"].append(tag + " geom decode base rc=%d %s" % (p2.returncode, p2.stdout))
    summary["cross_old"] = old

    # New formats: prototype roundtrip + old baseline must reject their flags.
    new = {"cases": 0, "roundtrip_ok": 0, "baseline_reject_flags": 0, "errors": [], "bytes_by_format": {}}
    for fmt in range(4, 8):
        totalb = 0
        for (w, h) in old_dims:
            for pat in pats:
                new["cases"] += 1
                tag = "new_f%d_%dx%d_%s" % (fmt, w, h, pat)
                raw = gen_raw(fmt, w, h, pat)
                rp = write_raw(tag + ".raw", raw)
                st = tmp / (tag + ".geom.qnc2")
                a = run([str(BUILD / "cli_geom"), "encode", str(fmt), str(w), str(h), str(ROW[fmt]), str(rp), str(st)])
                if a.returncode != 0:
                    new["errors"].append(tag + " encode rc=%d %s" % (a.returncode, a.stdout))
                    continue
                totalb += st.stat().st_size
                dec = tmp / (tag + ".geom_dec.raw")
                b = run([str(BUILD / "cli_geom"), "decode", str(st), str(dec)])
                if b.returncode == 0 and dec.exists() and dec.read_bytes() == raw:
                    new["roundtrip_ok"] += 1
                else:
                    new["errors"].append(tag + " roundtrip rc=%d %s" % (b.returncode, b.stdout))
                bad = tmp / (tag + ".base_dec.raw")
                if bad.exists():
                    bad.unlink()
                c = run([str(BUILD / "cli_base"), "decode", str(st), str(bad)])
                if c.returncode == 4 and not bad.exists():
                    new["baseline_reject_flags"] += 1
                else:
                    new["errors"].append(tag + " baseline rc=%d out=%s" % (c.returncode, c.stdout))
        new["bytes_by_format"][NAMES[fmt]] = totalb
    summary["new_profiles"] = new

    # Boundary/raw-size table (independent expectation from the Python geometry).
    lines = ["dims,fmt,name,flags,planes,raw_bytes"]
    for (w, h) in [(1, 1), (2, 1), (1, 2), (3, 3), (7, 5), (17, 5), (33, 3), (65536, 1), (65536, 65536)]:
        for fmt in range(8):
            pl = "|".join("%s=%dx%d" % (n, pw, ph) for (n, pw, ph, _) in planes(fmt, w, h))
            rs = raw_size(fmt, w, h)
            rs_s = str(rs) if rs <= 0xFFFFFFFF else "ERR_LIMIT"
            lines.append("%dx%d,%d,%s,0x%02X,%s,%s" % (w, h, fmt, NAMES[fmt], FLAGS[fmt], pl, rs_s))
    (RESULTS / "boundary_vectors.csv").write_text("\n".join(lines) + "\n", encoding="utf-8")

    # Flag/geometry table.
    fl_lines = ["fmt,name,flags,layout,alpha,syntax,sampling,sx,sy,rowrun"]
    for i in range(8):
        f = FLAGS[i]
        fl_lines.append("%d,%s,0x%02X,%d,%d,%d,%d,%d,%d,%d" % (
            i, NAMES[i], f, f & 3, (f >> 2) & 1, (f >> 3) & 7, (f >> 6) & 3, SX[i], SY[i], ROW[i]))
    (RESULTS / "flags_map.csv").write_text("\n".join(fl_lines) + "\n", encoding="utf-8")

    ok = (g.returncode == 0 and summary["flags"]["geom_exact"] and summary["flags"]["baseline_exact"]
          and old["encode_equal"] == old["cases"] and old["base_decodes_geom"] == old["cases"]
          and old["geom_decodes_base"] == old["cases"] and new["roundtrip_ok"] == new["cases"]
          and new["baseline_reject_flags"] == new["cases"])
    summary["passed"] = ok
    (RESULTS / "summary.json").write_text(json.dumps(summary, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps(summary, indent=2, ensure_ascii=False))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
