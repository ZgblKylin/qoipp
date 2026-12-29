#!/usr/bin/env python3
"""c99ref15 stream-equivalence checks against c99ref14.

Covers CRC-32/IEEE vs zlib (1288 cases), the fixed 29 bench-round items and
YUVA119 (encoded bytes equal c99ref14, recorded stream SHA/bytes). Raw inputs
are read-only; all build/scratch outputs stay under ignored build-ref15.
"""
import csv, ctypes as ct, hashlib, json, random, subprocess, sys, zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
CORE = HERE.parent
ROOT = CORE.parents[2]
BUILD = ROOT / "bin/qoi-next-research/build-ref15"
OUT = BUILD / "streams"
RESULTS = CORE / "results"
T = ROOT / "research/qoi-next/bench-rounds/template"
ADAPTER = ROOT / "research/qoi-next/bench-rounds/adapters/round14/r14_c99ref14.c"

def sha(b): return hashlib.sha256(b).hexdigest()

def build_plugin(header, out):
    subprocess.run(["gcc", "-O2", "-std=c99", "-fPIC", "-shared", "-Wall", "-Wextra", "-Werror",
                    "-I" + str(T), "-I" + str(header), str(ADAPTER), "-o", str(out)], check=True)

def load(path):
    a = ct.CDLL(str(path))
    for name in ("qnb_encode", "qnb_decode"):
        f = getattr(a, name)
        f.argtypes = [ct.c_void_p, ct.c_size_t, ct.c_uint32, ct.c_uint32, ct.c_int,
                      ct.POINTER(ct.c_void_p), ct.POINTER(ct.c_size_t)]
        f.restype = ct.c_int
    a.qnb_free.argtypes = [ct.c_void_p]
    a.qnb_free.restype = None
    return a

def call(a, op, row, fmt, b):
    addr, n = ct.c_void_p(), ct.c_size_t()
    rc = getattr(a, "qnb_" + op)(b, len(b), int(row["width"]), int(row["height"]), fmt,
                                ct.byref(addr), ct.byref(n))
    assert rc == 0, (op, row.get("id") or row.get("item"), rc)
    out = ct.string_at(addr, n.value)
    a.qnb_free(addr)
    return out

def read_csv(path, delim=","):
    with open(path, encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f, delimiter=delim))

def crc_check():
    src = OUT / "crc15.c"
    src.write_text('#define QOI_NEXT_IMPLEMENTATION\n#include "qoi_next.h"\n'
                   'uint32_t checksum(const uint8_t *src, size_t n) { return qn_crc32(src, n); }\n')
    so = OUT / "crc15.so"
    subprocess.run(["gcc", "-std=c99", "-O2", "-fPIC", "-shared", "-I", str(CORE), str(src), "-o", str(so)], check=True)
    lib = ct.CDLL(str(so))
    fn = lib.checksum
    fn.argtypes = [ct.c_void_p, ct.c_size_t]
    fn.restype = ct.c_uint32
    rng = random.Random(1412)
    block = rng.randbytes(1048576)
    cases = ([b"123456789"] + [block[:n] for n in list(range(1025)) + [4095, 4096, 4097, 65535, 65536, 1048576]]
             + [bytes([n]) for n in range(256)])
    bad = 0
    for a in cases:
        if fn(a, len(a)) != zlib.crc32(a):
            bad += 1
    print("crc15 zlib cases", len(cases), "mismatches", bad, flush=True)
    return {"cases": len(cases), "mismatches": bad, "algo": "CRC-32/IEEE vs zlib.crc32"}

