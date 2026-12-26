#!/usr/bin/env python3
"""Independent artifact audit for yuva10 (task-50).

No C++ code is reused.  For each of the 45 items:
  * re-hash the actual v2 stream file and check manifest/comparison SHA+bytes;
  * parse the 20 B header / 12 B tail independently, verify header CRC,
    payload CRC, padding, total length, version 2/layout 1/flags 0x07;
  * re-hash the raw input and check its size/SHA against manifest;
  * re-hash and size-check the regenerated QOY4 / QOY3 upstream streams;
  * decode the v2 stream with the independent pure-Python decoder (yuva10_py)
    back to raw bytes and compare SHA-256 with the input raw;
  * compare the independent decoder's per-plane stats with plane_stats.csv;
  * check oracle columns: actual == review-rate9 yuva_flags7 estimate,
    actual <= old YUVA9 actual, QOY4/QOY3 actual same as alpha.csv.
Writes results/artifact_audit.json and logs/artifact_audit.log (or stdout).
"""
import csv
import hashlib
import json
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "../../.."))
BUILD = os.path.join(ROOT, "bin/qoi-next-research/build-yuva10")
STREAMS = os.path.join(BUILD, "streams")
RES = os.path.join(HERE, "results")
sys.path.insert(0, HERE)
import yuva10_py  # noqa: E402


class Audit:
    def __init__(self):
        self.checks = 0
        self.failures = 0
        self.messages = []

    def ck(self, ok, where, what):
        self.checks += 1
        if not ok:
            self.failures += 1
            msg = "%s: %s" % (where, what)
            self.messages.append(msg)
            print("FAIL " + msg, file=sys.stderr)


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            b = f.read(1 << 20)
            if not b:
                break
            h.update(b)
    return h.hexdigest()


