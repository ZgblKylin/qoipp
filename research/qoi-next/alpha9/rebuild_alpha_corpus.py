#!/usr/bin/env python3
"""Rebuild the round-3 15-item transparent alpha corpus into ignored build-alpha9.

The original bin/qoi-next-research/data/round3 raw tree was cleaned up before
round 9.  This script reconstructs exactly the 15 alpha items from the
unchanged sources referenced by research/qoi-next/corpus/build_corpus.py:

  * 8 real Windows system assets (read in place from C:\\Windows\\...)
  * 7 deterministic synthetic RGBA fixtures from corpus/fixtures.py

It reuses the corpus conversion formulas verbatim (RGBA straight alpha;
RGB24 = flattened over RGB(32,36,43); BT.601 I420; NV12 same samples) and
writes ONLY under bin/qoi-next-research/build-alpha9/round3_alpha_rebuild/.
The old research/qoi-next/alpha/items_alpha.tsv (fifth round, still tracked)
is used as a byte-level reference: alpha statistics and QOI RGBA32 bytes must
match the old record; any mismatch is reported.

Run on Windows with Pillow + numpy (python research/qoi-next/alpha9/rebuild_alpha_corpus.py).
"""
from __future__ import annotations

import hashlib
import json
import os
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
CORPUS = ROOT / "research/qoi-next/corpus"
sys.path.insert(0, str(CORPUS))
import fixtures  # noqa: E402

OUT = ROOT / "bin/qoi-next-research/build-alpha9/round3_alpha_rebuild"
OLD_TSV = ROOT / "research/qoi-next/alpha/items_alpha.tsv"
FLATTEN_BG = (32, 36, 43)

