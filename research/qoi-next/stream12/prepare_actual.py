#!/usr/bin/env python3
"""stream12: regenerate read-only reference streams for actual design/regression sets.
All outputs go to ignored build-stream12; tracked results only summaries.
"""
import csv, hashlib, json, os, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
BUILD = os.path.join(ROOT, "bin", "qoi-next-research", "build-stream12")
REFGEN = os.path.join(BUILD, "refgen_yuva11")
QNREF = os.path.join(BUILD, "qnref")

def rel(p):
    return os.path.relpath(p, ROOT).replace(os.sep, "/")

def read_csv(relpath):
    with open(os.path.join(ROOT, relpath), newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))

def read_tsv(relpath):
    with open(os.path.join(ROOT, relpath), newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f, delimiter="\t"))

def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()

def uleb_len(v):
    n = 1
    while v >= 128:
        v >>= 7
        n += 1
    return n

def main():
    os.makedirs(BUILD, exist_ok=True)
    yrefdir = os.path.join(BUILD, "yuva_ref")
    yrefdir0d = os.path.join(BUILD, "yuva_ref_0d")
    irefdir = os.path.join(BUILD, "i420_ref")
    for d in (yrefdir, yrefdir0d, irefdir):
        os.makedirs(d, exist_ok=True)
    out = {"note": "actual streams regenerated from restored raw using read-only reference sources; all 119 old45+new74 and 306+14 are design/regression sets, not a new holdout."}

    # ---- YUVA11 actual 119 ----
    comp = read_csv("research/qoi-next/yuva11/results/comparison.csv")
    alpha = {r["id"]: r for r in read_tsv("research/qoi-next/alpha9/items_alpha9.tsv")}
    ym = []
    ym0d = []
    y_ok = 0
    y_sha_ok = 0
    y_bytes_ok = 0
    y_bits_ok = 0
    y_missing = []
    t0 = time.time()
    for r in comp:
        item = r["item"]; group = r["rate_group"]; w = int(r["width"]); h = int(r["height"])
        if group == "old45":
            raw_rel = alpha[item]["yuva420p"]
            cand = os.path.join(ROOT, raw_rel)
        else:
            cand = os.path.join(ROOT, "bin/qoi-next-research/build-round10-newdata/raw", item, "yuva420p.raw")
            if not os.path.exists(cand):
                cand = os.path.join(ROOT, "bin/qoi-next-research/build-round11-newdata/raw", item, "yuva420p.raw")
        if not os.path.exists(cand):
            y_missing.append(item); continue
        expect_raw = 2 * w * h + 2 * ((w + 1) // 2) * ((h + 1) // 2)
        if os.path.getsize(cand) != expect_raw:
            raise SystemExit("raw size mismatch %s %d != %d" % (item, os.path.getsize(cand), expect_raw))
        refp = os.path.join(yrefdir, item + ".qnc2")
        cp = subprocess.run([REFGEN, "2", str(w), str(h), cand, refp], capture_output=True, text=True)
        if cp.returncode != 0:
            raise SystemExit("refgen failed %s: %s %s" % (item, cp.stdout, cp.stderr))
        bits = int(cp.stdout.split("bits=")[1].split()[0])
        sha = sha256_file(refp)
        sz = os.path.getsize(refp)
        if sha == r["stream_sha256"]: y_sha_ok += 1
        else: raise SystemExit("SHA mismatch for regenerated actual %s: %s != %s" % (item, sha, r["stream_sha256"]))
        if sz == int(r["total_bytes"]): y_bytes_ok += 1
        else: raise SystemExit("bytes mismatch %s" % item)
        if bits == int(r["payload_bits"]): y_bits_ok += 1
        else: raise SystemExit("bits mismatch %s" % item)
        y_ok += 1
        ym.append((item, "15", w, h, rel(cand), rel(refp)))
        # optional legacy 0x0D control
        refp0d = os.path.join(yrefdir0d, item + ".qnc2")
        cp = subprocess.run([REFGEN, "1", str(w), str(h), cand, refp0d], capture_output=True, text=True)
        if cp.returncode != 0:
            raise SystemExit("refgen0d failed %s" % item)
        ym0d.append((item, "0d", w, h, rel(cand), rel(refp0d)))
    if y_missing:
        raise SystemExit("missing YUVA raw: %s" % y_missing)
    with open(os.path.join(BUILD, "actual_yuva.tsv"), "w", newline="") as f:
        f.write("id\tflags\tw\th\traw\tref\n")
        for row in ym:
            f.write("\t".join(str(x) for x in row) + "\n")
    with open(os.path.join(BUILD, "actual_yuva_0d.tsv"), "w", newline="") as f:
        f.write("id\tflags\tw\th\traw\tref\n")
        for row in ym0d:
            f.write("\t".join(str(x) for x in row) + "\n")
    out["yuva15"] = {"items": len(ym), "ref_sha_matches_recorded_actual": y_sha_ok, "ref_bytes_match_recorded_actual": y_bytes_ok,
                     "ref_payload_bits_match_recorded_actual": y_bits_ok, "elapsed_s": round(time.time() - t0, 2)}
    out["yuva0d_control"] = {"items": len(ym0d)}

    # ---- I420 flags7 actual 306 + video 14 ----
    roots = ["bin/qoi-next-research/data/round6/raw", "bin/qoi-next-research/data/round7/raw",
             "bin/qoi-next-research/data/round8/raw", "bin/qoi-next-research/data/round8/ui_control/raw"]
    index = {}
    for rr in roots:
        for dp, dn, fn in os.walk(os.path.join(ROOT, rr)):
            for name in fn:
                if name.endswith(".raw"):
                    index[name[:-4]] = os.path.join(dp, name)
    rows = read_csv("bin/qoi-next-research/review-rate8/i420.csv")
    vid = read_csv("research/qoi-next/round9-newdata/results/video_items.csv")
    items = []
    for r in rows:
        iid = r["id"]; w = int(r["width"]); h = int(r["height"])
        stem = (iid[5:] if iid.startswith("auto_") else iid) + "_i420"
        cand = index.get(stem)
        if not cand:
            raise SystemExit("missing I420 raw for " + iid)
        items.append((iid, w, h, cand))
    for r in vid:
        iid = r["id"]; w = int(r["width"]); h = int(r["height"])
        cand = os.path.join(ROOT, "bin/qoi-next-research/data/round9/video", iid + "_i420.raw")
        if not os.path.exists(cand):
            raise SystemExit("missing video raw " + iid)
        items.append((iid, w, h, cand))
    if len(items) != 320:
        raise SystemExit("expected 320 I420 items, got %d" % len(items))
    rc_actual = {}
    for relp in ("research/qoi-next/c99ref11/results/i420_actual.csv", "research/qoi-next/c99ref11/results/i420_newvideo.csv"):
        for r in read_csv(relp):
            rc_actual[r["id"]] = r
    mem = {r["id"]: r for r in read_csv("research/qoi-next/mem10/results/matrix_yuv9.csv")}
    im = []
    i_ok = 0; i_rec_bytes_ok = 0; i_rec_bits_ok = 0; i_mem_bytes_ok = 0; i_mem_compared = 0
    i_sampled_rows = 0
    t0 = time.time()
    for iid, w, h, rawp in items:
        cw = (w + 1) // 2; ch = (h + 1) // 2
        expect_raw = w * h + 2 * cw * ch
        if os.path.getsize(rawp) != expect_raw:
            raise SystemExit("I420 raw size mismatch %s got %d expected %d" % (iid, os.path.getsize(rawp), expect_raw))
        refp = os.path.join(irefdir, iid + ".qnc2")
        cp = subprocess.run([QNREF, "encode", "i420", str(w), str(h), rawp, refp], capture_output=True, text=True)
        if cp.returncode != 0:
            raise SystemExit("qnref failed %s: %s %s" % (iid, cp.stdout, cp.stderr))
        sz = os.path.getsize(refp)
        with open(refp, "rb") as f:
            head = f.read(16)
        if head[:4] != b"QNC2" or head[4] != 0x01:
            raise SystemExit("unexpected qnref header for %s: %r" % (iid, head[:8]))
        hlen = 5 + uleb_len(w) + uleb_len(h)
        payload_bytes = sz - hlen - 4
        if iid in rc_actual:
            i_sampled_rows += 1
            if int(rc_actual[iid]["qnc2_bytes"]) == sz: i_rec_bytes_ok += 1
            else: raise SystemExit("recorded c99ref11 qnc2_bytes mismatch %s" % iid)
        if iid in mem and mem[iid].get("actual_bytes", "") != "":
            i_mem_compared += 1
            actual_old = int(mem[iid]["actual_bytes"])
            # QNY9: 20 header + payload_bytes + 12 tail = 32 + payload_bytes
            if actual_old - 32 == payload_bytes: i_mem_bytes_ok += 1
            else: raise SystemExit("mem10 actual_bytes payload mismatch %s: %d-32 != %d" % (iid, actual_old, payload_bytes))
        i_ok += 1
        im.append((iid, "01", w, h, rel(rawp), rel(refp)))
    with open(os.path.join(BUILD, "actual_i420.tsv"), "w", newline="") as f:
        f.write("id\tflags\tw\th\traw\tref\n")
        for row in im:
            f.write("\t".join(str(x) for x in row) + "\n")
    out["i420_01"] = {"items": len(im), "review_rate8_rows": len(rows), "video_rows": len(vid),
                      "recorded_c99ref11_csv_rows_compared_total_bytes": i_sampled_rows,
                      "recorded_c99ref11_qnc2_bytes_matches": i_rec_bytes_ok,
                      "mem10_actual_bytes_rows_nonempty": i_mem_compared,
                      "mem10_actual_bytes_minus_QNY9_32_matches_payload_bytes": i_mem_bytes_ok,
                      "elapsed_s": round(time.time() - t0, 2)}
    out["reference_sources"] = {"yuva15": "research/qoi-next/yuva11/qn_yuva11.hpp", "yuva0d": "same syntax=1", "i420": "research/qoi-next/c99ref11/qoi_next.h via qnref.c"}
    with open(os.path.join(BUILD, "ref_generation_summary.json"), "w") as f:
        json.dump(out, f, indent=2)
    os.makedirs(os.path.join(HERE, "results"), exist_ok=True)
    with open(os.path.join(HERE, "results", "ref_generation_summary.json"), "w") as f:
        json.dump(out, f, indent=2)
    print(json.dumps(out, indent=2))

if __name__ == "__main__":
    main()