def main():
    quick = "--quick" in sys.argv
    A = Audit()
    with open(os.path.join(RES, "manifest.csv"), newline="", encoding="utf-8") as f:
        manifest = list(csv.DictReader(f))
    with open(os.path.join(RES, "comparison.csv"), newline="", encoding="utf-8") as f:
        comp = {r["id"]: r for r in csv.DictReader(f)}
    with open(os.path.join(RES, "plane_stats.csv"), newline="", encoding="utf-8") as f:
        pstats = {}
        for r in csv.DictReader(f):
            pstats[(r["id"], r["plane"])] = r
    with open(os.path.join(RES, "totals.json"), encoding="utf-8") as f:
        totals = json.load(f)

    A.ck(len(manifest) == 45, "manifest", "45 rows")
    A.ck(len(comp) == 45, "comparison", "45 rows")
    A.ck(len(pstats) == 180, "plane_stats", "180 rows (45 x 4 planes)")
    total_v2 = 0
    total_payload_bits = 0
    planes = ["Y", "U", "V", "A"]
    for m in manifest:
        iid = m["id"]
        w = int(m["width"])
        h = int(m["height"])
        c = comp[iid]
        A.ck(str(w) == c["width"] and str(h) == c["height"], iid, "manifest/comparison dims")
        stream_path = os.path.join(STREAMS, m["stream_relpath"])
        A.ck(os.path.isfile(stream_path), iid, "v2 stream file exists")
        if not os.path.isfile(stream_path):
            continue
        data = open(stream_path, "rb").read()
        A.ck(len(data) == int(m["stream_bytes"]), iid, "manifest stream_bytes == file size")
        A.ck(len(data) == int(c["v2_bytes"]), iid, "comparison v2_bytes == file size")
        A.ck(hashlib.sha256(data).hexdigest() == m["stream_sha256"], iid, "manifest stream sha256")
        A.ck(m["stream_sha256"] == c["v2_sha256"], iid, "comparison v2 sha256 == manifest sha256")
        # independent header/tail parsing
        A.ck(len(data) >= 32, iid, "at least 32 B")
        A.ck(data[:4] == b"QNA9", iid, "magic QNA9")
        A.ck(data[4] == 2, iid, "version 2")
        A.ck(data[5] == 1, iid, "layout 1 YUVA420P")
        A.ck(data[6] == 0x07, iid, "flags 0x07")
        A.ck(data[7] == 20, iid, "header_bytes 20")
        A.ck(int.from_bytes(data[8:12], "little") == w, iid, "header width")
        A.ck(int.from_bytes(data[12:16], "little") == h, iid, "header height")
        A.ck(int.from_bytes(data[16:20], "little") == yuva10_py.crc32(data[:16]), iid, "header crc")
        pb = int.from_bytes(data[-12:-4], "little")
        stored = int.from_bytes(data[-4:], "little")
        pbytes = (pb + 7) // 8
        A.ck(20 + pbytes + 12 == len(data), iid, "total == 32 + ceil(payload_bits/8)")
        A.ck(yuva10_py.crc32(data[20:20 + pbytes]) == stored, iid, "payload crc")
        if pb & 7:
            A.ck(data[20 + pbytes - 1] >> (pb & 7) == 0, iid, "padding high bits zero")
        A.ck(pb == int(c["v2_payload_bits"]), iid, "payload_bits == comparison")
        A.ck(int(c["v2_payload_bytes"]) == pbytes, iid, "payload_bytes == comparison")
        A.ck(int(c["v2_bytes"]) == 32 + pbytes, iid, "v2_bytes == 32+payload_bytes")
        plane_bits = [int(c["v2_%s_bits" % x.lower()]) for x in planes]
        A.ck(sum(plane_bits) == pb, iid, "sum plane bits == payload_bits")
        if not quick:
            plane_rows = [pstats[(iid, p)] for p in planes]
            A.ck([int(r["payload_bits"]) for r in plane_rows] == plane_bits, iid, "plane_stats bits == comparison bits")
        total_v2 += len(data)
        total_payload_bits += pb
        # raw input
        raw_path = os.path.join(ROOT, m["raw_relpath"])
        A.ck(os.path.isfile(raw_path), iid, "raw file exists")
        raw = open(raw_path, "rb").read()
        cw = (w + 1) // 2
        ch = (h + 1) // 2
        A.ck(len(raw) == 2 * w * h + 2 * cw * ch, iid, "raw size formula W*H+2*cw*ch+W*H")
        A.ck(len(raw) == int(m["raw_bytes"]), iid, "manifest raw_bytes")
        A.ck(hashlib.sha256(raw).hexdigest() == m["raw_sha256"], iid, "manifest raw sha256")
        A.ck(m["raw_sha256"] == c["raw_sha256"], iid, "comparison raw sha256")
        # upstream streams
        for tag in ("qoy4", "qoy3"):
            up = os.path.join(STREAMS, "upstream", "%s.%s" % (iid, tag))
            A.ck(os.path.isfile(up), iid, "%s upstream stream exists" % tag)
            if os.path.isfile(up):
                ud = open(up, "rb").read()
                A.ck(len(ud) == int(c["%s_bytes" % tag]), iid, "%s bytes == comparison" % tag)
                A.ck(hashlib.sha256(ud).hexdigest() == c["%s_sha256" % tag], iid, "%s sha == comparison" % tag)
        A.ck(c["qoy4_roundtrip"] == "exact", iid, "QOY4 upstream block roundtrip exact")
        A.ck(c["qoy3_status"] == "encoded", iid, "QOY3 upstream actual encoded")
        A.ck(c["v2_roundtrip"] == "exact", iid, "C++ v2 roundtrip exact")
        A.ck(c["v2_stats_match"] == "1", iid, "C++ encoder/decoder stats equal")
        # oracle columns
        A.ck(c["oracle_match"] == "1", iid, "oracle match flag")
        A.ck(int(c["v2_bytes"]) == int(c["oracle_flags7_bytes"]), iid, "actual == review yuva_flags7 estimate")
        A.ck(int(c["v2_bytes"]) <= int(c["oracle_yuva_old_bytes"]), iid, "actual <= old YUVA9 actual")
        A.ck(int(c["qoy4_bytes"]) == int(c["oracle_qoy4_bytes"]), iid, "QOY4 actual == oracle")
        A.ck(int(c["qoy3_bytes"]) == int(c["oracle_qoy3_bytes"]), iid, "QOY3 actual == oracle")
        if not quick:
            try:
                dec = yuva10_py.decode(data)
            except Exception as e:  # noqa: BLE001
                A.ck(False, iid, "python decode failed: %r" % (e,))
                continue
            A.ck(hashlib.sha256(dec["raw"]).hexdigest() == m["raw_sha256"], iid, "independent Python decode == raw (sha256)")
            A.ck(dec["payload_bits"] == pb, iid, "python payload_bits")
            for ci, pname in enumerate(planes):
                st = dec["stats"][ci]
                row = pstats[(iid, pname)]
                A.ck(st["payload_bits"] == int(row["payload_bits"]), iid + "/" + pname, "py payload_bits == plane_stats")
                for key in ("row_flags", "row_copied_rows", "full_blocks", "tail_blocks", "tail_samples",
                            "tail_up_blocks", "left_blocks", "up_blocks", "zero_run_blocks",
                            "run_short_tags", "run_long_tokens", "run_tokens256", "run_segments", "max_run_blocks"):
                    A.ck(int(row[key]) == st[key], iid + "/" + pname, "py stats %s == plane_stats" % key)
            # run each check item once per plane is intentional for the exact field audit
    A.ck(total_v2 == 14344293, "totals", "sum actual v2 bytes == 14,344,293")
    A.ck(total_v2 == totals["v2_bytes"], "totals", "totals.json v2_bytes")
    A.ck(totals["qoy4_bytes"] == 19733097, "totals", "totals.json QOY4 == 19,733,097")
    A.ck(totals["v1_old_bytes"] == 14958975, "totals", "totals.json old YUVA9 == 14,958,975")
    A.ck(totals["wins"] == 34 and totals["ties"] == 0 and totals["losses"] == 11, "totals", "34/0/11")
    A.ck(totals["le_v1"] == 45, "totals", "45/45 <= old YUVA9")
    A.ck(totals["oracle_matches"] == 45, "totals", "45/45 oracle matches")
    A.ck(totals["failures"] == 0, "totals", "compare failures == 0")
    summary = dict(schema="qoi-next-yuva10-artifact-audit-v1", quick=quick,
                   items=len(manifest), streams=45, upstream_qoy4=45, upstream_qoy3=45,
                   checks=A.checks, failures=A.failures,
                   total_v2_bytes=total_v2, total_payload_bits=total_payload_bits,
                   messages=A.messages[:100])
    out = os.path.join(RES, "artifact_audit.json")
    with open(out, "w", encoding="utf-8") as f:
        json.dump(summary, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print("[audit] items=%d checks=%d failures=%d total_v2=%d total_payload_bits=%d quick=%s" %
          (len(manifest), A.checks, A.failures, total_v2, total_payload_bits, quick))
    for msg in A.messages[:20]:
        print("  - " + msg)
    return 0 if A.failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
