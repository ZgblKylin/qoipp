#!/usr/bin/env python3
"""Independent artifact audit: re-hash dumped streams with Python hashlib and
check full-stream framing (magic/header/tail/CRC) for candidate QNA9 and
upstream QOI/QOY files against results/comparison.csv."""
import csv
import hashlib
import json
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
RES = os.path.join(HERE, "results")
DUMP = os.path.join(ROOT, "bin/qoi-next-research/build-alpha9/streams")


def sha(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def u64(b, o):
    return struct.unpack_from("<Q", b, o)[0]


def main():
    rows = list(csv.DictReader(open(os.path.join(RES, "comparison.csv"), encoding="utf-8")))
    issues = []
    counts = {"rows": len(rows), "sha_checked": 0, "sha_match": 0, "qna9_framing": 0, "qoi_framing": 0, "qoy_framing": 0, "qna9_streams": 0, "qoi_streams": 0, "qoy_streams": 0}
    for r in rows:
        sid, st = r["id"], r["set"]
        files = {
            "rgba": (os.path.join(DUMP, st, sid + ".qna9-rgba"), "rgba32_sha256", r["rgba32_bytes"]),
            "yuva": (os.path.join(DUMP, st, sid + ".qna9-yuva"), "yuva_sha256", r["yuva_bytes"]),
            "qoi": (os.path.join(DUMP, "upstream", sid + ".qoi-rgba"), "qoi_rgba_sha256", r["qoi_rgba_bytes"]),
            "qoy": (os.path.join(DUMP, "upstream", sid + ".qoy4"), "qoy4_sha256", r["qoy4_bytes"]),
        }
        for k, (p, col, blen) in files.items():
            if not os.path.exists(p):
                issues.append("%s/%s missing %s" % (st, sid, k)); continue
            h = sha(p)
            counts["sha_checked"] += 1
            if h != r[col]:
                issues.append("%s/%s %s sha mismatch" % (st, sid, k))
            else:
                counts["sha_match"] += 1
            data = open(p, "rb").read()
            if len(data) != int(blen):
                issues.append("%s/%s %s length %d != csv %s" % (st, sid, k, len(data), blen))
            if k in ("rgba", "yuva"):
                counts["qna9_streams"] += 1
                layout = 0 if k == "rgba" else 1
                ok = (len(data) >= 32 and data[:4] == b"QNA9" and data[4] == 1 and data[5] == layout and
                      data[6] == 1 and data[7] == 20 and zlib.crc32(data[:16]) == u32(data, 16))
                if ok:
                    pbits = u64(data, len(data) - 12); pbytes = (pbits + 7) // 8
                    ok = (20 + pbytes + 12 == len(data) and zlib.crc32(data[20:20 + pbytes]) == u32(data, len(data) - 4))
                    if ok and (pbits & 7):
                        ok = (data[20 + pbytes - 1] >> (pbits & 7)) == 0
                if ok:
                    counts["qna9_framing"] += 1
                else:
                    issues.append("%s/%s QNA9 framing invalid" % (st, sid))
            elif k == "qoi":
                counts["qoi_streams"] += 1
                ok = (len(data) >= 22 and data[:4] == b"qoif" and data[12] == 4 and data[-8:] == b"\x00\x00\x00\x00\x00\x00\x00\x01")
                if ok: counts["qoi_framing"] += 1
                else: issues.append("%s/%s QOI framing invalid" % (st, sid))
            else:
                counts["qoy_streams"] += 1
                ok = (len(data) >= 22 and data[:4] == b"qoyf" and data[-8:] == b"\xff" * 8)
                if ok: counts["qoy_framing"] += 1
                else: issues.append("%s/%s QOY framing invalid" % (st, sid))
        # qoi3 / qoy3 optional controls
        for k, p, col in (("qoi3", os.path.join(DUMP, "upstream", sid + ".qoi-rgb"), "qoi_rgb_sha256"),
                          ("qoy3", os.path.join(DUMP, "upstream", sid + ".qoy3"), "qoy3_sha256")):
            if os.path.exists(p) and r[col]:
                counts["sha_checked"] += 1
                if sha(p) == r[col]: counts["sha_match"] += 1
                else: issues.append("%s/%s %s sha mismatch" % (st, sid, k))
    out = {"schema": "qoi-next-alpha9-artifact-audit-v1", "passed": len(issues) == 0,
           "counts": counts, "issues": issues[:100]}
    with open(os.path.join(RES, "artifact_sha_check.json"), "w", encoding="utf-8") as f:
        json.dump(out, f, ensure_ascii=False, indent=1)
    print("artifact audit:", "PASS" if out["passed"] else "FAIL", counts, "issues=", len(issues))
    for x in issues[:10]: print("  -", x)
    return 0 if out["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
