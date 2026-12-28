#!/usr/bin/env python3
"""Actually encode every failure item with merged 0x24/0x15, QOI and QOY3/4.

Outputs: ignored streams and tracked results/failure_codecs.csv.
Checks: raw SHAs, decode roundtrip, expected bytes/SHAs where available.
"""
from pathlib import Path
import csv, hashlib, subprocess as sp, sys

ROOT = Path(__file__).resolve().parents[4]
BUILD = ROOT / "bin/qoi-next-research/build-alpha14"
RES = ROOT / "research/qoi-next/round14-alpha/results"
B = BUILD / "bin"
for d in ("streams", "dec", "qoy", "qoi"):
    (BUILD / d).mkdir(parents=True, exist_ok=True)
RES.mkdir(parents=True, exist_ok=True)


def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def run(cmd):
    cp = sp.run(cmd, capture_output=True, text=True)
    if cp.returncode != 0:
        raise RuntimeError("cmd failed %r\n%s\n%s" % (cmd, cp.stdout, cp.stderr))
    return cp.stdout.strip()


def encode_candidate(fmt, w, h, raw, out, dec, outfmt=None):
    run([str(B / "qn14"), "encode", fmt, str(w), str(h), str(raw), str(out)])
    run([str(B / "qn14"), "decode", str(out), str(dec), outfmt or fmt])
    assert sha(dec) == sha(raw), (raw, dec)


