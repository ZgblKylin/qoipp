#!/usr/bin/env python3
"""Exact per-item encoded-stream comparison: exp19 main vs fresh exp18 reference (ctypes)."""
import ctypes, csv, hashlib, json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-exp19-rgb"
P = ROOT / "research/qoi-next/perf14"
RES = ROOT / "research/qoi-next/exp19_rgb/results"
MANIFESTS = [
    ("rgb_full59", "rgb24", 0, "rgb"),
    ("rgb_strat", "rgb24", 0, "rgb"),
    ("rgba_full148", "rgba32", 1, "rgba"),
    ("rgba_strat", "rgba32", 1, "rgba"),
    ("bear_rgba", "rgba32", 1, "rgba"),
    ("new4_rgba", "rgba32", 1, "rgba"),
]


def load(name):
    lib = ctypes.CDLL(str(B / name))
    lib.p14_encode.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32,
                               ctypes.c_int, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_size_t)]
    lib.p14_encode.restype = ctypes.c_int
    lib.p14_free.argtypes = [ctypes.c_void_p]
    lib.p14_free.restype = None
    return lib


def enc(lib, data, w, h, fmt):
    out = ctypes.c_void_p()
    n = ctypes.c_size_t()
    r = lib.p14_encode(data, len(data), w, h, fmt, ctypes.byref(out), ctypes.byref(n))
    if r != 0 or not out.value:
        raise RuntimeError("p14_encode failed r=%d" % r)
    b = ctypes.string_at(out.value, n.value)
    lib.p14_free(out)
    return b


def main():
    libs = {n: load(n) for n in ("qoi_plus18.so", "qoi_plus.so", "qoi_plus_diffg.so")}
    rep = {"note": "exact stream-byte comparison; main must equal fresh exp18 build; diffg is ablation only",
           "manifests": {}, "totals": {}, "per_item": []}
    for name, layout, fmt_i, group in MANIFESTS:
        rows = list(csv.DictReader((P / "manifests" / (name + ".tsv")).open(), delimiter="\t"))
        m = {"layout": layout, "items": 0, "diffs": 0, "ref_bytes": 0, "main_bytes": 0, "diffg_bytes": 0,
             "ref_main_sha256": hashlib.sha256(), "diffg_wins": 0, "diffg_ties": 0, "diffg_worse": 0}
        for row in rows:
            raw = (ROOT / row["raw_path"]).read_bytes()
            w, h = int(row["width"]), int(row["height"])
            a = enc(libs["qoi_plus18.so"], raw, w, h, fmt_i)
            b = enc(libs["qoi_plus.so"], raw, w, h, fmt_i)
            d = enc(libs["qoi_plus_diffg.so"], raw, w, h, fmt_i)
            eq = (a == b)
            if not eq:
                m["diffs"] += 1
            m["items"] += 1
            m["ref_bytes"] += len(a)
            m["main_bytes"] += len(b)
            m["diffg_bytes"] += len(d)
            if len(d) < len(a): m["diffg_wins"] += 1
            elif len(d) == len(a): m["diffg_ties"] += 1
            else: m["diffg_worse"] += 1
            m["ref_main_sha256"].update(("%s:%s:%s\n" % (row["id"], hashlib.sha256(a).hexdigest(),
                                          hashlib.sha256(b).hexdigest())).encode())
            rep["per_item"].append({"manifest": name, "id": row["id"], "layout": layout, "w": w, "h": h,
                                    "ref_bytes": len(a), "main_bytes": len(b), "diffg_bytes": len(d),
                                    "main_equal": eq, "main_sha256": hashlib.sha256(b).hexdigest()})
        m["ref_main_sha256"] = m["ref_main_sha256"].hexdigest()
        m["diffg_vs_ref"] = m["diffg_bytes"] - m["ref_bytes"]
        m["diffg_pct"] = round(100.0 * m["diffg_vs_ref"] / m["ref_bytes"], 4) if m["ref_bytes"] else None
        rep["manifests"][name] = m
        print("[bytes] %-12s items=%3d diffs=%d ref=%d main=%d diffg=%d (%+.3f%%) diffg_w/t/w=%d/%d/%d" %
              (name, m["items"], m["diffs"], m["ref_bytes"], m["main_bytes"], m["diffg_bytes"],
               m["diffg_pct"], m["diffg_wins"], m["diffg_ties"], m["diffg_worse"]))
    for group in ("rgb", "rgba"):
        ms = [m for n, l, f, g in MANIFESTS if g == group for m in [rep["manifests"][n]]]
        t = {k: sum(m[k] for m in ms) for k in ("items", "diffs", "ref_bytes", "main_bytes", "diffg_bytes",
                                                "diffg_wins", "diffg_ties", "diffg_worse")}
        t["diffg_vs_ref"] = t["diffg_bytes"] - t["ref_bytes"]
        t["diffg_pct"] = round(100.0 * t["diffg_vs_ref"] / t["ref_bytes"], 4)
        rep["totals"][group] = t
        print("[bytes] TOTAL %-4s items=%3d diffs=%d ref=%d main=%d diffg=%d (%+.3f%%) diffg_w/t/w=%d/%d/%d" %
              (group, t["items"], t["diffs"], t["ref_bytes"], t["main_bytes"], t["diffg_bytes"],
               t["diffg_pct"], t["diffg_wins"], t["diffg_ties"], t["diffg_worse"]))
    allt = {k: sum(t[k] for t in rep["totals"].values()) for k in ("items", "diffs", "ref_bytes",
                                                                  "main_bytes", "diffg_bytes", "diffg_wins",
                                                                  "diffg_ties", "diffg_worse")}
    allt["diffg_vs_ref"] = allt["diffg_bytes"] - allt["ref_bytes"]
    allt["diffg_pct"] = round(100.0 * allt["diffg_vs_ref"] / allt["ref_bytes"], 4)
    rep["all"] = allt
    probe = [r for r in rep["per_item"] if r["id"] == "r10a50"]
    rep["r10a50"] = ({"ref_bytes": probe[0]["ref_bytes"], "main_bytes": probe[0]["main_bytes"],
                        "diffg_bytes": probe[0]["diffg_bytes"],
                        "diffg_delta": probe[0]["diffg_bytes"] - probe[0]["ref_bytes"],
                        "main_equal": probe[0]["main_equal"]} if probe else None)
    print("[bytes] ALL items=%d diffs=%d ref=%d main=%d; diffg=%d (%+.3f%%); r10a50=%s" %
          (allt["items"], allt["diffs"], allt["ref_bytes"], allt["main_bytes"], allt["diffg_bytes"],
           allt["diffg_pct"], rep["r10a50"]))
    RES.mkdir(parents=True, exist_ok=True)
    (RES / "byte_equal.json").write_text(json.dumps(rep, indent=1))
    return 0 if allt["diffs"] == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
