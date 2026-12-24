#!/usr/bin/env python3
"""QOI Next 统计汇总：读取 analysis/results/*.json，生成 CSV 表、Markdown 表与 verification.json。

仅使用 Python 标准库。输入为 stats_tool.cpp 生成的 JSON 与真实数据 manifest；
输出写入同一 results 目录并镜像到 bin/qoi-next-research/data/derived/qoi-next-stats/。
"""
import csv
import hashlib
import json
import pathlib
import shutil
import sys


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def pct(x, n=2):
    return f"{100.0 * x:.{n}f}"


def fmt(x, n=3):
    return f"{x:.{n}f}"


def near(a, b):
    return abs(a - b) <= 1e-7 * max(1.0, abs(a), abs(b))


def strip_index(d):
    return {k: v for k, v in d.items() if k != "INDEX"}


def md(headers, rows):
    out = ["| " + " | ".join(headers) + " |", "|" + "|".join(["---"] * len(headers)) + "|"]
    for r in rows:
        out.append("| " + " | ".join("" if v is None else str(v) for v in r) + " |")
    return "\n".join(out)


def write_csv(path, columns, rows):
    with open(path, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=columns)
        w.writeheader()
        for r in rows:
            w.writerow({k: r.get(k, "") for k in columns})
    return path


