#!/usr/bin/env python3
"""Run the independent W8/GW8 stream parser/decoder/encoder check on all 392 streams."""
import csv, hashlib, json, os, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RAW = ROOT / "bin/qoi-next-research/data/round6/raw"
ALL = ROOT / "research/qoi-next/realset/results/all_streams.csv"
TOOL = Path(os.environ.get("RATE8_VERIFY_TOOL2", "/tmp/rate8-verify-bin/rate8_stream_verify"))
STREAMS = ROOT / "bin/qoi-next-research/build-rate8/streams"

def load(p):
    return list(csv.DictReader(open(p, encoding="utf-8-sig")))

def main():
    rows = load(ALL)
    idx = {p.stem: p for p in RAW.rglob("*.raw")}
    lines = []; expected_files = set(); keys = []
    for r in rows:
        item, layout = r["item"], r["layout"]
        key = (item, layout)
        keys.append(key)
        base = item[5:] if item.startswith("auto_") else item
        rawkey = "%s_%s" % (base, layout)
        lines.append("\t".join([item, layout, r["width"], r["height"], str(idx[rawkey].resolve())]))
        expected_files.add("%s_%s.w8.qn8" % (base, layout))
        expected_files.add("%s_%s.gw8.qn8" % (base, layout))
    tmpdir = Path(tempfile.mkdtemp(prefix="rate8-stream-verify-"))
    manifest = tmpdir / "manifest.tsv"
    manifest.write_text("\n".join(lines) + "\n", encoding="utf-8")
    out_csv = HERE / "verify_streams.csv"
    cp = subprocess.run([str(TOOL), "verify", str(manifest), str(STREAMS), str(out_csv)])
    actual_files = {p.name for p in STREAMS.glob("*.qn8")}
    missing = sorted(expected_files - actual_files); extra = sorted(actual_files - expected_files)
    vr = load(out_csv)
    assert len(vr) == 392, len(vr)
    v = {(r["item"], r["layout"], r["model"]): r for r in vr}
    codec = {(r["item"], r["layout"]): r for r in load(ROOT / "research/qoi-next/rate8/results/streams.csv")}
    codec_hashes = load(ROOT / "research/qoi-next/rate8/results/stream_sha256.csv")
    codec_hash = {(r["item"], r["layout"], r["mode"].upper()): r for r in codec_hashes}
    sizes = {(r["item"], r["layout"]): r for r in load(ROOT / "bin/qoi-next-research/review-rate6/sizes.csv")}
    est = {(r["item"], r["layout"]): r for r in load(HERE / "own_estimate.csv")}
    rec = {(r["item"], r["layout"]): r for r in load(HERE / "recount_streams.csv")}
    refs = { (r["item"], r["layout"]): int(r["ref"]) for r in rec.values() }
    fails = []
    field_mismatch = {}
    def fail(kind, detail):
        fails.append((kind, detail))
    counts = {"streams": 0, "byte_exact": 0, "decode_ok": 0, "header_fields_ok": 0, "header_crc_ok": 0,
              "payload_crc_ok": 0, "padding_ok": 0, "stats_match": 0, "raw_bytes_compared": 0,
              "size_eq_sizes_csv": 0, "bits_eq_own_estimate": 0, "stats_eq_codec_csv": 0}
    total_actual = {"W8": 0, "GW8": 0}; total_ref = 0
    wins = {"W8": {"lt":0,"eq":0,"gt":0}, "GW8": {"lt":0,"eq":0,"gt":0}}
    flag_counts = {}
    hash_count = 0; hash_fail = []; own_hashes = []
    for (item, layout) in keys:
        s = sizes[(item, layout)]; e = est[(item, layout)]; c = codec[(item, layout)]; rr = rec[(item, layout)]
        total_ref += int(s["ref"])
        for model in ("W8", "GW8"):
            x = v[(item, layout, model)]
            counts["streams"] += 1
            for flag in ("header_fields_ok","header_crc_ok","payload_crc_ok","padding_ok","bits_estimate_ok","byte_exact_ok","decode_ok","stats_match"):
                if x[flag] == "1": flag_counts[flag] = flag_counts.get(flag, 0) + 1
                else: fail(flag, (item, layout, model, x[flag], x["decode_err"]))
            if x["raw_mismatch_count"] == "0": counts["decode_ok"] += 0
            else: fail("raw_mismatch", (item, layout, model, x["raw_mismatch_count"]))
            if x["decode_ok"] == "1" and x["raw_mismatch_count"] == "0": counts["raw_bytes_compared"] += 1
            ab = int(x["actual_bytes"])
            total_actual[model] += ab
            if ab == int(s[model]) == int(e[model]): counts["size_eq_sizes_csv"] += 1
            else: fail("size_vs_sizes_csv", (item, layout, model, ab, s[model], e[model]))
            bits = int(x["payload_bits"])
            if bits == int(e["bits_"+model]) == int(c[model.lower()+"_payload_bits"]): counts["bits_eq_own_estimate"] += 1
            else: fail("bits", (item, layout, model, bits, e.get("bits_"+model), c.get(model.lower()+"_payload_bits")))
            # codec streams.csv cross-check
            low = model.lower()
            pairs = [("bytes", ab, c[low+"_bytes"]), ("payload_bits", bits, c[low+"_payload_bits"]),
                     ("blocks", int(x["blocks"]), c[low+"_blocks"]), ("raw_tail", int(x["raw_tail"]), c[low+"_raw_tail"])]
            for ww in [0,2,3,4,5,6,7,8]:
                pairs.append(("w%d" % ww, int(x["hist_w%d" % ww]), c[low+"_w%d" % ww]))
            allp = True
            for name, a, b in pairs:
                if str(a) != str(int(b)):
                    allp = False; field_mismatch.setdefault("streams.csv:"+name, []).append((item, layout, model, a, b))
            if allp: counts["stats_eq_codec_csv"] += 1
            # roundtrip fields of codec CSV
            if c.get(low+"_roundtrip") != "exact": fail("codec_roundtrip_col", (item, layout, model, c.get(low+"_roundtrip")))
            ref = int(s["ref"]); w = "lt" if ab < ref else ("eq" if ab == ref else "gt")
            wins[model][w] += 1
            if w != rr.get(model+"_win"): fail("win_mismatch", (item, layout, model, w, rr.get(model+"_win")))
            # verify the codec-published sha256 manifest against bytes on disk
            h = hashlib.sha256()
            with open(STREAMS / ("%s_%s.%s.qn8" % (item[5:] if item.startswith("auto_") else item, layout, low)), "rb") as fh:
                for chunk in iter(lambda: fh.read(1 << 20), b""): h.update(chunk)
            digest = h.hexdigest()
            own_hashes.append({"item": item, "layout": layout, "model": model, "file": "%s_%s.%s.qn8" % (item[5:] if item.startswith("auto_") else item, layout, low), "bytes": ab, "sha256": digest})
            hm = codec_hash.get((item, layout, model))
            if hm is None or int(hm["bytes"]) != ab or hm["sha256"] != digest or hm["file"] != own_hashes[-1]["file"]:
                hash_fail.append((item, layout, model, None if hm is None else hm["sha256"], digest))
            else: hash_count += 1
        # non-RGB GW8 must equal W8 at byte level
        if layout != "rgb24":
            if v[(item, layout, "W8")]["actual_bytes"] != v[(item, layout, "GW8")]["actual_bytes"]:
                fail("nonrgb_gw8_size", (item, layout))
    with (HERE / "verified_stream_sha256.csv").open("w", newline="", encoding="utf-8") as f:
        wtr = csv.DictWriter(f, fieldnames=["item","layout","model","file","bytes","sha256"]); wtr.writeheader(); wtr.writerows(own_hashes)
    counts.update(flag_counts)
    summary = {
        "tool_exit_code": cp.returncode,
        "streams_expected_files": len(expected_files), "streams_actual_files": len(actual_files),
        "missing_files": missing, "extra_files": extra,
        "counts": counts, "total_actual_bytes": total_actual, "total_ref_bytes": total_ref,
        "flag_counts": flag_counts,
        "sha256_manifest_expected": 392, "sha256_manifest_verified": hash_count, "sha256_manifest_failures": hash_fail[:10],
        "wins": wins, "fail_count": len(fails), "failures_sample": fails[:20],
        "field_mismatch_counts": {k: len(v) for k, v in field_mismatch.items()},
        "field_mismatch_sample": {k: v[:3] for k, v in field_mismatch.items()},
        "expected": {"streams": 392, "decode_ok": 392, "raw_bytes_compared": 392,
                     "header_fields_ok": 392, "header_crc_ok": 392, "payload_crc_ok": 392, "padding_ok": 392,
                     "bits_estimate_ok": 392, "byte_exact_ok": 392, "stats_match": 392},
        "expected_counts": {"stats_eq_codec_csv": 392, "size_eq_sizes_csv": 392},
        "expected_wins": {"W8": {"lt":133,"eq":0,"gt":63}, "GW8": {"lt":157,"eq":0,"gt":39}},
        "expected_total": {"W8": 701416601, "GW8": 653792673, "ref": 712547186},
    }
    summary["pass"] = (cp.returncode == 0 and not fails and not missing and not extra and not field_mismatch
                       and hash_count == 392 and not hash_fail
                       and all((flag_counts.get(k, counts.get(k, 0))) >= n for k, n in summary["expected"].items() if k != "streams")
                       and all(counts[k] >= n for k, n in summary["expected_counts"].items())
                       and counts["streams"] == 392 and wins == summary["expected_wins"]
                       and total_actual["W8"] == 701416601 and total_actual["GW8"] == 653792673 and total_ref == 712547186)
    (HERE / "stream_verify_summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(summary, ensure_ascii=False, indent=2))
    if not summary["pass"]: raise SystemExit(1)

if __name__ == "__main__":
    main()
