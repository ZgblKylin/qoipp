#!/usr/bin/env python3
"""Build the QOI Next round-3 validation corpus (real local images + synthetic fixtures).

Windows CPython 3.10 + Pillow 11.0.0 + numpy 1.26.3 (the versions recorded in the
manifest of the checked-in run). Writes ONLY to
  bin/qoi-next-research/data/round3/            (ignored raw data, previews, manifest)
  research/qoi-next/corpus/                     (scripts + REPORT.md + results/)
System wallpapers and system icon assets are never copied into tracked paths.

Usage (from any directory):
  python research/qoi-next/corpus/build_corpus.py
  python research/qoi-next/corpus/build_corpus.py --only real_land_lake_forest,syn_ui_dashboard_light
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE))
import fixtures  # noqa: E402

DATA = ROOT / "bin/qoi-next-research/data/round3"
REAL = ROOT / "bin/qoi-next-research/data/real"
FLATTEN_BG = (32, 36, 43)
CONV_RGB24 = ("8-bit interleaved RGB24, row-major top-down. Opaque items: source RGB "
              "(JPEG decoded with Pillow, no ICC transform). Alpha items: straight alpha composited "
              "over RGB(32,36,43): out = round((src*a + bg*(255-a))/255).")
CONV_RGBA32 = ("8-bit interleaved straight (non-premultiplied) RGBA, row-major top-down. "
               "Source alpha preserved; LA sources become RGBA by replicating L into R,G,B.")
CONV_I420 = ("Dataset preparation only (not codec behavior). BT.601 limited-range integer approximation "
             "from rgb24: Y=((66R+129G+25B+128)>>8)+16; U=((-38R-74G+112B+128)>>8)+128; "
             "V=((112R-94G-18B+128)>>8)+128; clip 0..255. Chroma: 2x2 box average "
             "(sum+2)>>2 after edge-padding odd w/h. Layout Y | U | V; cw=ceil(w/2), ch=ceil(h/2).")
CONV_NV12 = ("Same Y and chroma samples as i420; layout Y | interleaved UV (u0,v0,u1,v1,...). "
             "build_corpus.py asserts y_equals_i420, u_equals_i420, v_equals_i420 after writing. "
             "NV12 and I420 are logically identical and share one baseline row in the stats.")
RIGHTS_NOTE = ("Local-only validation data. Windows wallpapers / system PNG assets are Microsoft system "
               "content referenced in place; only derived raw bytes live under the git-ignored bin/ tree. "
               "Do not redistribute the raw files or previews.")

# (name, absolute source path, group, category, tags, Chinese note)
REAL_OPAQUE = [
    ("real_land_lake_forest", r"C:\Windows\Web\Wallpaper\ThemeC\img29.jpg", "real_wallpaper",
     "natural_landscape", ["photo", "landscape", "lake", "forest", "teal"],
     "ThemeC 山湖森林：真实壁纸，青绿色湖面与针叶林，细节丰富"),
    ("real_land_sunrise", r"C:\Windows\Web\Wallpaper\ThemeC\img30.jpg", "real_wallpaper",
     "natural_landscape", ["photo", "landscape", "lake", "sunrise", "warm"],
     "ThemeC 日出湖面：暖色晨光 + 冷色湖水，大面积平滑天空"),
    ("real_land_mountains", r"C:\Windows\Web\Wallpaper\ThemeC\img31.jpg", "real_wallpaper",
     "natural_landscape", ["photo", "landscape", "mountain", "lake", "pale"],
     "ThemeC 浅色雪山湖：低对比高调风景，接近 ThemeD 的浅色纸张但为自然纹理"),
    ("real_land_sunset_hires", r"C:\Windows\Web\Screen\img102.jpg", "real_wallpaper",
     "natural_landscape", ["photo", "landscape", "sunset", "hires", "6400x4000"],
     "Screen/img102：6400x4000（全库最大）日落湖面倒影，暖橙天空+暗部山体"),
    ("real_shot_game_character", r"C:\Users\zgblc\Pictures\Screenshots\屏幕截图 2023-03-10 204757.png",
     "real_screenshot", "game_screenshot", ["screenshot", "character", "white_background", "anime", "opaque"],
     "本机唯一用户截图（891x800 RGBA，alpha 全 255）：白底二次元游戏角色，非 UI 布局截图"),
    ("real_glow_purple", r"C:\Windows\Web\Wallpaper\ThemeA\img20.jpg", "real_wallpaper",
     "dark_abstract_glow", ["dark", "abstract", "gradient", "glow", "purple"],
     "ThemeA 暗底紫色光晕弧（4K）"),
    ("real_glow_green", r"C:\Windows\Web\Wallpaper\ThemeA\img23.jpg", "real_wallpaper",
     "dark_abstract_glow", ["dark", "abstract", "gradient", "glow", "green"],
     "ThemeA 暗底绿紫光晕弧（4K），与 img20 同几何不同配色"),
    ("real_ribbon_orange", r"C:\Windows\Web\Wallpaper\ThemeB\img25.jpg", "real_wallpaper",
     "dark_abstract_ribbon", ["dark", "abstract", "3d", "ribbon", "colorful"],
     "ThemeB 暗底彩色立体缎带（3840x2400），高饱和平滑曲面"),
    ("real_ribbon_oddh", r"C:\Windows\Web\Wallpaper\ThemeB\img24.jpg", "real_wallpaper",
     "dark_abstract_ribbon", ["dark", "abstract", "3d", "ribbon", "odd_height"],
     "ThemeB 暗底立体丝带，3840x2401 奇高度（4:2:0 边缘填充覆盖）"),
    ("real_ribbon_oddw", r"C:\Windows\Web\Screen\img103.jpg", "real_wallpaper",
     "dark_abstract_ribbon", ["dark", "abstract", "3d", "ribbon", "odd_width"],
     "Screen/img103 暗底彩色缎带，3839x2400 奇宽度"),
    ("real_paper_pink", r"C:\Windows\Web\Wallpaper\ThemeD\img34.jpg", "real_wallpaper",
     "light_abstract_paper", ["light", "abstract", "paper", "low_contrast", "pink"],
     "ThemeD 浅粉折纸花朵，3840x2400，浅色低对比"),
    ("real_paper_grey_oddw", r"C:\Windows\Web\Wallpaper\ThemeD\img33.jpg", "real_wallpaper",
     "light_abstract_paper", ["light", "abstract", "paper", "low_contrast", "odd_width"],
     "ThemeD 浅灰绿折纸，3841x2400 奇宽度，浅色低对比"),
    ("real_paper_pale_blue", r"C:\Windows\Web\Screen\img104.jpg", "real_wallpaper",
     "light_abstract_paper", ["light", "abstract", "folds", "low_contrast"],
     "Screen/img104 浅蓝灰色折面（3840x2400），大面积柔和渐变"),
    ("real_bloom_dark_1200", r"C:\Windows\Web\4K\Wallpaper\Windows\img19_1920x1200.jpg",
     "real_wallpaper", "windows_bloom", ["dark", "windows_bloom", "blue", "1920x1200"],
     "Windows/img19 暗底蓝色花冠的 1920x1200 降采样版本（非 4K，与现有 win_img0 同为蓝色花冠但深色）"),
    ("real_bloom_bright_uhd", r"C:\Windows\Web\Screen\img100.jpg", "real_wallpaper",
     "windows_bloom", ["light", "windows_bloom", "blue", "16:9", "3840x2160"],
     "Screen/img100 亮色 Windows 11 蓝色花冠，3840x2160（16:9）"),
    ("real_flat_blue", r"C:\Windows\Web\Screen\img105.jpg", "real_wallpaper",
     "flat_color", ["flat_color", "solid", "blue", "extreme_run"],
     "Screen/img105 纯平蓝色壁纸 1920x1200（几乎全部为 RUN 的极端）"),
    ("real_silk_dark", r"C:\Windows\Web\touchkeyboard\TouchKeyboardThemeDark000.jpg",
     "real_wallpaper", "silk_texture", ["texture", "dark", "smooth_gradient", "16:9"],
     "touchkeyboard 深色丝绸背景 2736x1539（仅背景图，不含键盘 UI）"),
    ("real_silk_light", r"C:\Windows\Web\touchkeyboard\TouchKeyboardThemeLight001.jpg",
     "real_wallpaper", "silk_texture", ["texture", "light", "smooth_gradient", "16:9"],
     "touchkeyboard 浅色丝绸背景 2736x1539（仅背景图，不含键盘 UI）"),
]

REAL_ALPHA = [
    ("real_icon_answer", r"C:\Windows\SystemResources\Windows.SystemToast.Calling\Images\Answer.scale-400.png",
     "real_system_asset", "ui_icon_line", ["icon", "line_art", "white", "alpha", "96x96"],
     "系统来电 Answer 电话线条图标 96x96（源 LA，透明底白色抗锯齿线条）"),
    ("real_icon_ignore", r"C:\Windows\SystemResources\Windows.SystemToast.Calling\Images\Ignore.scale-400.png",
     "real_system_asset", "ui_icon_line", ["icon", "line_art", "white", "alpha", "96x96"],
     "系统来电 Ignore 叉号线条图标 96x96（源 LA）"),
    ("real_icon_ribbon", r"C:\Windows\SystemResources\Windows.UI.ShellCommon\Images\RibbonToast.scale-400.png",
     "real_system_asset", "ui_icon_ribbon", ["icon", "award", "white", "alpha", "256x256"],
     "系统 RibbonToast 奖章线条图标 256x256（透明底）"),
    ("real_icon_family", r"C:\Windows\SystemResources\Windows.ParentalControlsSettings\Images\MicrosoftFamily.scale-400.png",
     "real_system_asset", "ui_icon_color", ["icon", "colorful", "family", "alpha", "256x256"],
     "系统 MicrosoftFamily 彩色三人图标 256x256（透明底，蓝色系）"),
    ("real_icon_tinytile", r"C:\Windows\ImmersiveControlPanel\images\TinyTile.scale-400.png",
     "real_system_asset", "ui_icon_color", ["icon", "gear", "colorful", "alpha", "284x284"],
     "控制面板 TinyTile 齿轮图标 284x284（透明底、带阴影 alpha）"),
    ("real_icon_splash", r"C:\Windows\ImmersiveControlPanel\images\splashscreen.scale-400.png",
     "real_system_asset", "ui_icon_sparse", ["icon", "gear", "sparse", "alpha", "2480x1200"],
     "控制面板 splash 齿轮 logo：2480x1200 画布上极稀疏透明（约 95% 全透明），大 RUN/INDEX 场景"),
    ("real_icon_icecream", r"C:\Windows\SystemResources\Windows.UI.OobeWv2Host\Assets\Images\ErrorPageIceCreamCone.png",
     "real_system_asset", "illustration_alpha", ["illustration", "colorful", "alpha", "1080x1080", "antialias"],
     "系统 OOBE 冰淇淋错误插画 1080x1080 RGBA：彩色平滑渐变+抗锯齿白圆+透明底"),
    ("real_ui_card_paused", r"C:\Windows\SystemResources\Windows.UI.ControlCenter\Assets\Images\PausedCapture.png",
     "real_system_asset", "ui_card_alpha", ["ui_card", "rounded", "alpha", "414x260", "windows_bloom"],
     "ControlCenter PausedCapture 圆角卡片 414x260 RGBA（源 alpha 64..255，含圆角/透明边缘）"),
]

EXISTING_REAL = [("win_img0", 3840, 2400), ("win_img28", 3840, 2400), ("win_img50", 280, 175)]


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def raw_file_info(rel: str, path: Path) -> dict:
    return {"path": rel, "bytes": path.stat().st_size, "sha256": sha256_file(path)}


def i420_from_rgb(rgb: np.ndarray):
    """Deterministic BT.601 limited-range 4:2:0 conversion (identical to analysis/prepare_real.py)."""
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
    return i420, nv12, Y, Uc, Vc, cw, ch


def process_item(spec: dict, only: set[str] | None):
    name = spec["name"]
    if only is not None and name not in only:
        return None
    item_dir = DATA / name
    item_dir.mkdir(parents=True, exist_ok=True)

    # ---------------- obtain source pixels ----------------
    if spec["kind"] == "synthetic":
        img = spec["image"]
        src_saved = item_dir / "source.png"
        img.save(src_saved)
        source_display = str(src_saved.relative_to(ROOT)).replace("\\", "/")
        source_kind = "generated_png"
        source_sha = sha256_file(src_saved)
        source_bytes = src_saved.stat().st_size
        source_format = "PNG (Pillow deterministic save)"
        source_mode = img.mode
        source_w, source_h = img.size
        src_note = "generated by research/qoi-next/corpus/fixtures.py"
    else:
        src = Path(spec["source"])
        if not src.exists():
            raise FileNotFoundError(f"missing source: {src}")
        img = Image.open(src)
        img.load()
        source_display = str(src)
        source_kind = spec["source_kind"]
        source_sha = sha256_file(src)
        source_bytes = src.stat().st_size
        source_format = img.format or src.suffix.lstrip(".").upper()
        source_mode = img.mode
        source_w, source_h = img.size
        src_note = "read in place; source not copied to tracked paths"

    # ---------------- normalise channels / alpha ----------------
    alpha_stats = None
    has_alpha = False
    rgba_arr = None
    if source_mode in ("RGBA", "LA", "PA") or (spec["kind"] == "synthetic" and spec["layout"] == "rgba"):
        rgba = img.convert("RGBA")
        rgba_arr = np.asarray(rgba, dtype=np.uint8)
        a = rgba_arr[..., 3]
        amin, amax = int(a.min()), int(a.max())
        if amin < 255:
            has_alpha = True
            alpha_stats = {
                "min": amin, "max": amax,
                "zero_share": float((a == 0).mean()),
                "opaque_share": float((a == 255).mean()),
                "partial_share": float(((a > 0) & (a < 255)).mean()),
            }
    if has_alpha:
        rgb_arr = rgba_arr[..., :3].copy()
        a16 = rgba_arr[..., 3:4].astype(np.uint32)
        bg = np.array(FLATTEN_BG, dtype=np.uint32)[None, None, :]
        flat = (rgb_arr.astype(np.uint32) * a16 + bg * (255 - a16) + 127) // 255
        rgb24_arr = flat.astype(np.uint8)
        rgb24_semantics = "alpha_flattened_over_RGB(32,36,43)"
    else:
        rgba_arr = None
        rgb24_arr = np.asarray(img.convert("RGB"), dtype=np.uint8)
        rgb24_semantics = "source_RGB" if source_mode == "RGB" else (
            "source_RGBA_with_constant_alpha_255_converted_to_RGB" if source_mode == "RGBA" else "converted_to_RGB")
    h, w = rgb24_arr.shape[:2]
    cw, ch = (w + 1) // 2, (h + 1) // 2

    # ---------------- export raw files ----------------
    files = {}
    p_rgb = item_dir / "rgb24.raw"
    rgb24_arr.tofile(p_rgb)
    files["rgb24"] = raw_file_info(str(p_rgb.relative_to(ROOT)).replace("\\", "/"), p_rgb)
    if has_alpha:
        p_rgba = item_dir / "rgba32.raw"
        rgba_arr.tofile(p_rgba)
        files["rgba32"] = raw_file_info(str(p_rgba.relative_to(ROOT)).replace("\\", "/"), p_rgba)

    i420, nv12, Y, Uc, Vc, cw2, ch2 = i420_from_rgb(rgb24_arr)
    assert (cw2, ch2) == (cw, ch)
    assert len(i420) == w * h + 2 * cw * ch
    assert len(nv12) == w * h + 2 * cw * ch
    # explicit logical checks (the two files must carry the same Y and chroma samples)
    y_bytes = w * h
    assert i420[:y_bytes] == nv12[:y_bytes]
    uv = np.frombuffer(nv12[y_bytes:], dtype=np.uint8).reshape(ch, cw, 2)
    assert uv[..., 0].tobytes() == Uc.tobytes() and uv[..., 1].tobytes() == Vc.tobytes()
    u_bytes = cw * ch
    assert i420[y_bytes:y_bytes + u_bytes] == Uc.tobytes()
    assert i420[y_bytes + u_bytes:] == Vc.tobytes()
    p_i420 = item_dir / "i420.raw"
    p_i420.write_bytes(i420)
    files["i420"] = raw_file_info(str(p_i420.relative_to(ROOT)).replace("\\", "/"), p_i420)
    p_nv12 = item_dir / "nv12.raw"
    p_nv12.write_bytes(nv12)
    files["nv12"] = raw_file_info(str(p_nv12.relative_to(ROOT)).replace("\\", "/"), p_nv12)

    # ---------------- manifest entry ----------------
    conversions = {"rgb24": CONV_RGB24, "i420": CONV_I420, "nv12": CONV_NV12}
    if has_alpha:
        conversions["rgba32"] = CONV_RGBA32
    entry = {
        "name": name,
        "group": spec["group"],
        "category": spec["category"],
        "tags": spec["tags"],
        "note_zh": spec["note"],
        "source": source_display,
        "source_kind": source_kind,
        "source_format": source_format,
        "source_mode": source_mode,
        "source_width": source_w,
        "source_height": source_h,
        "source_bytes": source_bytes,
        "source_sha256": source_sha,
        "source_note": src_note,
        "width": w, "height": h, "cw": cw, "ch": ch,
        "bit_depth_per_channel": 8,
        "channels": 4 if has_alpha else 3,
        "has_alpha": has_alpha,
        "alpha": alpha_stats,
        "rgb24_semantics": rgb24_semantics,
        "flatten_bg_rgb": list(FLATTEN_BG) if has_alpha else None,
        "files": files,
        "conversions": conversions,
    }
    return entry


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", default="", help="comma separated item names (manifest/dataset are rebuilt for all)")
    args = ap.parse_args()
    only = set(x for x in args.only.split(",") if x) or None

    DATA.mkdir(parents=True, exist_ok=True)
    # delete stale manifest first so a partial --only run cannot look complete
    (DATA / "manifest.json").unlink(missing_ok=True)

    real_meta = {}
    for name, path, group, category, tags, note in REAL_OPAQUE + REAL_ALPHA:
        real_meta[name] = {"name": name, "source": path, "group": group, "category": category,
                           "tags": tags, "note": note, "kind": "real", "source_kind":
                           "windows_system_wallpaper" if path.lower().startswith(r"c:\windows\web") else
                           ("local_user_screenshot" if "Screenshots" in path else "windows_system_asset")}
    synth = fixtures.generate_all()
    for s in synth:
        real_meta[s["name"]] = {"name": s["name"], "group": "synthetic", "category": s["category"],
                                "tags": s["tags"], "note": s["note"], "kind": "synthetic",
                                "image": s["image"], "layout": s["kind"]}
    specs = list(real_meta.values())
    entries = []
    for spec in specs:
        if only is not None and spec["name"] not in only:
            continue
        t0 = __import__("time").time()
        entry = process_item(spec, only)
        if entry is not None:
            entries.append(entry)
            print(f"[build] {entry['name']}: {entry['width']}x{entry['height']} alpha={entry['has_alpha']} "
                  f"rgb24={entry['files']['rgb24']['bytes']} ({__import__('time').time()-t0:.1f}s)", flush=True)

    if only is not None:
        print("--only run: manifest.json not written (rebuild full set to finish).")
        return

    # ---------------- dataset TSV for corpus_stats ----------------
    lines = ["name\tlayout\twidth\theight\tpath"]
    for e in entries:
        layouts = (["rgba32"] if e["has_alpha"] else []) + ["rgb24", "i420"]
        for lay in layouts:
            lines.append(f"{e['name']}\t{lay}\t{e['width']}\t{e['height']}\t{e['name']}/{lay}.raw")
    (DATA / "dataset.tsv").write_text("\n".join(lines) + "\n", encoding="utf-8")

    # ---------------- validation TSV + expected hashes of existing real data ----------------
    vlines = ["name\tlayout\twidth\theight\tpath"]
    old_manifest = json.loads((REAL / "manifest.json").read_text(encoding="utf-8"))
    old = {it["name"]: it for it in old_manifest["items"]}
    for nm, w, h in EXISTING_REAL:
        vlines.append(f"{nm}\trgb24\t{w}\t{h}\t../real/{nm}_rgb24.raw")
        vlines.append(f"{nm}\ti420\t{w}\t{h}\t../real/{nm}_i420.raw")
    (DATA / "validation_real.tsv").write_text("\n".join(vlines) + "\n", encoding="utf-8")

    # ---------------- manifest ----------------
    fonts = []
    for key, fname in fixtures.FONT_FILES.items():
        fp = fixtures.FONT_DIR / fname
        if fp.exists():
            fonts.append({"key": key, "file": str(fp), "bytes": fp.stat().st_size, "sha256": sha256_file(fp)})
    excluded = {
        "existing_real_kept_separate": ["win_img0 (Windows/img0.jpg, same sha as img14)", "win_img28 (ThemeC/img28.jpg)", "win_img50 (Spotlight/img50.jpg)"],
        "duplicate_content_skipped": [
            "C:\\Windows\\Web\\Wallpaper\\Spotlight\\img14.jpg sha256 equals existing win_img0 source",
            "C:\\Windows\\Web\\Screen\\img101.jpg sha256 equals ThemeA\\img21.jpg",
            "C:\\Windows\\Web\\4K\\Wallpaper\\Windows\\img0_1920x1200.jpg and img19_1920x1200.jpg are rescaled variants of img0/img19 (img19_1200 used; img0 not repeated)",
        ],
        "not_ui": [
            "C:\\Windows\\Web\\Screen\\img100..105 are lock-screen wallpaper JPGs, not UI screenshots",
            "C:\\Windows\\Web\\touchkeyboard\\*.jpg are abstract silk backgrounds, not keyboard UI",
            "C:\\Users\\zgblc\\Pictures\\Screenshots\\屏幕截图 2023-03-10 204757.png is a game character capture on white, not a UI layout",
        ],
        "video_frames": "NOT covered: ffmpeg is available but no local video files were found in the searched locations",
        "wallpapers_not_selected": "remaining ThemeA/B/C/D, Windows and Screen derivatives were inspected via contact sheets and not selected (redundant palette/geometry)",
    }
    manifest = {
        "schema": "qoi-next-round3-corpus-v1",
        "note": "Diagnostic validation corpus for QOI Next round-3 candidates; RGB24/I420/NV12 conversions are external dataset preparation only, not codec behavior.",
        "rights_note": RIGHTS_NOTE,
        "tool_versions": {"python": sys.version.split()[0], "Pillow": Image.__version__, "numpy": np.__version__},
        "generator": "research/qoi-next/corpus/build_corpus.py + fixtures.py (no randomness; fixed constants and formulas)",
        "layout_semantics": {
            "rgb24": "row-major interleaved R,G,B; byte size w*h*3",
            "rgba32": "row-major interleaved straight R,G,B,A; byte size w*h*4; present only when has_alpha",
            "i420": "Y (w*h) then U (cw*ch) then V (cw*ch); byte size w*h+2*cw*ch",
            "nv12": "Y (w*h) then interleaved U,V (cw*ch pairs); byte size w*h+2*cw*ch; logically equal to i420",
        },
        "conversions": {"rgb24": CONV_RGB24, "rgba32": CONV_RGBA32, "i420": CONV_I420, "nv12": CONV_NV12},
        "flatten_bg_rgb": list(FLATTEN_BG),
        "fonts": fonts,
        "excluded_and_negative_findings": excluded,
        "items": entries,
    }
    (DATA / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"[build] wrote manifest.json with {len(entries)} items; dataset.tsv rows={len(lines)-1}")


if __name__ == "__main__":
    main()