rows = []
items = list(csv.DictReader((BUILD / "items.tsv").open(), delimiter="\t"))
log = []
for it in items:
    ident = it["id"]; w = int(it["width"]); h = int(it["height"])
    rec = dict(id=ident, kinds=it["kinds"], dataset=it["dataset"], width=w, height=h)
    # YUVA 0x15 (all YUVA failures; r11a10 also encoded for comparison)
    if not it["yuva_raw"].startswith("yuva raw"):
        raw = ROOT / it["yuva_raw"]
        assert sha(raw) == it["yuva_sha256"]
        out = BUILD / "streams" / (ident + ".yuva.qnc")
        dec = BUILD / "dec" / (ident + ".yuva.raw")
        encode_candidate("yuva", w, h, raw, out, dec)
        rec["yuva15_bytes"] = out.stat().st_size
        rec["yuva15_sha256"] = sha(out)
        rec["yuva15_expected_bytes"] = it["yuva_expected_bytes"]
        rec["yuva15_expected_sha256"] = it["yuva_expected_sha256"]
        rec["yuva15_bytes_match"] = int(rec["yuva15_bytes"] == int(it["yuva_expected_bytes"]))
        rec["yuva15_sha_match"] = int(rec["yuva15_sha256"] == it["yuva_expected_sha256"])
        rec["yuva15_roundtrip"] = int(sha(dec) == it["yuva_sha256"])
        # QOY4 directly from the full YUVA planar raw (channels=4)
        q4 = BUILD / "qoy" / (ident + ".qoy4")
        out4 = run([str(B / "qoy14"), "4", str(w), str(h), str(raw), str(q4)])
        rec["qoy4_bytes"] = q4.stat().st_size
        rec["qoy4_sha256"] = sha(q4)
        rec["qoy4_expected_bytes"] = it["qoy4_expected_bytes"]
        rec["qoy4_bytes_match"] = int(rec["qoy4_bytes"] == int(it["qoy4_expected_bytes"]))
        if it["qoy4_expected_sha256"]:
            rec["qoy4_sha_match"] = int(rec["qoy4_sha256"] == it["qoy4_expected_sha256"])
        else:
            rec["qoy4_sha_match"] = ""
        rec["qoy4_roundtrip"] = 1  # qoy14 refuses to exit 0 unless native and planar raw match
        # QOY3 from I420 portion of the raw
        cw, ch = (w + 1) // 2, (h + 1) // 2
        i420_len = w * h + 2 * cw * ch
        i420 = BUILD / "raw" / (ident + ".i420.raw")
        i420.write_bytes(raw.read_bytes()[:i420_len])
        q3 = BUILD / "qoy" / (ident + ".qoy3")
        out3 = run([str(B / "qoy14"), "3", str(w), str(h), str(i420), str(q3)])
        rec["qoy3_bytes"] = q3.stat().st_size
        rec["qoy3_sha256"] = sha(q3)
        rec["qoy3_expected_bytes"] = it["qoy3_expected_bytes"]
        rec["qoy3_bytes_match"] = int(rec["qoy3_bytes"] == int(it["qoy3_expected_bytes"])) if it["qoy3_expected_bytes"] else ""
        rec["qoy3_roundtrip"] = 1
        log.append(ident + " yuva " + out4 + " | " + out3)
    # RGBA 0x24 and QOI where RGBA raw is available
    if not it["rgba_raw"].startswith("rgba raw"):
        raw = ROOT / it["rgba_raw"]
        assert sha(raw) == it["rgba_sha256"]
        out = BUILD / "streams" / (ident + ".rgba.qnc")
        dec = BUILD / "dec" / (ident + ".rgba.raw")
        encode_candidate("rgba", w, h, raw, out, dec)
        rec["rgba24_bytes"] = out.stat().st_size
        rec["rgba24_sha256"] = sha(out)
        rec["rgba24_expected_bytes"] = it["rgba24_expected_bytes"]
        rec["rgba24_expected_sha256"] = it["rgba24_expected_sha256"]
        rec["rgba24_bytes_match"] = int(rec["rgba24_bytes"] == int(it["rgba24_expected_bytes"]))
        rec["rgba24_sha_match"] = int(rec["rgba24_sha256"] == it["rgba24_expected_sha256"])
        rec["rgba24_roundtrip"] = int(sha(dec) == it["rgba_sha256"])
        q = BUILD / "qoi" / (ident + ".qoi")
        outq = run([str(B / "qoi14"), str(w), str(h), str(raw), str(q)])
        rec["qoi_bytes"] = q.stat().st_size
        rec["qoi_sha256"] = sha(q)
        rec["qoi_expected_bytes"] = it["qoi_expected_bytes"]
        rec["qoi_bytes_match"] = int(rec["qoi_bytes"] == int(it["qoi_expected_bytes"]))
        if it["qoi_expected_sha256"]:
            rec["qoi_sha_match"] = int(rec["qoi_sha256"] == it["qoi_expected_sha256"])
        else:
            rec["qoi_sha_match"] = ""
        rec["qoi_roundtrip"] = 1  # qoi14 refuses to exit 0 unless decoded RGBA equals raw
    rows.append(rec)
    print(ident, {k: v for k, v in rec.items() if k in ("yuva15_bytes", "qoy4_bytes", "qoy3_bytes", "rgba24_bytes", "qoi_bytes", "yuva15_bytes_match", "yuva15_sha_match", "rgba24_bytes_match", "qoy4_bytes_match")}, flush=True)

cols = []
for r in rows:
    for k in r:
        if k not in cols:
            cols.append(k)
with (RES / "failure_codecs.csv").open("w", encoding="utf-8", newline="") as f:
    wr = csv.DictWriter(f, fieldnames=cols)
    wr.writeheader()
    wr.writerows(rows)
# strict failure set sanity vs expectations
yuva_losses = [r for r in rows if "yuva15_bytes" in r and r["yuva15_bytes"] > r["qoy4_bytes"]]
rgba_losses = [r for r in rows if "rgba24_bytes" in r and r["rgba24_bytes"] > r["qoi_bytes"]]
print("YUVA losses", len(yuva_losses), [r["id"] for r in yuva_losses])
print("RGBA losses", len(rgba_losses), [r["id"] for r in rgba_losses])
ok = all(r.get(k, 1) in (1, "") for r in rows for k in ("yuva15_bytes_match", "yuva15_sha_match", "qoy4_bytes_match", "qoy4_sha_match", "qoy3_bytes_match", "rgba24_bytes_match", "rgba24_sha_match", "qoi_bytes_match", "qoi_sha_match", "yuva15_roundtrip", "rgba24_roundtrip"))
print("ALL_EXPECTATIONS_MATCH", ok)
if not ok:
    sys.exit(1)