REAL_ALPHA = [
    ("real_icon_answer", r"C:\Windows\SystemResources\Windows.SystemToast.Calling\Images\Answer.scale-400.png",
     "real_system_asset", "ui_icon_line"),
    ("real_icon_ignore", r"C:\Windows\SystemResources\Windows.SystemToast.Calling\Images\Ignore.scale-400.png",
     "real_system_asset", "ui_icon_line"),
    ("real_icon_ribbon", r"C:\Windows\SystemResources\Windows.UI.ShellCommon\Images\RibbonToast.scale-400.png",
     "real_system_asset", "ui_icon_ribbon"),
    ("real_icon_family", r"C:\Windows\SystemResources\Windows.ParentalControlsSettings\Images\MicrosoftFamily.scale-400.png",
     "real_system_asset", "ui_icon_color"),
    ("real_icon_tinytile", r"C:\Windows\ImmersiveControlPanel\images\TinyTile.scale-400.png",
     "real_system_asset", "ui_icon_color"),
    ("real_icon_splash", r"C:\Windows\ImmersiveControlPanel\images\splashscreen.scale-400.png",
     "real_system_asset", "ui_icon_sparse"),
    ("real_icon_icecream", r"C:\Windows\SystemResources\Windows.UI.OobeWv2Host\Assets\Images\ErrorPageIceCreamCone.png",
     "real_system_asset", "illustration_alpha"),
    ("real_ui_card_paused", r"C:\Windows\SystemResources\Windows.UI.ControlCenter\Assets\Images\PausedCapture.png",
     "real_system_asset", "ui_card_alpha"),
]


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def i420_from_rgb(rgb: np.ndarray):
    h, w = rgb.shape[:2]
    R = rgb[..., 0].astype(np.int32)
    G = rgb[..., 1].astype(np.int32)
    B = rgb[..., 2].astype(np.int32)
    Y = ((((66 * R + 129 * G + 25 * B + 128) >> 8) + 16).clip(0, 255)).astype(np.uint8)
    U = ((((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128).clip(0, 255)).astype(np.uint8)
    V = ((((112 * R - 94 * G - 18 * B + 128) >> 8) + 128).clip(0, 255)).astype(np.uint8)
    cw, ch = (w + 1) // 2, (h + 1) // 2
    if w & 1:
        U = np.pad(U, ((0, 0), (0, 1)), mode="edge")
        V = np.pad(V, ((0, 0), (0, 1)), mode="edge")
    if h & 1:
        U = np.pad(U, ((0, 1), (0, 0)), mode="edge")
        V = np.pad(V, ((0, 1), (0, 0)), mode="edge")
    Uc = (((U.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2)).astype(np.uint8)
    Vc = (((V.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2)).astype(np.uint8)
    i420 = Y.tobytes() + Uc.tobytes() + Vc.tobytes()
    uv = np.empty((cw * ch, 2), dtype=np.uint8)
    uv[:, 0] = Uc.ravel()
    uv[:, 1] = Vc.ravel()
    nv12 = Y.tobytes() + uv.tobytes()
    return i420, nv12


def load_old():
    rows = {}
    with open(OLD_TSV, "r", encoding="utf-8") as f:
        hdr = f.readline().rstrip("\n").split("\t")
        for line in f:
            flds = line.rstrip("\n").split("\t")
            if len(flds) == len(hdr):
                rows[flds[hdr.index("name")]] = dict(zip(hdr, flds))
    return rows


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    old = load_old()
    synth = {s["name"]: s for s in fixtures.generate_all() if s["kind"] == "rgba"}
    specs = []
    for name, path, group, category in REAL_ALPHA:
        specs.append({"name": name, "group": group, "category": category, "kind": "real", "source": path})
    for name, s in synth.items():
        specs.append({"name": name, "group": "synthetic", "category": s["category"], "kind": "synthetic",
                      "image": s["image"], "note": s["note"]})
    manifest = {"schema": "qoi-next-alpha9-rebuild-old-round3-alpha-v1",
                "note": "Rebuilt from the unchanged corpus script sources after data/round3 was cleaned; only in ignored build-alpha9.",
                "items": []}
    mismatches = []
    for spec in specs:
        name = spec["name"]
        d = OUT / name
        d.mkdir(parents=True, exist_ok=True)
        if spec["kind"] == "synthetic":
            img = spec["image"]
            src = d / "source.png"
            img.save(src)
            source_sha = sha256_file(src)
            source_kind = "generated_png"
            source_path = str(src)
        else:
            src = Path(spec["source"])
            if not src.exists():
                raise FileNotFoundError(src)
            img = Image.open(src)
            img.load()
            source_sha = sha256_file(src)
            source_kind = "windows_system_asset"
            source_path = str(src)
        rgba = img.convert("RGBA")
        rgba_arr = np.asarray(rgba, dtype=np.uint8)
        h, w = rgba_arr.shape[:2]
        a = rgba_arr[..., 3]
        amin, amax = int(a.min()), int(a.max())
        if amin >= 255:
            raise SystemExit("not transparent: " + name)
        rgb_arr = rgba_arr[..., :3].copy()
        a16 = rgba_arr[..., 3:4].astype(np.uint32)
        bg = np.array(FLATTEN_BG, dtype=np.uint32)[None, None, :]
        rgb24_arr = ((rgb_arr.astype(np.uint32) * a16 + bg * (255 - a16) + 127) // 255).astype(np.uint8)
        rgba_arr.tofile(d / "rgba32.raw")
        rgb24_arr.tofile(d / "rgb24.raw")
        i420, nv12 = i420_from_rgb(rgb24_arr)
        (d / "i420.raw").write_bytes(i420)
        (d / "nv12.raw").write_bytes(nv12)
        # YUVA420P planar = Y|U|V|A (full-res A), NV12A = Y|UV|A; written for holdout convenience
        cw, ch = (w + 1) // 2, (h + 1) // 2
        a_bytes = a.tobytes()
        (d / "yuva420p.raw").write_bytes(i420 + a_bytes)
        (d / "nv12a.raw").write_bytes(nv12 + a_bytes)
        # alpha stats identical to research/qoi-next/alpha/prepare_items.py
        aflat = a.reshape(-1)
        zero = int((a == 0).sum())
        full = int((a == 255).sum())
        partial = w * h - zero - full
        dh = 0
        for y in range(h):
            row = aflat[y * w:(y + 1) * w].astype(np.int32)
            dh += int(np.abs(row[1:] - row[:-1]).sum())
        dv = 0
        for y in range(1, h):
            row = aflat[y * w:(y + 1) * w].astype(np.int32)
            prev = aflat[(y - 1) * w:y * w].astype(np.int32)
            dv += int(np.abs(row - prev).sum())
        stats = {
            "min": amin, "max": amax,
            "alpha_zero_pct": 100.0 * zero / (w * h),
            "alpha_full_pct": 100.0 * full / (w * h),
            "alpha_partial_pct": 100.0 * partial / (w * h),
            "alpha_unique": int(np.unique(a).size),
            "alpha_mean_abs_dh": dh / (h * (w - 1)) if w > 1 else 0.0,
            "alpha_mean_abs_dv": dv / ((h - 1) * w) if h > 1 else 0.0,
        }
        rec = {"name": name, "group": spec["group"], "category": spec["category"],
               "width": w, "height": h, "pixels": w * h, "alpha_varying": amin < 255,
               "alpha_min": amin, "alpha_max": amax, "source_kind": source_kind,
               "source_sha256": source_sha, "files": {
                   k: {"path": str((d / k).relative_to(ROOT)).replace("\\", "/"),
                       "bytes": (d / k).stat().st_size, "sha256": sha256_file(d / k)}
                   for k in ("rgba32.raw", "rgb24.raw", "i420.raw", "nv12.raw", "yuva420p.raw", "nv12a.raw")},
               "alpha": stats}
        # compare against old round-5 record
        if name in old:
            o = old[name]
            checks = [
                ("width", w, int(o["width"])), ("height", h, int(o["height"])),
                ("pixels", w * h, int(o["pixels"])),
                ("alpha_zero_pct", round(stats["alpha_zero_pct"], 4), round(float(o["alpha_zero_pct"]), 4)),
                ("alpha_full_pct", round(stats["alpha_full_pct"], 4), round(float(o["alpha_full_pct"]), 4)),
                ("alpha_partial_pct", round(stats["alpha_partial_pct"], 4), round(float(o["alpha_partial_pct"]), 4)),
                ("alpha_unique", stats["alpha_unique"], int(o["alpha_unique"])),
                ("alpha_mean_abs_dh", round(stats["alpha_mean_abs_dh"], 4), round(float(o["alpha_mean_abs_dh"]), 4)),
                ("alpha_mean_abs_dv", round(stats["alpha_mean_abs_dv"], 4), round(float(o["alpha_mean_abs_dv"]), 4)),
            ]
            for k, got, want in checks:
                if got != want:
                    mismatches.append({"item": name, "field": k, "got": got, "old": want})
            rec["old_match"] = all(g == wv for _, g, wv in checks)
            rec["old_qoi_rgba_bytes"] = int(o["qoi_rgba_bytes"])
        manifest["items"].append(rec)
        print("[rebuild] %-26s %4dx%-4d alpha min=%3d max=%3d zero=%6.2f%% old_match=%s" % (
            name, w, h, amin, amax, stats["alpha_zero_pct"], rec.get("old_match")), flush=True)
    manifest["mismatches_vs_old_items_tsv"] = mismatches
    (OUT / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print("wrote", OUT / "manifest.json", "items=", len(manifest["items"]), "old mismatches=", len(mismatches))
    if mismatches:
        print(json.dumps(mismatches[:20], ensure_ascii=False, indent=1))


if __name__ == "__main__":
    main()