def main():
    root = pathlib.Path(__file__).resolve().parents[3]
    res = root / "research/qoi-next/analysis/results"
    realdir = root / "bin/qoi-next-research/data/real"
    derived = root / "bin/qoi-next-research/data/derived/qoi-next-stats"

    def load(name):
        with open(res / name, encoding="utf-8") as f:
            return json.load(f)

    e1 = load("e1_pixel_vs_block.json")
    e2 = load("e2_residuals_and_blocks.json")
    e3 = load("e3_dictionary.json")
    e3b = load("e3b_write_policy.json")
    e4 = load("e4_rgb_transform.json")
    e5 = load("e5_block_size.json")
    e6 = load("e6_predict_y.json")
    e8 = load("e8_group_match.json")
    e2b = load("e2b_tier_width.json")
    tool = load("tool_checks.json")
    e1_by_id = {im["id"]: im for im in e1["images"]}
    e2_by_id = {im["id"]: im for im in e2["images"]}
    e3_by_id = {im["id"]: im for im in e3["images"]}
    e4_by_id = {im["id"]: im for im in e4["images"]}
    e5_by_id = {im["id"]: im for im in e5["images"]}
    e6_by_id = {im["id"]: im for im in e6["images"]}
    e8_by_id = {im["id"]: im for im in e8["images"]}
    ids = [im["id"] for im in e2["images"]]

    checks = []

    def add_check(name, bad, detail_ok=""):
        checks.append({"name": name, "ok": len(bad) == 0, "bad_count": len(bad), "bad": bad[:30], "detail": detail_ok if not bad else "; ".join(str(x) for x in bad[:10])})

    # ---------------- manifest / raw data ----------------
    manifest = json.load(open(realdir / "manifest.json", encoding="utf-8"))
    manifest_bad = []
    manifest_hashes = {}
    for item in manifest["items"]:
        for kind in ("rgb24", "i420", "nv12"):
            path = realdir / f"{item['name']}_{kind}.raw"
            digest = sha256_file(path)
            manifest_hashes[f"{item['name']}/{kind}"] = digest
            if digest != item[f"{kind}_sha256"]:
                manifest_bad.append(f"{item['name']}/{kind}")
    add_check("real raw files match manifest.json SHA-256", manifest_bad)
    manifest_size_bad = []
    for item in manifest["items"]:
        nm, w, h, cw, ch = item["name"], item["width"], item["height"], item["cw"], item["ch"]
        if (realdir / f"{nm}_rgb24.raw").stat().st_size != w * h * 3:
            manifest_size_bad.append(nm + "/rgb24")
        if (realdir / f"{nm}_i420.raw").stat().st_size != w * h + 2 * cw * ch:
            manifest_size_bad.append(nm + "/i420")
        if (realdir / f"{nm}_nv12.raw").stat().st_size != w * h + 2 * cw * ch:
            manifest_size_bad.append(nm + "/nv12")
        im = e2_by_id[f"real/{nm}/i420"]
        if (im["width"], im["height"]) != (w, h):
            manifest_size_bad.append(nm + "/dims")
    add_check("real raw file sizes and image dims match manifest", manifest_size_bad)
    add_check("tool internal checks passed (see tool_checks.json)", [] if tool["passed"] else tool["failures"])
    nv_bad = []
    for nm, v in tool["nv12_matches_i420"].items():
        if not (v["y_equals_i420_y"] and v["u_equals_i420_u"] and v["v_equals_i420_v"]):
            nv_bad.append(nm)
    add_check("NV12 deinterleaved logical samples equal I420 (tool_checks)", nv_bad)

    # ---------------- E2 ----------------
    bad = []
    for im in e2["images"]:
        tot = im["totals"]; modes = tot["modes"]; bm = tot["bytes_by_mode"]; px = im["pixels"]
        if sum(modes.values()) != tot["full_blocks"]: bad.append((im["id"], "modes sum"))
        if bm["RUN"] + bm["DIFF2"] + bm["DIFF4"] + bm["RAW"] + bm["TAIL"] != bm["total"]: bad.append((im["id"], "bytes sum"))
        if bm["total"] != tot["bytes_total"]: bad.append((im["id"], "bytes_total"))
        if not near(tot["bpp"], bm["total"] * 8.0 / px): bad.append((im["id"], "bpp"))
        if abs(tot["variants"]["diff4_only"]["bytes"] - (modes["RUN"] + (modes["DIFF2"] + modes["DIFF4"]) * 9 + modes["RAW"] * 17 + tot["tail_samples"])) > 1e-9: bad.append((im["id"], "diff4_only"))
        if abs(tot["variants"]["diff2_only"]["bytes"] - (modes["RUN"] + modes["DIFF2"] * 5 + (modes["DIFF4"] + modes["RAW"]) * 17 + tot["tail_samples"])) > 1e-9: bad.append((im["id"], "diff2_only"))
        for key in ("full_blocks", "tails", "tail_samples", "RUN", "DIFF2", "DIFF4", "RAW"):
            if key in modes:
                s = sum(c["modes"][key] for c in im["components"])
                if s != modes[key]: bad.append((im["id"], "totals " + key))
            else:
                s = sum(c[key] for c in im["components"])
                if s != tot[key]: bad.append((im["id"], "totals " + key))
        for c in im["components"]:
            h = c["hist"]; r = c["residual"]; s = c["samples"]
            if len(h) != 256 or sum(h) != s: bad.append((im["id"], c["name"], "hist sum"))
            if h[128] != r["zero"]: bad.append((im["id"], c["name"], "zero"))
            if sum(h[126:130]) != r["in_diff2_samples"]: bad.append((im["id"], c["name"], "in2"))
            if sum(h[120:136]) != r["in_diff4_samples"]: bad.append((im["id"], c["name"], "in4"))
            if c["full_blocks"] * 16 + c["tail_samples"] != s: bad.append((im["id"], c["name"], "sample conservation"))
            if sum(c["modes"].values()) != c["full_blocks"]: bad.append((im["id"], c["name"], "modes sum"))
            if sum(v for k, v in c["bytes_by_mode"].items() if k != "total") != c["bytes_total"]: bad.append((im["id"], c["name"], "bytes sum"))
            hb = c["bytes_by_mode"]
            if hb["RUN"] + hb["DIFF2"] + hb["DIFF4"] + hb["RAW"] + hb["TAIL"] != hb["total"]: bad.append((im["id"], c["name"], "bytes breakdown"))
            if not near(c["bpp"], c["bytes_total"] * 8.0 / px): bad.append((im["id"], c["name"], "bpp"))
    add_check("E2 invariants: histogram sums, mode sums, byte breakdown, sample conservation", bad)

    # PLAN 既有探索值：生成 photo/yuv420 的 DIFF2/DIFF4/RAW 比例
    photo = e2_by_id["gen/yuv420/photo"]
    pm = photo["totals"]["modes"]; pf = photo["totals"]["full_blocks"]
    plan_vals = {"DIFF2": round(100.0 * pm["DIFF2"] / pf, 2), "DIFF4": round(100.0 * pm["DIFF4"] / pf, 2), "RAW": round(100.0 * pm["RAW"] / pf, 2)}
    plan_ok = (plan_vals["DIFF2"] == 0.27 and plan_vals["DIFF4"] == 93.30 and plan_vals["RAW"] == 6.43)
    add_check("E2 gen/yuv420/photo mode shares reproduce PLAN.md 探索值 0.27/93.30/6.43 (%)", [] if plan_ok else [plan_vals], str(plan_vals))

    # ---------------- E3 ----------------
    bad = []
    for im in e3["images"]:
        e2im = e2_by_id[im["id"]]
        for name, p in im["pipelines"].items():
            modes = p["modes"]; fb = p["blocks"]["full"]; by = p["bytes"]
            if sum(modes.values()) != fb: bad.append((im["id"], name, "mode sum"))
            if by["RUN"] + by["INDEX"] + by["DIFF2"] + by["DIFF4"] + by["RAW"] + by["TAIL"] != by["total"]: bad.append((im["id"], name, "bytes sum"))
            if not near(p["bpp"], by["total"] * 8.0 / im["pixels"]): bad.append((im["id"], name, "bpp"))
            if name == "none":
                if strip_index(modes) != e2im["totals"]["modes"]: bad.append((im["id"], "none modes != E2"))
                if by["total"] != e2im["totals"]["bytes_total"]: bad.append((im["id"], "none bytes != E2"))
                if p["blocks"]["full"] != e2im["totals"]["full_blocks"] or p["blocks"]["tail_samples"] != e2im["totals"]["tail_samples"]: bad.append((im["id"], "none blocks != E2"))
            else:
                if p["lookups"] != fb - modes["RUN"]: bad.append((im["id"], name, "lookups"))
                if p["hits"] != modes["INDEX"]: bad.append((im["id"], name, "hits"))
                if p["inserts"] != fb - modes["RUN"] - modes["INDEX"]: bad.append((im["id"], name, "inserts"))
                hr = p["hits"] / p["lookups"] if p["lookups"] else 0.0
                if not near(p["hit_rate"], hr): bad.append((im["id"], name, "hit_rate"))
                if not near(p["index_share"], modes["INDEX"] / fb): bad.append((im["id"], name, "index_share"))
                if p["final_occupied_slots"] > 64 or p["distinct_inserted_contents"] > p["inserts"]: bad.append((im["id"], name, "dict bounds"))
                if p["policy"] == "direct" and p["collisions"] != p["overwrites"]: bad.append((im["id"], name, "collisions"))
    add_check("E3 invariants: modes/bytes, lookups=full-RUN, hits=INDEX, inserts=full-RUN-INDEX, none==E2", bad)

    # ---------------- E3b ----------------
    bad = []
    for im in e3b["images"]:
        e3p = e3_by_id[im["id"]]["pipelines"]
        for name, p in im["pipelines"].items():
            base = p["baseline"]; wa = p["write_all"]
            fb = e3p[name]["blocks"]["full"]
            for label, x in (("baseline", base), ("write_all", wa)):
                if sum(x["modes"].values()) != fb: bad.append((im["id"], name, label, "modes sum"))
                if x["lookups"] != fb - x["modes"]["RUN"]: bad.append((im["id"], name, label, "lookups"))
                if x["hits"] != x["modes"]["INDEX"]: bad.append((im["id"], name, label, "hits"))
                hr = x["hits"] / x["lookups"] if x["lookups"] else 0.0
                if not near(x["hit_rate"], hr): bad.append((im["id"], name, label, "hit_rate"))
                if x["final_occupied_slots"] > 64 or x["distinct_inserted_contents"] > x["dictionary_writes"]: bad.append((im["id"], name, label, "dict bounds"))
            for bk, ek in (("bpp", "bpp"), ("hits", "hits"), ("dictionary_writes", "inserts"), ("overwrites", "overwrites"), ("final_occupied_slots", "final_occupied_slots"), ("distinct_inserted_contents", "distinct_inserted_contents")):
                if not near(float(base[bk]), float(e3p[name][ek])): bad.append((im["id"], name, "baseline != E3", bk))
            if base["hit_rate"] != e3p[name]["hit_rate"] and not near(base["hit_rate"], e3p[name]["hit_rate"]): bad.append((im["id"], name, "baseline hit_rate != E3"))
            if wa["dictionary_writes"] != fb: bad.append((im["id"], name, "write_all writes != full"))
            if wa["run_writes"] != wa["modes"]["RUN"]: bad.append((im["id"], name, "run_writes"))
            if wa["hit_rewrites"] != wa["hits"]: bad.append((im["id"], name, "hit_rewrites"))
            if wa["miss_writes"] != fb - wa["modes"]["RUN"] - wa["hits"]: bad.append((im["id"], name, "miss_writes"))
            if wa["run_writes"] + wa["hit_rewrites"] + wa["miss_writes"] != fb: bad.append((im["id"], name, "write partition"))
            if wa["modes"]["RUN"] != base["modes"]["RUN"]: bad.append((im["id"], name, "RUN changed"))
            if not near(p["delta_bpp"], wa["bpp"] - base["bpp"]): bad.append((im["id"], name, "delta_bpp"))
            if not near(p["delta_hit_rate"], wa["hit_rate"] - base["hit_rate"]): bad.append((im["id"], name, "delta_hit_rate"))
            if p["delta_hits"] != wa["hits"] - base["hits"]: bad.append((im["id"], name, "delta_hits"))
    add_check("E3b invariants: baseline==E3, write_all writes every full block (RUN+INDEX-hit+miss), deltas", bad)

    # ---------------- E1 ----------------
    bad = []
    for im in e1["images"]:
        cb = im["component_block"]
        p3 = e3_by_id[im["id"]]["pipelines"]
        if not near(cb["none_bpp"], p3["none"]["bpp"]): bad.append((im["id"], "none_bpp"))
        best = min(p3[n]["bpp"] for n in ("direct_sum", "direct_fnv1a", "direct_fmix", "fifo"))
        if not near(cb["best_dict_bpp"], best): bad.append((im["id"], "best_dict_bpp"))
        if im["codec"] == "qoi":
            q = im["qoi"]
            if not q["size_match"] or q["own_total_bytes"] != q["reference_total_bytes"] or q["total_bytes"] != q["reference_total_bytes"]:
                bad.append((im["id"], "qoi size match"))
            if q["payload_bytes"] != q["total_bytes"] - 22: bad.append((im["id"], "payload bytes"))
            if sum(q["chunk_bytes"].values()) != q["payload_bytes"]: bad.append((im["id"], "chunk bytes sum"))
            c = q["chunks"]; b = q["chunk_bytes"]
            if (b["RUN"], b["INDEX"], b["DIFF"], b["LUMA"], b["RGB"], b["RGBA"]) != (c["RUN"], c["INDEX"], c["DIFF"], c["LUMA"] * 2, c["RGB"] * 4, c["RGBA"] * 5):
                bad.append((im["id"], "chunk bytes formula"))
            if q["index_hits"] != c["INDEX"]: bad.append((im["id"], "index hits"))
            if q["non_run_pixels"] != im["pixels"] - q["run_pixels"]: bad.append((im["id"], "non run pixels"))
            if not near(q["run_pixel_share"], q["run_pixels"] / im["pixels"]): bad.append((im["id"], "run share"))
            if q["unique_colors"] > im["pixels"] or q["unique_colors"] == 0: bad.append((im["id"], "unique colors"))
            hr = q["index_hits"] / q["non_run_pixels"] if q["non_run_pixels"] else 0.0
            if not near(q["index_hit_rate_non_run"], hr): bad.append((im["id"], "index hit rate"))
        else:
            q = im["qoy"]
            if not q["encode_ok"] or q["total_bytes"] <= 0: bad.append((im["id"], "qoy encode"))
            if not near(q["total_bpp"], q["total_bytes"] * 8.0 / im["pixels"]): bad.append((im["id"], "qoy bpp"))
    add_check("E1 invariants: QOI self-vs-reference bytes equal, chunk byte formula, block summary matches E3; QOY encode ok", bad)

    # ---------------- E4 ----------------
    bad = []
    for im in e4["images"]:
        e2im = e2_by_id[im["id"]]
        identity = im["domains"]["identity"]; cross = im["domains"]["cross"]
        if strip_index(identity["totals"]["modes"]) != e2im["totals"]["modes"]: bad.append((im["id"], "identity modes != E2"))
        if identity["totals"]["bytes_total"] != e2im["totals"]["bytes_total"]: bad.append((im["id"], "identity bytes != E2"))
        for domname, dom in (("identity", identity), ("cross", cross)):
            t = dom["totals"]; modes = t["modes"]; bm = t["bytes_by_mode"]
            if sum(modes.values()) != t["full_blocks"]: bad.append((im["id"], domname, "modes"))
            if bm["RUN"] + bm["DIFF2"] + bm["DIFF4"] + bm["RAW"] + bm["TAIL"] != bm["total"]: bad.append((im["id"], domname, "bytes"))
            if not near(t["bpp"], bm["total"] * 8.0 / im["pixels"]): bad.append((im["id"], domname, "bpp"))
            if strip_index(dom["dict"]["none"]["modes"]) != modes: bad.append((im["id"], domname, "dict none modes"))
            if dom["dict"]["none"]["bytes"]["total"] != bm["total"]: bad.append((im["id"], domname, "dict none bytes"))
            if sum(c["modes"][k] for c in dom["components"] for k in ("RUN",)) != modes["RUN"]: bad.append((im["id"], domname, "component RUN sum"))
            for c in dom["components"]:
                if sum(c["hist"]) != c["samples"] or c["full_blocks"] * 16 + c["tail_samples"] != c["samples"]: bad.append((im["id"], domname, c["name"], "component sums"))
                if sum(c["modes"].values()) != c["full_blocks"]: bad.append((im["id"], domname, c["name"], "component modes"))
        ic = {c["name"]: c for c in identity["components"]}
        cc = {c["name"]: c for c in cross["components"]}
        if cc["G"]["hist"] != ic["G"]["hist"] or cc["G"]["modes"] != ic["G"]["modes"]: bad.append((im["id"], "cross G != identity G"))
        if "A" in ic and (cc["A"]["hist"] != ic["A"]["hist"] or cc["A"]["modes"] != ic["A"]["modes"]): bad.append((im["id"], "cross A != identity A"))
    add_check("E4 invariants: identity==E2, totals sums, cross G/A match identity, dict none consistent", bad)

    # ---------------- E5 ----------------
    bad = []
    for im in e5["images"]:
        e2im = e2_by_id[im["id"]]
        total_samples = sum(c["samples"] for c in e2im["components"])
        for N in ("8", "16", "32"):
            n = int(N)
            for name, p in im["sizes"][N].items():
                modes = p["modes"]; fb = p["blocks"]["full"]; by = p["bytes"]
                if sum(modes.values()) != fb: bad.append((im["id"], N, name, "modes"))
                if fb * n + p["blocks"]["tail_samples"] != total_samples: bad.append((im["id"], N, name, "sample conservation"))
                if by["RUN"] + by["INDEX"] + by["DIFF2"] + by["DIFF4"] + by["RAW"] + by["TAIL"] != by["total"]: bad.append((im["id"], N, name, "bytes sum"))
                if by["DIFF2"] != modes["DIFF2"] * (1 + n // 4) or by["DIFF4"] != modes["DIFF4"] * (1 + n // 2) or by["RAW"] != modes["RAW"] * (1 + n): bad.append((im["id"], N, name, "cost formula"))
                if not near(p["bpp"], by["total"] * 8.0 / im["pixels"]): bad.append((im["id"], N, name, "bpp"))
                if n == 16 and name == "none":
                    if strip_index(modes) != e2im["totals"]["modes"] or by["total"] != e2im["totals"]["bytes_total"]: bad.append((im["id"], "E5 N16 none != E2"))
    add_check("E5 invariants: sample conservation for N=8/16/32, cost formula, N=16 none == E2", bad)

    # ---------------- E2b ----------------
    bad = []
    tier_cost = {"RUN": 1, "T2": 5, "T3": 7, "T4": 9, "T5": 11, "T6": 13, "T7": 15, "RAW": 17}
    for im in e2b["images"]:
        e2im = e2_by_id[im["id"]]
        e2t = e2im["totals"]
        for c in im["components"] + [dict(im["totals"], name="ALL")]:
            fb = c["full_blocks"]; h = c["needed_bits_blocks"]
            if len(h) != 9 or sum(h.values()) != fb: bad.append((im["id"], c["name"], "need hist"))
            for vname, v in c["variants"].items():
                if sum(v["tier_blocks"].values()) != fb: bad.append((im["id"], c["name"], vname, "tier sum"))
                if v["tier_blocks"]["RUN"] != h["0"]: bad.append((im["id"], c["name"], vname, "RUN mismatch"))
                calc = sum(v["tier_blocks"][k] * tier_cost[k] for k in tier_cost) + c["tail_samples"]
                if calc != v["bytes"]: bad.append((im["id"], c["name"], vname, "bytes calc"))
                if not near(sum(v["tier_share"].values()), 1.0): bad.append((im["id"], c["name"], vname, "tier share sum"))
        tot = im["totals"]
        for key in ("full_blocks", "tails", "tail_samples"):
            if sum(c[key] for c in im["components"]) != tot[key]: bad.append((im["id"], "totals " + key))
        for b in range(9):
            if sum(c["needed_bits_blocks"][str(b)] for c in im["components"]) != tot["needed_bits_blocks"][str(b)]: bad.append((im["id"], "total need hist", b))
        for vname in ("only4_raw", "two_four_raw", "tiers_2_3_4_5_6_raw", "tiers_2_to_7_raw"):
            if sum(c["variants"][vname]["bytes"] for c in im["components"]) != tot["variants"][vname]["bytes"]: bad.append((im["id"], "total variant bytes", vname))
            for t in tier_cost:
                if sum(c["variants"][vname]["tier_blocks"][t] for c in im["components"]) != tot["variants"][vname]["tier_blocks"][t]: bad.append((im["id"], "total tier blocks", vname, t))
        if not near(tot["variants"]["two_four_raw"]["bpp"], e2t["bpp"]): bad.append((im["id"], "E2b two_four_raw != E2 baseline"))
        if not near(tot["variants"]["only4_raw"]["bpp"], e2t["variants"]["diff4_only"]["bpp"]): bad.append((im["id"], "E2b only4_raw != E2 diff4_only"))
        if tot["variants"]["only4_raw"]["bytes"] != e2t["variants"]["diff4_only"]["bytes"]: bad.append((im["id"], "only4 bytes != diff4_only bytes"))
    add_check("E2b invariants: needed-bits histogram sums, tier sums, byte model, totals=sum(components), (a)==E2 diff4_only, (b)==E2 baseline", bad)

    # ---------------- E6 ----------------
    bad = []
    for im in e6["images"]:
        e2im = e2_by_id[im["id"]]
        if im["lower_rows"] != im["height"] // 2: bad.append((im["id"], "lower_rows"))
        if im["lower_samples"] != (im["height"] // 2) * im["width"]: bad.append((im["id"], "lower_samples"))
        left = im["predictors"]["LEFT"]
        if not near(im["baseline_nodict_bpp"], e2im["totals"]["bpp"]): bad.append((im["id"], "baseline != E2"))
        if not near(left["estimated_bpp"], im["baseline_nodict_bpp"]): bad.append((im["id"], "LEFT != baseline"))
        if left["lower_y_bytes"] != im["left_lower_y_bytes"]: bad.append((im["id"], "left lower bytes"))
        for pred, p in im["predictors"].items():
            h = p["hist"]; r = p["residual"]; b = p["blocks"]
            if len(h) != 256 or sum(h) != im["lower_samples"]: bad.append((im["id"], pred, "hist sum"))
            if b["full"] * 16 + b["tail_samples"] != im["lower_samples"]: bad.append((im["id"], pred, "sample conservation"))
            if b["RUN"] + b["DIFF2"] + b["DIFF4"] + b["RAW"] != b["full"]: bad.append((im["id"], pred, "modes"))
            mean_abs = sum(abs(i - 128) * v for i, v in enumerate(h)) / im["lower_samples"]
            if not near(mean_abs, r["mean_abs"]): bad.append((im["id"], pred, "mean_abs from hist"))
            exp_fb = im["lower_rows"] if pred in ("UP_LEFT", "Gradient", "Paeth") else 0
            if p["fallback_samples"] != exp_fb: bad.append((im["id"], pred, "fallbacks"))
            lb = b["RUN"] + b["DIFF2"] * 5 + b["DIFF4"] * 9 + b["RAW"] * 17 + b["tail_samples"]
            if lb != p["lower_y_bytes"]: bad.append((im["id"], pred, "lower bytes"))
            if abs(p["estimated_total_bytes"] - (im["baseline_nodict_total_bytes"] - left["lower_y_bytes"] + p["lower_y_bytes"])) > 1e-9: bad.append((im["id"], pred, "estimated bytes"))
    add_check("E6 invariants: lower row geometry, hist->mean_abs, fallback counts, block costs, LEFT==baseline", bad)

    # ---------------- E8 ----------------
    bad = []
    for im in e8["images"]:
        fam = im["family"]
        if im["complete_groups"] != im["eligible_groups"] + im["complete_rows"]: bad.append((im["id"], "complete=eligible+rows"))
        if im["repeats"] > im["eligible_groups"]: bad.append((im["id"], "repeats>eligible"))
        runs = im["all_match_runs"]
        if runs["total_groups"] != im["repeats"]: bad.append((im["id"], "runs total != repeats"))
        if sum(runs["buckets"].values()) != runs["count"]: bad.append((im["id"], "bucket sum"))
        if im["secondary"]["repeats"] > im["secondary"]["eligible_groups"]: bad.append((im["id"], "sec repeats"))
        if im["secondary"]["runs"]["total_groups"] != im["secondary"]["repeats"]: bad.append((im["id"], "sec runs"))
        if im["repeats"] > 0 and im["secondary"]["repeats"] < im["repeats"]: bad.append((im["id"], "secondary should include primary matches"))
        if im["ideal_savings_bytes"] > im["repeated_baseline_bytes"]: bad.append((im["id"], "savings > repeated bytes"))
        W, H = im["width"], im["height"]
        if fam in ("rgb24", "rgba32"):
            ng = W // 16
            exp_rows = H; exp_groups = ng * H; exp_incl = (1 if W % 16 else 0) * H
        else:
            cw = (W + 1) // 2; ng = W // 32; ngc = (cw + 15) // 16
            exp_rows = H // 2; exp_groups = ng * exp_rows
            exp_incl = (H % 2) * ngc + exp_rows * max(0, ngc - ng)
        if (im["complete_rows"], im["complete_groups"], im["incomplete_groups"]) != (exp_rows, exp_groups, exp_incl):
            bad.append((im["id"], "geometry", (im["complete_rows"], im["complete_groups"], im["incomplete_groups"]), (exp_rows, exp_groups, exp_incl)))
        if im["eligible_groups"] != exp_groups - exp_rows: bad.append((im["id"], "eligible geometry"))
    add_check("E8 invariants: complete/eligible geometry, repeats==run totals, buckets, secondary superset", bad)

    # ---------------- CSV ----------------
    # E1
    e1_rows = []
    for im in e1["images"]:
        cb = im["component_block"]
        row = {k: im[k] for k in ("id", "label", "source", "family", "codec", "width", "height", "pixels")}
        if im["codec"] == "qoi":
            q = im["qoi"]
            row.update({
                "qoi_total_bytes": q["total_bytes"], "qoi_total_bpp": q["total_bpp"], "qoi_payload_bpp": q["payload_bpp"],
                "qoi_index_hits": q["index_hits"], "qoi_index_hit_rate_non_run": q["index_hit_rate_non_run"],
                "qoi_index_share_all": q["index_share_all_pixels"], "qoi_run_pixel_share": q["run_pixel_share"],
                "qoi_unique_color_share": q["unique_color_share"], "qoi_index_slot_conflicts": q["index_slot_conflicts"],
                "qoi_chunk_RUN": q["chunks"]["RUN"], "qoi_chunk_INDEX": q["chunks"]["INDEX"], "qoi_chunk_DIFF": q["chunks"]["DIFF"],
                "qoi_chunk_LUMA": q["chunks"]["LUMA"], "qoi_chunk_RGB": q["chunks"]["RGB"], "qoi_chunk_RGBA": q["chunks"]["RGBA"],
            })
        else:
            q = im["qoy"]
            row.update({"qoy_total_bytes": q["total_bytes"], "qoy_total_bpp": q["total_bpp"], "qoy_channels": q["channels"]})
        for k in ("none_bpp", "direct_sum_bpp", "direct_fnv1a_bpp", "direct_fmix_bpp", "fifo_bpp", "best_dict", "best_dict_bpp",
                  "none_total_bpp_with_header_32b", "best_dict_total_bpp_with_header_32b"):
            row["block_" + k] = cb[k]
        e1_rows.append(row)
    e1_cols = ["id", "label", "source", "family", "codec", "width", "height", "pixels",
               "qoi_total_bytes", "qoi_total_bpp", "qoi_payload_bpp", "qoi_index_hits", "qoi_index_hit_rate_non_run",
               "qoi_index_share_all", "qoi_run_pixel_share", "qoi_unique_color_share", "qoi_index_slot_conflicts",
               "qoi_chunk_RUN", "qoi_chunk_INDEX", "qoi_chunk_DIFF", "qoi_chunk_LUMA", "qoi_chunk_RGB", "qoi_chunk_RGBA",
               "qoy_total_bytes", "qoy_total_bpp", "qoy_channels",
               "block_none_bpp", "block_direct_sum_bpp", "block_direct_fnv1a_bpp", "block_direct_fmix_bpp", "block_fifo_bpp",
               "block_best_dict", "block_best_dict_bpp", "block_none_total_bpp_with_header_32b", "block_best_dict_total_bpp_with_header_32b"]
    write_csv(res / "e1_pixel_vs_block.csv", e1_cols, e1_rows)

    # E2
    e2_rows = []
    hist_rows = []
    for im in e2["images"]:
        tot = im["totals"]
        for c in im["components"]:
            s = c["samples"]; r = c["residual"]; mc = c["modes"]; fb = c["full_blocks"]
            e2_rows.append({
                "id": im["id"], "label": im["label"], "source": im["source"], "family": im["family"], "content": im["content"],
                "width": im["width"], "height": im["height"], "component": c["name"], "samples": s,
                "zero_share": r["zero_share"], "mean_abs": r["mean_abs"], "stddev": r["stddev"], "max_abs": r["max_abs"],
                "in_diff2_sample_share": r["in_diff2_sample_share"], "in_diff4_sample_share": r["in_diff4_sample_share"],
                "outside_diff4_sample_share": r["outside_diff4_sample_share"], "full_blocks": fb, "tails": c["tails"],
                "tail_samples": c["tail_samples"], "run_share": mc["RUN"] / fb if fb else 0.0,
                "diff2_share": mc["DIFF2"] / fb if fb else 0.0, "diff4_share": mc["DIFF4"] / fb if fb else 0.0,
                "raw_share": mc["RAW"] / fb if fb else 0.0, "bytes_total": c["bytes_total"], "bpp": c["bpp"],
            })
            for i, v in enumerate(c["hist"]):
                hist_rows.append({"id": im["id"], "component": c["name"], "residual": i - 128, "count": v})
    e2_cols = ["id", "label", "source", "family", "content", "width", "height", "component", "samples", "zero_share", "mean_abs",
               "stddev", "max_abs", "in_diff2_sample_share", "in_diff4_sample_share", "outside_diff4_sample_share", "full_blocks",
               "tails", "tail_samples", "run_share", "diff2_share", "diff4_share", "raw_share", "bytes_total", "bpp"]
    write_csv(res / "e2_component_residuals.csv", e2_cols, e2_rows)
    write_csv(res / "e2_residual_histograms.csv", ["id", "component", "residual", "count"], hist_rows)

    e2_tot_rows = []
    for im in e2["images"]:
        t = im["totals"]; m = t["modes"]; fb = t["full_blocks"]; bm = t["bytes_by_mode"]
        e2_tot_rows.append({
            "id": im["id"], "label": im["label"], "source": im["source"], "family": im["family"], "width": im["width"], "height": im["height"],
            "pixels": im["pixels"], "full_blocks": fb, "tails": t["tails"], "tail_samples": t["tail_samples"],
            "run_share": m["RUN"] / fb, "diff2_share": m["DIFF2"] / fb, "diff4_share": m["DIFF4"] / fb, "raw_share": m["RAW"] / fb,
            "bytes_RUN": bm["RUN"], "bytes_DIFF2": bm["DIFF2"], "bytes_DIFF4": bm["DIFF4"], "bytes_RAW": bm["RAW"], "bytes_TAIL": bm["TAIL"],
            "bytes_total": t["bytes_total"], "bpp": t["bpp"],
            "bytes_diff4_only": t["variants"]["diff4_only"]["bytes"], "bpp_diff4_only": t["variants"]["diff4_only"]["bpp"],
            "bytes_diff2_only": t["variants"]["diff2_only"]["bytes"], "bpp_diff2_only": t["variants"]["diff2_only"]["bpp"],
        })
    write_csv(res / "e2_image_totals.csv", ["id", "label", "source", "family", "width", "height", "pixels", "full_blocks", "tails", "tail_samples",
               "run_share", "diff2_share", "diff4_share", "raw_share", "bytes_RUN", "bytes_DIFF2", "bytes_DIFF4", "bytes_RAW", "bytes_TAIL",
               "bytes_total", "bpp", "bytes_diff4_only", "bpp_diff4_only", "bytes_diff2_only", "bpp_diff2_only"], e2_tot_rows)

    # E3
    e3_rows = []
    for im in e3["images"]:
        for name, p in im["pipelines"].items():
            m = p["modes"]; fb = p["blocks"]["full"]
            row = {"id": im["id"], "label": im["label"], "source": im["source"], "family": im["family"], "width": im["width"], "height": im["height"],
                   "pixels": im["pixels"], "pipeline": name, "policy": p["policy"], "hash": p["hash"], "bpp": p["bpp"],
                   "bytes_total": p["bytes"]["total"], "full_blocks": fb, "tails": p["blocks"]["tails"], "tail_samples": p["blocks"]["tail_samples"],
                   "run_share": m["RUN"] / fb, "diff2_share": m["DIFF2"] / fb, "diff4_share": m["DIFF4"] / fb, "raw_share": m["RAW"] / fb,
                   "index_count": m["INDEX"], "index_share": m["INDEX"] / fb}
            if name != "none":
                row.update({"lookups": p["lookups"], "hits": p["hits"], "hit_rate": p["hit_rate"], "index_share": p["index_share"],
                            "inserts": p["inserts"], "overwrites": p["overwrites"], "collisions": p.get("collisions", ""),
                            "final_occupied_slots": p["final_occupied_slots"], "distinct_inserted_contents": p["distinct_inserted_contents"]})
            else:
                row.update({"lookups": 0, "hits": 0, "hit_rate": 0.0, "inserts": 0, "overwrites": 0, "collisions": "", "final_occupied_slots": 0, "distinct_inserted_contents": 0})
            e3_rows.append(row)
    write_csv(res / "e3_dictionary.csv", ["id", "label", "source", "family", "width", "height", "pixels", "pipeline", "policy", "hash", "bpp",
               "bytes_total", "full_blocks", "tails", "tail_samples", "run_share", "diff2_share", "diff4_share", "raw_share", "index_count",
               "index_share", "lookups", "hits", "hit_rate", "inserts", "overwrites", "collisions", "final_occupied_slots", "distinct_inserted_contents"], e3_rows)

    # E3b
    e3b_rows = []
    for im in e3b["images"]:
        for name, p in im["pipelines"].items():
            for label in ("baseline", "write_all"):
                x = p[label]
                row = {"id": im["id"], "label": im["label"], "source": im["source"], "family": im["family"], "width": im["width"],
                       "height": im["height"], "pixels": im["pixels"], "pipeline": name, "write_policy": label, "bpp": x["bpp"],
                       "bytes_total": x["bytes_total"], "run_blocks": x["modes"]["RUN"], "index_blocks": x["modes"]["INDEX"],
                       "diff2_blocks": x["modes"]["DIFF2"], "diff4_blocks": x["modes"]["DIFF4"], "raw_blocks": x["modes"]["RAW"],
                       "lookups": x["lookups"], "hits": x["hits"], "hit_rate": x["hit_rate"], "index_share": x["index_share"],
                       "dictionary_writes": x["dictionary_writes"], "overwrites": x["overwrites"], "collisions": x["collisions"],
                       "final_occupied_slots": x["final_occupied_slots"], "distinct_inserted_contents": x["distinct_inserted_contents"],
                       "run_writes": x.get("run_writes", ""), "hit_rewrites": x.get("hit_rewrites", ""), "miss_writes": x.get("miss_writes", ""),
                       "delta_bpp_vs_baseline": p["delta_bpp"], "delta_hits_vs_baseline": p["delta_hits"],
                       "delta_hit_rate_vs_baseline": p["delta_hit_rate"]}
                e3b_rows.append(row)
    write_csv(res / "e3b_write_policy.csv", ["id", "label", "source", "family", "width", "height", "pixels", "pipeline", "write_policy",
               "bpp", "bytes_total", "run_blocks", "index_blocks", "diff2_blocks", "diff4_blocks", "raw_blocks", "lookups", "hits", "hit_rate",
               "index_share", "dictionary_writes", "overwrites", "collisions", "final_occupied_slots", "distinct_inserted_contents",
               "run_writes", "hit_rewrites", "miss_writes", "delta_bpp_vs_baseline", "delta_hits_vs_baseline", "delta_hit_rate_vs_baseline"], e3b_rows)

    # E4
    e4_tot = []
    e4_ch = []
    for im in e4["images"]:
        for domname in ("identity", "cross"):
            dom = im["domains"][domname]; t = dom["totals"]; m = t["modes"]; fb = t["full_blocks"]
            e4_tot.append({"id": im["id"], "label": im["label"], "source": im["source"], "family": im["family"],
                           "width": im["width"], "height": im["height"], "pixels": im["pixels"], "domain": domname,
                           "bpp": t["bpp"], "bpp_fmix": dom["dict"]["direct_fmix"]["bpp"], "bpp_fifo": dom["dict"]["fifo"]["bpp"],
                           "bytes_total": t["bytes_total"], "run_share": m["RUN"] / fb, "diff2_share": m["DIFF2"] / fb,
                           "diff4_share": m["DIFF4"] / fb, "raw_share": m["RAW"] / fb})
            for c in dom["components"]:
                r = c["residual"]; mc = c["modes"]; cfb = c["full_blocks"]
                e4_ch.append({"id": im["id"], "domain": domname, "channel": c["name"], "samples": c["samples"], "mean_abs": r["mean_abs"],
                              "stddev": r["stddev"], "max_abs": r["max_abs"], "zero_share": r["zero_share"],
                              "in_diff2_sample_share": r["in_diff2_sample_share"], "in_diff4_sample_share": r["in_diff4_sample_share"],
                              "run_share": mc["RUN"] / cfb if cfb else 0.0, "diff2_share": mc["DIFF2"] / cfb if cfb else 0.0,
                              "diff4_share": mc["DIFF4"] / cfb if cfb else 0.0, "raw_share": mc["RAW"] / cfb if cfb else 0.0,
                              "bytes_total": c["bytes_total"], "bpp": c["bpp"]})
    write_csv(res / "e4_transform_totals.csv", ["id", "label", "source", "family", "width", "height", "pixels", "domain", "bpp", "bpp_fmix", "bpp_fifo",
               "bytes_total", "run_share", "diff2_share", "diff4_share", "raw_share"], e4_tot)
    write_csv(res / "e4_transform_channels.csv", ["id", "domain", "channel", "samples", "mean_abs", "stddev", "max_abs", "zero_share",
               "in_diff2_sample_share", "in_diff4_sample_share", "run_share", "diff2_share", "diff4_share", "raw_share", "bytes_total", "bpp"], e4_ch)

    # E5
    e5_rows = []
    for im in e5["images"]:
        for N in ("8", "16", "32"):
            for name, p in im["sizes"][N].items():
                m = p["modes"]; fb = p["blocks"]["full"]
                row = {"id": im["id"], "label": im["label"], "source": im["source"], "family": im["family"], "width": im["width"],
                       "height": im["height"], "pixels": im["pixels"], "N": int(N), "pipeline": name, "bpp": p["bpp"], "bytes_total": p["bytes"]["total"],
                       "full_blocks": fb, "tails": p["blocks"]["tails"], "tail_samples": p["blocks"]["tail_samples"],
                       "run_share": m["RUN"] / fb, "diff2_share": m["DIFF2"] / fb, "diff4_share": m["DIFF4"] / fb, "raw_share": m["RAW"] / fb,
                       "index_share": m["INDEX"] / fb}
                if name != "none":
                    row.update({"hits": p["hits"], "hit_rate": p["hit_rate"], "inserts": p["inserts"], "overwrites": p["overwrites"]})
                e5_rows.append(row)
    write_csv(res / "e5_block_size.csv", ["id", "label", "source", "family", "width", "height", "pixels", "N", "pipeline", "bpp", "bytes_total",
               "full_blocks", "tails", "tail_samples", "run_share", "diff2_share", "diff4_share", "raw_share", "index_share", "hits", "hit_rate",
               "inserts", "overwrites"], e5_rows)

    # E6
    e6_rows = []
    for im in e6["images"]:
        for pred, p in im["predictors"].items():
            r = p["residual"]; b = p["blocks"]; fb = b["full"]
            e6_rows.append({"id": im["id"], "label": im["label"], "source": im["source"], "family": im["family"], "width": im["width"],
                            "height": im["height"], "pixels": im["pixels"], "predictor": pred, "lower_rows": im["lower_rows"],
                            "lower_samples": im["lower_samples"], "fallback_samples": p["fallback_samples"], "mean_abs": r["mean_abs"],
                            "stddev": r["stddev"], "max_abs": r["max_abs"], "zero_share": r["zero_share"],
                            "in_diff2_sample_share": r["in_diff2_sample_share"], "in_diff4_sample_share": r["in_diff4_sample_share"],
                            "outside_diff4_sample_share": r["outside_diff4_sample_share"], "full_blocks": fb, "tails": b["tails"],
                            "tail_samples": b["tail_samples"], "run_share": b["RUN"] / fb if fb else 0.0,
                            "diff2_share": b["DIFF2"] / fb if fb else 0.0, "diff4_share": b["DIFF4"] / fb if fb else 0.0,
                            "raw_share": b["RAW"] / fb if fb else 0.0, "lower_y_bytes": p["lower_y_bytes"],
                            "bits_per_lower_y_sample": p["bits_per_lower_y_sample"], "estimated_total_bytes": p["estimated_total_bytes"],
                            "estimated_bpp": p["estimated_bpp"], "baseline_nodict_bpp": im["baseline_nodict_bpp"]})
    write_csv(res / "e6_predictors.csv", ["id", "label", "source", "family", "width", "height", "pixels", "predictor", "lower_rows", "lower_samples",
               "fallback_samples", "mean_abs", "stddev", "max_abs", "zero_share", "in_diff2_sample_share", "in_diff4_sample_share",
               "outside_diff4_sample_share", "full_blocks", "tails", "tail_samples", "run_share", "diff2_share", "diff4_share", "raw_share",
               "lower_y_bytes", "bits_per_lower_y_sample", "estimated_total_bytes", "estimated_bpp", "baseline_nodict_bpp"], e6_rows)

    # E8
    e8_rows = []
    bucket_keys = [("1", "1"), ("2", "2"), ("3", "3"), ("4", "4"), ("5-8", "5_8"), ("9-16", "9_16"), ("17-32", "17_32"), ("33-64", "33_64"), ("65+", "65plus")]
    for im in e8["images"]:
        runs = im["all_match_runs"]; sec = im["secondary"]
        row = {"id": im["id"], "label": im["label"], "source": im["source"], "family": im["family"], "width": im["width"], "height": im["height"],
               "pixels": im["pixels"], "group_pixels": im["group_pixels"], "group_rows": im["group_rows"], "complete_rows": im["complete_rows"],
               "complete_groups": im["complete_groups"], "incomplete_groups": im["incomplete_groups"], "eligible_groups": im["eligible_groups"],
               "repeats": im["repeats"], "repeat_ratio_all_complete": im["repeat_ratio_all_complete"],
               "repeat_ratio_eligible": im["repeat_ratio_eligible"], "repeated_pixel_share": im["repeated_pixel_share"],
               "complete_group_baseline_bytes": im["complete_group_baseline_bytes"], "repeated_baseline_bytes": im["repeated_baseline_bytes"],
               "ideal_savings_bytes": im["ideal_savings_bytes"], "nodict_total_bytes": im["nodict_total_bytes"],
               "ideal_lower_bound_bpp": im["ideal_lower_bound_bpp"], "run_count": runs["count"], "run_total_groups": runs["total_groups"],
               "run_mean": runs["mean"], "run_max": runs["max"], "secondary_match_rule": im["secondary_match_rule"],
               "secondary_eligible_groups": sec["eligible_groups"], "secondary_repeats": sec["repeats"],
               "secondary_ratio_all_complete": sec["repeat_ratio_all_complete"], "secondary_ratio_eligible": sec["repeat_ratio_eligible"],
               "secondary_run_count": sec["runs"]["count"], "secondary_run_mean": sec["runs"]["mean"], "secondary_run_max": sec["runs"]["max"]}
        for label, key in bucket_keys:
            row["run_len_" + key] = runs["buckets"][label]
            row["secondary_run_len_" + key] = sec["runs"]["buckets"][label]
        e8_rows.append(row)
    e8_cols = ["id", "label", "source", "family", "width", "height", "pixels", "group_pixels", "group_rows", "complete_rows", "complete_groups",
               "incomplete_groups", "eligible_groups", "repeats", "repeat_ratio_all_complete", "repeat_ratio_eligible", "repeated_pixel_share",
               "complete_group_baseline_bytes", "repeated_baseline_bytes", "ideal_savings_bytes", "nodict_total_bytes", "ideal_lower_bound_bpp",
               "run_count", "run_total_groups", "run_mean", "run_max", "secondary_match_rule", "secondary_eligible_groups", "secondary_repeats",
               "secondary_ratio_all_complete", "secondary_ratio_eligible", "secondary_run_count", "secondary_run_mean", "secondary_run_max"] + \
              ["run_len_" + k for _, k in bucket_keys] + ["secondary_run_len_" + k for _, k in bucket_keys]
    write_csv(res / "e8_group_repeat.csv", e8_cols, e8_rows)

    # E2b
    e2b_rows = []
    for im in e2b["images"]:
        for c in im["components"] + [dict(im["totals"], name="ALL")]:
            fb = c["full_blocks"]; h = c["needed_bits_blocks"]; v = c["variants"]
            row = {"id": im["id"], "label": im["label"], "source": im["source"], "family": im["family"], "width": im["width"],
                   "height": im["height"], "pixels": im["pixels"], "component": c["name"], "full_blocks": fb, "tails": c["tails"],
                   "tail_samples": c["tail_samples"]}
            for b in range(9):
                row[f"needed_bits_{b}_blocks"] = h[str(b)]
                row[f"needed_bits_{b}_share"] = h[str(b)] / fb if fb else 0.0
            for vn in ("only4_raw", "two_four_raw", "tiers_2_3_4_5_6_raw", "tiers_2_to_7_raw"):
                row[vn + "_bpp"] = v[vn]["bpp"]
                row[vn + "_bytes"] = v[vn]["bytes"]
            for t in ("T2", "T3", "T4", "T5", "T6", "T7", "RAW"):
                row["tiers_2_3_4_5_6_raw_" + t + "_share"] = v["tiers_2_3_4_5_6_raw"]["tier_share"][t]
            e2b_rows.append(row)
    e2b_cols = ["id", "label", "source", "family", "width", "height", "pixels", "component", "full_blocks", "tails", "tail_samples"]
    e2b_cols += [f"needed_bits_{b}_{sfx}" for b in range(9) for sfx in ("blocks", "share")]
    e2b_cols += [vn + sfx for vn in ("only4_raw", "two_four_raw", "tiers_2_3_4_5_6_raw", "tiers_2_to_7_raw") for sfx in ("_bpp", "_bytes")]
    e2b_cols += ["tiers_2_3_4_5_6_raw_" + t + "_share" for t in ("T2", "T3", "T4", "T5", "T6", "T7", "RAW")]
    write_csv(res / "e2b_tier_width.csv", e2b_cols, e2b_rows)

    # ---------------- Markdown tables ----------------
    tab = []
    # E2 generated rgb
    for title, pred in [
        ("E2 生成 RGB/RGBA（无字典，16 样本块）", lambda im: im["source"] == "generated" and im["family"] in ("rgb24", "rgba32")),
        ("E2 生成 4:2:0（无字典，16 样本块）", lambda im: im["source"] == "generated" and im["family"] in ("i420", "yuva420p")),
        ("E2 真实图像（无字典，16 样本块）", lambda im: im["source"] == "real"),
    ]:
        rows = []
        for im in e2["images"]:
            if not pred(im): continue
            t = im["totals"]; m = t["modes"]; fb = t["full_blocks"]
            rows.append([im["id"], fmt(t["bpp"]), pct(m["RUN"] / fb), pct(m["DIFF2"] / fb, 2), pct(m["DIFF4"] / fb, 2),
                         pct(m["RAW"] / fb, 2), fmt(t["variants"]["diff4_only"]["bpp"]), fmt(t["variants"]["diff2_only"]["bpp"]), fb, t["tail_samples"]])
        tab.append("### " + title + "\n\n" + md(["图像", "bpp", "RUN%", "DIFF2%", "DIFF4%", "RAW%", "仅 DIFF4 bpp", "仅 DIFF2 bpp", "完整块", "尾样本"], rows))

    # E1
    rows = []
    for im in e1["images"]:
        if im["codec"] != "qoi": continue
        q = im["qoi"]; cb = im["component_block"]
        rows.append([im["id"], fmt(q["total_bpp"]), fmt(q["payload_bpp"]), fmt(q["index_hit_rate_non_run"], 4), pct(q["run_pixel_share"], 2),
                     pct(q["unique_color_share"], 2), fmt(cb["none_bpp"]), fmt(cb["best_dict_bpp"]), cb["best_dict"]])
    tab.append("### E1 RGB/RGBA：QOI 实测 vs 16 样本分量块\n\n" + md(["图像", "QOI 总 bpp", "QOI 载荷 bpp", "INDEX 命中率（非 RUN 像素）", "RUN 像素%", "唯一颜色%", "块 无字典 bpp", "块 最优字典 bpp", "最优字典"], rows))
    rows = []
    for im in e1["images"]:
        if im["codec"] != "qoy": continue
        q = im["qoy"]; cb = im["component_block"]
        rows.append([im["id"], q["channels"], fmt(q["total_bpp"]), fmt(cb["none_bpp"]), fmt(cb["best_dict_bpp"]), cb["best_dict"]])
    tab.append("### E1 4:2:0：QOY 实测 vs 16 样本分量块\n\n" + md(["图像", "通道", "QOY bpp", "块 无字典 bpp", "块 最优字典 bpp", "最优字典"], rows))

    # E3 wide
    rows = []
    for im in e3["images"]:
        p = im["pipelines"]
        def cell(n):
            return fmt(p[n]["bpp"]) + " / " + pct(p[n].get("hit_rate", 0.0), 1) + "%"
        rows.append([im["id"], fmt(p["none"]["bpp"]), cell("direct_sum"), cell("direct_fnv1a"), cell("direct_fmix"), cell("fifo")])
    tab.append("### E3 字典：各图 bpp / 命中率（命中率 = 命中 / 非 RUN 完整块的查找次数）\n\n" + md(["图像", "无字典 bpp", "直接映射 sum", "直接映射 fnv1a", "直接映射 fnv1a_fmix", "FIFO 精确查找"], rows))

    # E3 pooled
    rows = []
    for name in ("none", "direct_sum", "direct_fnv1a", "direct_fmix", "fifo"):
        hits = sum(im["pipelines"][name].get("hits", 0) for im in e3["images"])
        look = sum(im["pipelines"][name].get("lookups", 0) for im in e3["images"])
        bs = [im["pipelines"][name]["bpp"] for im in e3["images"]]
        zero = sum(1 for im in e3["images"] if name != "none" and im["pipelines"][name]["hits"] == 0)
        rows.append([name, fmt(sum(bs) / len(bs)), fmt(sum(im["pipelines"][name]["bpp"] for im in e3["images"] if im["source"] == "real") / 6, 3),
                     fmt(sum(im["pipelines"][name]["bpp"] for im in e3["images"] if im["source"] == "generated") / 13, 3),
                     fmt(hits / look, 4) if look else "-", zero])
    tab.append("### E3 汇总（19 图；真实 6 图与生成 13 图分列）\n\n" + md(["策略", "平均 bpp", "真实 6 图平均 bpp", "生成 13 图平均 bpp", "合并命中率", "零命中图数"], rows))

    # E4 totals compact
    rows = []
    for im in e4["images"]:
        a = im["domains"]["identity"]; b = im["domains"]["cross"]
        rows.append([im["id"], fmt(a["totals"]["bpp"]), fmt(b["totals"]["bpp"]), fmt(b["totals"]["bpp"] - a["totals"]["bpp"]),
                     fmt(a["dict"]["direct_fmix"]["bpp"]), fmt(b["dict"]["direct_fmix"]["bpp"]),
                     fmt(a["dict"]["fifo"]["bpp"]), fmt(b["dict"]["fifo"]["bpp"]),
                     pct(a["totals"]["modes"]["RAW"] / a["totals"]["full_blocks"], 1), pct(b["totals"]["modes"]["RAW"] / b["totals"]["full_blocks"], 1)])
    tab.append("### E4 RGB 跨通道变换：总 bpp（无字典 / fmix / FIFO）\n\n" + md(["图像", "原始 bpp", "跨通道 bpp", "Δ bpp", "原始 fmix", "跨通道 fmix", "原始 FIFO", "跨通道 FIFO", "原始 RAW%", "跨通道 RAW%"], rows))

    rows = []
    for im in e4["images"]:
        a = im["domains"]["identity"]; b = im["domains"]["cross"]
        ac = {c["name"]: c for c in a["components"]}; bc = {c["name"]: c for c in b["components"]}
        def tr(c):
            return fmt(c["residual"]["mean_abs"], 3) + " / " + pct(c["modes"]["RAW"] / c["full_blocks"], 1) + "%"
        rows.append([im["id"], tr(ac["R"]), tr(ac["G"]), tr(ac["B"]), tr(bc["G"]), tr(bc["R-G"]), tr(bc["B-G"])])
    tab.append("### E4 各通道：平均 |残差| / RAW 块占比\n\n" + md(["图像", "R（原始）", "G（原始）", "B（原始）", "G（变换）", "R-G（变换）", "B-G（变换）"], rows))

    # E5 wide
    rows = []
    for im in e5["images"]:
        s = im["sizes"]
        rows.append([im["id"]] + [fmt(s[N]["none"]["bpp"]) for N in ("8", "16", "32")] + [fmt(s[N]["fifo"]["bpp"]) for N in ("8", "16", "32")])
    tab.append("### E5 块大小：无字典 bpp（N=8/16/32）与 FIFO 灵敏度（平面→行→块顺序）\n\n" + md(["图像", "无字典 N=8", "无字典 N=16", "无字典 N=32", "FIFO N=8", "FIFO N=16", "FIFO N=32"], rows))
    groups = {}
    for im in e5["images"]:
        key = im["source"] + "/" + im["family"]
        groups.setdefault(key, []).append(im)
    rows = []
    for key, ims in groups.items():
        rows.append([key, len(ims)] + [fmt(sum(im["sizes"][N]["none"]["bpp"] for im in ims) / len(ims)) for N in ("8", "16", "32")])
    tab.append("### E5 按来源/族平均无字典 bpp\n\n" + md(["来源/族", "图数", "N=8", "N=16", "N=32"], rows))

    # E6
    rows = []
    for im in e6["images"]:
        for pred in ("LEFT", "UP", "UP_LEFT", "Gradient", "Average", "Paeth"):
            p = im["predictors"][pred]; r = p["residual"]; b = p["blocks"]; fb = b["full"]
            rows.append([im["id"], pred, fmt(r["mean_abs"], 3), pct(r["in_diff4_sample_share"], 2), pct(b["RUN"] / fb, 1), pct(b["DIFF2"] / fb, 1),
                         pct(b["DIFF4"] / fb, 1), pct(b["RAW"] / fb, 2), fmt(p["bits_per_lower_y_sample"], 3), fmt(p["estimated_bpp"])])
    tab.append("### E6 4:2:0 下行 Y 预测器（仅整块 16 样本；估算 bpp = 其余块保持 LEFT 无字典）\n\n" + md(["图像", "预测器", "平均|残差|", "DIFF4 样本%", "RUN 块%", "DIFF2 块%", "DIFF4 块%", "RAW 块%", "下行 Y bits/样本", "估算总 bpp"], rows))
    rows = []
    for im in e6["images"]:
        best = min(im["predictors"].items(), key=lambda kv: kv[1]["estimated_bpp"])
        rows.append([im["id"], fmt(im["predictors"]["LEFT"]["estimated_bpp"]), best[0], fmt(best[1]["estimated_bpp"]),
                     fmt(best[1]["estimated_bpp"] - im["predictors"]["LEFT"]["estimated_bpp"]), fmt(im["predictors"]["UP"]["estimated_bpp"]),
                     fmt(im["predictors"]["Paeth"]["estimated_bpp"]), fmt(im["predictors"]["Gradient"]["estimated_bpp"])])
    tab.append("### E6 每图最优预测器摘要\n\n" + md(["图像", "LEFT bpp", "最优预测器", "最优 bpp", "Δ bpp", "UP bpp", "Paeth bpp", "Gradient bpp"], rows))

    # E8
    rows = []
    for im in e8["images"]:
        r = im["all_match_runs"]; s = im["secondary"]
        rows.append([im["id"], im["complete_groups"], im["incomplete_groups"], im["repeats"], pct(im["repeat_ratio_all_complete"], 2),
                     pct(im["repeat_ratio_eligible"], 2), r["count"], fmt(r["mean"], 2), r["max"], pct(s["repeat_ratio_all_complete"], 2),
                     im["ideal_savings_bytes"], fmt(im["ideal_lower_bound_bpp"])])
    tab.append("### E8 组级左侧完整组重复（主口径：全部分量；次口径：4:2:0 仅 Y / RGBA 忽略 A）\n\n" + md(
        ["图像", "完整组", "不完整组", "重复组", "重复占比(全部完整组)", "重复占比(可匹配)", "连续段数", "平均连续长度", "最大连续长度", "次口径重复占比", "理想节省字节", "理想下界 bpp"], rows))

    # E3b tables
    rows = []
    for im in e3b["images"]:
        for name in ("direct_fmix", "fifo"):
            p = im["pipelines"][name]; b = p["baseline"]; w = p["write_all"]
            rows.append([im["id"], name, fmt(b["bpp"]), fmt(w["bpp"]), fmt(p["delta_bpp"]), pct(b["hit_rate"], 2), pct(w["hit_rate"], 2),
                         pct(p["delta_hit_rate"], 2), b["dictionary_writes"], w["dictionary_writes"], b["overwrites"], w["overwrites"],
                         b["final_occupied_slots"], w["final_occupied_slots"]])
    tab.append("### E3b 字典写入策略诊断：仅 DIFF/RAW miss 写入（基线） vs 所有完整块写入\n\n" + md(
        ["图像", "策略", "bpp 基线", "bpp 全写", "Δbpp", "命中率 基线", "命中率 全写", "Δ命中率", "写入 基线", "写入 全写", "覆盖 基线", "覆盖 全写", "占用 基线", "占用 全写"], rows))
    rows = []
    for name in ("direct_fmix", "fifo"):
        psb = [im["pipelines"][name] for im in e3b["images"]]
        bs = [p["baseline"]["bpp"] for p in psb]; ws = [p["write_all"]["bpp"] for p in psb]
        lb = sum(p["baseline"]["lookups"] for p in psb); hb = sum(p["baseline"]["hits"] for p in psb)
        lw = sum(p["write_all"]["lookups"] for p in psb); hw = sum(p["write_all"]["hits"] for p in psb)
        rows.append([name, fmt(sum(bs) / len(bs)), fmt(sum(ws) / len(ws)), fmt(sum(ws) / len(ws) - sum(bs) / len(bs)),
                     fmt(hb / lb, 4) if lb else "-", fmt(hw / lw, 4) if lw else "-",
                     sum(1 for p in psb if p["delta_bpp"] < -1e-12), sum(1 for p in psb if p["delta_bpp"] > 1e-12),
                     sum(1 for p in psb if abs(p["delta_bpp"]) <= 1e-12)])
    tab.append("### E3b 汇总（19 图）\n\n" + md(
        ["策略", "平均 bpp 基线", "平均 bpp 全写", "平均 Δbpp", "合并命中率 基线", "合并命中率 全写", "改善图数", "变差图数", "不变图数"], rows))

    # E2b tables
    rows = []
    for im in e2b["images"]:
        t = im["totals"]; h = t["needed_bits_blocks"]; fb = t["full_blocks"]; v = t["variants"]
        rows.append([im["id"]] + [pct(h[str(b)] / fb, 2) for b in range(9)] + [fmt(v["only4_raw"]["bpp"]), fmt(v["two_four_raw"]["bpp"]),
                     fmt(v["tiers_2_3_4_5_6_raw"]["bpp"]), fmt(v["tiers_2_to_7_raw"]["bpp"])])
    tab.append("### E2b 完整 16 样本块所需最大有符号位宽分布（%）与档位模型 bpp\n\n" + md(
        ["图像", "0(RUN)", "1bit", "2bit", "3bit", "4bit", "5bit", "6bit", "7bit", "8bit", "(a) 仅4/RAW", "(b) 2+4/RAW", "(c) 2..6/RAW", "(d) 2..7/RAW"], rows))
    rows = []
    groups2 = {}
    for im in e2b["images"]:
        groups2.setdefault(im["source"] + "/" + im["family"], []).append(im)
    for key, ims in groups2.items():
        def avg(vn):
            return sum(im["totals"]["variants"][vn]["bpp"] for im in ims) / len(ims)
        rows.append([key, len(ims), fmt(avg("only4_raw")), fmt(avg("two_four_raw")), fmt(avg("tiers_2_3_4_5_6_raw")), fmt(avg("tiers_2_to_7_raw"))])
    tab.append("### E2b 按来源/族平均 bpp\n\n" + md(["来源/族", "图数", "(a) 仅4/RAW", "(b) 2+4/RAW", "(c) 2..6/RAW", "(d) 2..7/RAW"], rows))
    rows = []
    for im in e2b["images"]:
        for c in im["components"]:
            h = c["needed_bits_blocks"]; fb = c["full_blocks"]; v = c["variants"]
            rows.append([im["id"], c["name"]] + [pct(h[str(b)] / fb, 2) for b in range(9)] + [fmt(v["two_four_raw"]["bpp"]), fmt(v["tiers_2_3_4_5_6_raw"]["bpp"])])
    tab.append("### E2b 按分量（bpp 为分量对全图像素的贡献，合计等于 ALL 行）\n\n" + md(
        ["图像", "分量", "0(RUN)", "1bit", "2bit", "3bit", "4bit", "5bit", "6bit", "7bit", "8bit", "(b) bpp", "(c) bpp"], rows))
    rows = []
    for im in e2b["images"]:
        t = im["totals"]; v = t["variants"]["tiers_2_3_4_5_6_raw"]
        rows.append([im["id"]] + [pct(v["tier_share"][k], 2) for k in ("RUN", "T2", "T3", "T4", "T5", "T6", "T7", "RAW")])
    tab.append("### E2b (c) 档位占比（{2,3,4,5,6} bit + RAW）\n\n" + md(["图像", "RUN", "T2", "T3", "T4", "T5", "T6", "T7", "RAW"], rows))
    # E4 收益分解
    rows = []
    for im in e4["images"]:
        a = im["domains"]["identity"]; b = im["domains"]["cross"]
        an = a["totals"]["bpp"]
        abest = min(a["dict"][n]["bpp"] for n in ("direct_fmix", "fifo"))
        bn = b["totals"]["bpp"]
        bbest = min(b["dict"][n]["bpp"] for n in ("direct_fmix", "fifo"))
        rows.append([im["id"], fmt(an), fmt(abest), fmt(bn), fmt(bbest), fmt(abest - an), fmt(bn - an), fmt(bbest - bn), fmt(bbest - an)])
    tab.append("### E4 每图收益分解（负值表示降低 bpp；best dict 取 fmix/FIFO 中更小者）\n\n" + md(
        ["图像", "原始 无字典", "原始 best", "跨通道 无字典", "跨通道 best", "字典收益(原始)", "变换收益(无字典)", "字典收益(跨通道)", "合计(跨通道 best − 原始无字典)"], rows))

    (res / "TABLES.md").write_text("\n\n".join(tab) + "\n", encoding="utf-8")

    # ---------------- verification.json ----------------
    failed = [c for c in checks if not c["ok"]]
    out_files = sorted([p for p in res.iterdir() if p.is_file() and p.name != "verification.json"])
    hashes = {p.name: sha256_file(p) for p in out_files}
    verification = {
        "checks_passed": len(checks) - len(failed),
        "checks_total": len(checks),
        "passed": len(failed) == 0,
        "checks": checks,
        "manifest_sha256": manifest_hashes,
        "result_sha256": hashes,
        "source_sha256": {"stats_tool.cpp": sha256_file(root / "research/qoi-next/analysis/stats_tool.cpp"),
                           "summarize.py": sha256_file(pathlib.Path(__file__).resolve())},
        "image_ids": ids,
        "note": "JSON/CSV/TABLES 均由 stats_tool.cpp + summarize.py 生成；不记录时间戳，重跑字节级一致。",
    }
    (res / "verification.json").write_text(json.dumps(verification, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    # 镜像到 bin/qoi-next-research/data/derived/qoi-next-stats/
    derived.mkdir(parents=True, exist_ok=True)
    for p in sorted(res.iterdir()):
        if p.is_file():
            shutil.copyfile(p, derived / p.name)

    print(f"checks: {verification['checks_passed']}/{verification['checks_total']} passed")
    for c in failed:
        print("FAIL:", c["name"], c["detail"])
    if failed:
        return 1
    print("tables:", res / "TABLES.md")
    print("derived mirror:", derived)
    return 0


if __name__ == "__main__":
    sys.exit(main())
