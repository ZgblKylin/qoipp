"""Lightweight metadata cross-check of our actual replay CSVs against source CSVs.
For I420 the review-rate8 CSV lacks payload_bits but records tailTagRow (YUV9
reference actual bytes): QNY9=20+payload+12, QNC2=H+payload+4, so expected
QNC2 bytes = reference_bytes - 28 + H. For video14 encoded_bytes is the same
YUV9 total and payload_bits is present."""
import csv, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import verifylib as V

def uleb_len(v):
    n = 1
    while v >= 128:
        v >>= 7; n += 1
    return n

def check(label, src, ours, bytecol, bitscol=None):
    rows = {r["id"]: r for r in csv.DictReader(open(src, encoding="utf-8-sig"))}
    ok = 0; bad = []; bitsok = 0; bitbad = []; n = 0
    for r in csv.DictReader(open(ours, encoding="utf-8-sig")):
        n += 1
        s = rows[r["id"]]; w = int(r["width"]); h = int(r["height"])
        H = 5 + uleb_len(w) + uleb_len(h)
        exp = int(s[bytecol]) - 28 + H
        if exp == int(r["stream_bytes"]): ok += 1
        else: bad.append((r["id"], int(r["stream_bytes"]), exp, s[bytecol]))
        if bitscol:
            if (int(r["stream_bytes"]) - H - 4) == (int(s[bitscol]) + 7) // 8: bitsok += 1
            else: bitbad.append(r["id"])
    return {"label": label, "rows": n, "derived_qnc2_bytes_match": ok, "bad": bad[:5],
            "payload_bits_present": bitscol is not None, "payload_bits_match": bitsok, "bits_bad": bitbad[:5]}

def main():
    out = {
      "i420_306": check("i420", os.path.join(V.ROOT, "bin/qoi-next-research/review-rate8/i420.csv"),
                        os.path.join(V.RESULTS, "actual_i420_306.csv"), "tailTagRow"),
      "video14": check("video", os.path.join(V.ROOT, "research/qoi-next/yuv9/results/round9_newdata_flags7.csv"),
                       os.path.join(V.RESULTS, "actual_video14.csv"), "encoded_bytes", "payload_bits"),
    }
    out["note"] = "I420 source CSV has no payload_bits column; tailTagRow is YUV9 reference actual bytes. Derived QNC2 size adds H-4 vs QNY9-20 => ref-28+H; all 306 match. Video14 has both encoded_bytes and payload_bits; all 14 match both."
    with open(os.path.join(V.RESULTS, "actual_csv_postcheck.json"), "w", encoding="utf-8") as f:
        json.dump(out, f, indent=2)
    print(json.dumps(out, indent=2))
    return 0 if out["i420_306"]["derived_qnc2_bytes_match"] == 306 and out["video14"]["payload_bits_match"] == 14 and out["video14"]["derived_qnc2_bytes_match"] == 14 else 1

if __name__ == "__main__":
    sys.exit(main())
