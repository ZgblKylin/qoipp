#!/usr/bin/env python3
"""EX15 structural counters on i420_strat (encode and decode separately). No timing."""
import ctypes as C, csv, json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-exp15"
E = ROOT / "research/qoi-next/exp15"
RES = E / "results"
MAN = ROOT / "research/qoi-next/perf14/manifests/i420_strat.tsv"

# exact counter index layout from ex15.h:
#  0 row_copy,1 row_const,2 row_normal,3 zero_full_blocks,4 long_zero_runs,
#  5 blocks_left,6 blocks_up,7 kind_zero,8 kind_fixed,9..16 w1..w8,
#  17 kind_split,18..22 splitk2..6,23 short_zero_nibs
ENC = ["row_copy","row_const","row_normal","zero_full_blocks","long_zero_runs",
       "blocks_left","blocks_up","kind_zero","kind_fixed","w1","w2","w3","w4","w5","w6","w7","w8",
       "outlier_modes","escape4","escape5","unused20","escape6","unused22","short_zero_nibs"]
# decode: 24 row_copy,25 row_const,26 row_normal,27 long_zero_runs,28 zero_tag_blocks,
#  29 fixed_blocks,30 split_blocks,31 left_blocks,32 up_blocks,33 longrun_zero_blocks,
#  34 unused, 35..42 w1..w8
DEC = ["row_copy","row_const","row_normal","long_zero_runs","zero_tag_blocks","fixed_blocks",
       "split_blocks","left_blocks","up_blocks","longrun_zero_blocks","unused","w1","w2","w3","w4","w5","w6","w7","w8"]

def main():
    so = C.CDLL(str(B / "ex15_count.so"))
    so.p14_encode.argtypes = [C.c_char_p, C.c_size_t, C.c_uint32, C.c_uint32, C.c_int, C.POINTER(C.c_void_p), C.POINTER(C.c_size_t)]
    so.p14_encode.restype = C.c_int
    so.p14_decode.argtypes = [C.c_char_p, C.c_size_t, C.c_uint32, C.c_uint32, C.c_int, C.c_size_t, C.POINTER(C.c_void_p), C.POINTER(C.c_size_t)]
    so.p14_decode.restype = C.c_int
    so.p14_free.argtypes = [C.c_void_p]
    so.p14_counters.argtypes = [C.POINTER(C.c_uint64), C.c_size_t]
    so.p14_counters.restype = C.c_size_t
    so.p14_counters_reset.argtypes = []
    items = list(csv.DictReader(MAN.open(), delimiter="\t"))
    enc = [0]*48; dec = [0]*48; sizes = []
    for row in items:
        raw = (ROOT / row["raw_path"]).read_bytes()
        w = int(row["width"]); h = int(row["height"])
        assert len(raw) == int(row["raw_bytes"])
        so.p14_counters_reset()
        out = C.c_void_p(); n = C.c_size_t()
        r = so.p14_encode(raw, len(raw), w, h, 2, C.byref(out), C.byref(n))
        if r != 0: raise SystemExit(f"encode fail {row['id']} {r}")
        stream = C.string_at(out, n.value)
        arr = (C.c_uint64*48)(); so.p14_counters(arr, 48)
        for i in range(48): enc[i] += arr[i]
        so.p14_free(out)
        sizes.append(n.value)
        so.p14_counters_reset()
        dout = C.c_void_p(); dn = C.c_size_t()
        r = so.p14_decode(stream, len(stream), w, h, 2, 0, C.byref(dout), C.byref(dn))
        if r != 0: raise SystemExit(f"decode fail {row['id']} {r}")
        arr2 = (C.c_uint64*48)(); so.p14_counters(arr2, 48)
        for i in range(48): dec[i] += arr2[i]
        assert C.string_at(dout, dn.value) == raw
        so.p14_free(dout)
    nm = ["enc_" + x for x in ENC] + ["dec_" + x for x in DEC]
    vals = enc[:24] + dec[24:43]
    assert len(vals) == len(nm), (len(vals), len(nm))
    rep = {"items": len(items), "stream_bytes": sum(sizes), "raw_bytes": sum(int(r["raw_bytes"]) for r in items)}
    c = {nm[i]: vals[i] for i in range(len(nm))}
    c["enc_sparse_k0_blocks"] = enc[43]
    c["enc_up_long_zero_runs"] = enc[44]
    c["enc_up_zero_full_blocks"] = enc[45]
    c["enc_escape2_blocks"] = enc[46]
    c["enc_escape3_blocks"] = enc[47]
    bl = c["enc_blocks_left"] + c["enc_blocks_up"]
    c["pct_blocks_left"] = round(100.0*c["enc_blocks_left"]/max(1,bl),1)
    c["fixed_share_of_blocks"] = round(100.0*c["enc_kind_fixed"]/max(1,bl),1)
    c["outlier_share_of_blocks"] = round(100.0*c["enc_outlier_modes"]/max(1,bl),1)
    c["enc_fixed_or_outlier_blocks"] = c["enc_kind_fixed"] + c["enc_outlier_modes"]
    c["enc_zero_full_blocks_skipped"] = c["enc_zero_full_blocks"]
    c["enc_fixed_width_total"] = sum(c["enc_w%d" % i] for i in range(1,9))
    c["enc_fixed_width_pct"] = {str(i): round(100.0*c["enc_w%d" % i]/max(1,c["enc_kind_fixed"]),1) for i in range(1,9)}
    c["dec_fixed_width_pct"] = {str(i): round(100.0*c["dec_w%d" % i]/max(1,c["dec_fixed_blocks"]),1) for i in range(1,9)}
    c["row_copy_pct_rows"] = round(100.0*c["enc_row_copy"]/max(1,c["enc_row_copy"]+c["enc_row_const"]+c["enc_row_normal"]),2)
    c["row_const_pct_rows"] = round(100.0*c["enc_row_const"]/max(1,c["enc_row_copy"]+c["enc_row_const"]+c["enc_row_normal"]),2)
    rep["counters"] = c
    RES.mkdir(exist_ok=True)
    (RES / "mode_counts.json").write_text(json.dumps(rep, indent=1))
    print(json.dumps(rep, indent=1))

if __name__ == "__main__":
    main()