def main():
    OUT.mkdir(parents=True, exist_ok=True)
    RESULTS.mkdir(parents=True, exist_ok=True)
    build_plugin(CORE, OUT / "ref15.so")
    build_plugin(ROOT / "research/qoi-next/c99ref14", OUT / "ref14.so")
    lib = {"ref15": load(OUT / "ref15.so"), "ref14": load(OUT / "ref14.so")}
    crc = crc_check()

    fixed_rows = []
    for layout in ("rgb", "rgba", "i420", "yuva"):
        fmt = {"rgb": 0, "rgba": 1, "i420": 2, "yuva": 3}[layout]
        rows = read_csv(ROOT / "research/qoi-next/bench-rounds/manifests" / (layout + "_main.tsv"), "\t")
        for row in rows:
            raw = (ROOT / row["raw_path"]).read_bytes()
            assert sha(raw) == row["raw_sha256"], ("raw sha", row["id"])
            s15 = call(lib["ref15"], "encode", row, fmt, raw)
            s14 = call(lib["ref14"], "encode", row, fmt, raw)
            eq = s15 == s14
            d15 = call(lib["ref15"], "decode", row, fmt, s15) == raw
            d14 = call(lib["ref14"], "decode", row, fmt, s15) == raw
            fixed_rows.append({"id": row["id"], "layout": layout, "bytes": len(s15), "sha256": sha(s15),
                               "eq_ref14": int(eq), "ref15_decode_ok": int(d15), "ref14_decode_ok": int(d14)})
            assert eq and d15 and d14, ("fixed", layout, row["id"])
        print("fixed", layout, len(rows), flush=True)
    with open(OUT / "fixed29.csv", "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(fixed_rows[0].keys())); w.writeheader(); w.writerows(fixed_rows)
    fixed_ok = sum(r["eq_ref14"] for r in fixed_rows)

    ref = {r["item"]: r for r in read_csv(ROOT / "research/qoi-next/yuva11/results/comparison.csv")}
    man = read_csv(ROOT / "research/qoi-next/perf14/manifests/yuva_full119.tsv", "\t")
    yuva_rows = []
    for row in man:
        raw = (ROOT / row["raw_path"]).read_bytes()
        assert sha(raw) == row["raw_sha256"], ("raw sha", row["id"])
        s15 = call(lib["ref15"], "encode", row, 3, raw)
        s14 = call(lib["ref14"], "encode", row, 3, raw)
        rec = ref[row["id"]]
        eq = s15 == s14
        sha_ok = sha(s15) == rec["stream_sha256"]
        bytes_ok = len(s15) == int(rec["total_bytes"])
        d15 = call(lib["ref15"], "decode", row, 3, s15) == raw
        d14 = call(lib["ref14"], "decode", row, 3, s15) == raw
        yuva_rows.append({"id": row["id"], "bytes": len(s15), "sha256": sha(s15), "eq_ref14": int(eq),
                          "sha_recorded_ok": int(sha_ok), "bytes_recorded_ok": int(bytes_ok),
                          "ref15_decode_ok": int(d15), "ref14_decode_ok": int(d14)})
        assert eq and sha_ok and bytes_ok and d15 and d14, ("yuva", row["id"], eq, sha_ok, bytes_ok, d15, d14)
    with open(OUT / "yuva119.csv", "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(yuva_rows[0].keys())); w.writeheader(); w.writerows(yuva_rows)
    print("yuva119", len(yuva_rows), flush=True)

    summary = {
        "task": "c99ref15",
        "crc_vs_zlib": crc,
        "fixed29": {"count": len(fixed_rows), "bytes_equal_ref14": fixed_ok,
                    "total_bytes": sum(r["bytes"] for r in fixed_rows),
                    "per_layout": {l: sum(1 for r in fixed_rows if r["layout"] == l) for l in ("rgb", "rgba", "i420", "yuva")}},
        "yuva119": {"count": len(yuva_rows), "bytes_equal_ref14": sum(r["eq_ref14"] for r in yuva_rows),
                    "sha_recorded_ok": sum(r["sha_recorded_ok"] for r in yuva_rows),
                    "bytes_recorded_ok": sum(r["bytes_recorded_ok"] for r in yuva_rows),
                    "total_bytes": sum(r["bytes"] for r in yuva_rows)},
        "note": "encoded bytes compared against fresh c99ref14 build; YUVA119 SHA/bytes against yuva11/results/comparison.csv; details in ignored build-ref15/streams/",
    }
    (RESULTS / "streams_summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(summary, ensure_ascii=False, indent=2))

if __name__ == "__main__":
    main()
