#!/usr/bin/env python3
"""Round-8 controlled UI effect-toggle renderer (synthetic, deterministic).

Full factorial: 3 layouts (A settings, B chat feed, C dashboard) x 3 glyph AA modes
(bin, gray, ss4) x blur (0, 0.8 px) x shadow (0, 1) x backdrop (flat, acrylic) = 72 items.
Every factor toggles only its own effect; layout/content/positions/palette are fixed.
Fonts are Windows system fonts (Segoe UI, Segoe UI Semibold/Bold, Consolas,
Microsoft YaHei, Segoe MDL2 Assets). No external assets, no randomness.

Outputs (all inside the git-ignored bin/qoi-next-research/data/round8/ui_control/):
  png/uicNNN.png, raw/uicNNN_rgb24.raw, raw/uicNNN_i420.raw, manifest.csv

I420 conversion is the project convention copied from
research/qoi-next/realset/build_dataset.py (BT.601 limited range, 2x2 box chroma).
"""
from __future__ import annotations

import argparse, csv, hashlib, os, sys, time
from datetime import datetime, timezone
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = ROOT / 'bin/qoi-next-research/data/round8/ui_control'
RAW = OUT / 'raw'
PNG = OUT / 'png'

W, H = 1280, 800
WX0, WY0, WX1, WY1 = 24, 20, 1256, 780
WW, WH = WX1 - WX0, WY1 - WY0

FONT_DIR = Path('C:/Windows/Fonts')
FONT_FILES = {
    'ui': FONT_DIR / 'segoeui.ttf',
    'sb': FONT_DIR / 'seguisb.ttf',
    'bold': FONT_DIR / 'segoeuib.ttf',
    'mono': FONT_DIR / 'consola.ttf',
    'icon': FONT_DIR / 'segmdl2.ttf',
    'cjk': FONT_DIR / 'msyh.ttc',
    'cjkb': FONT_DIR / 'msyhbd.ttc',
}

INK = (27, 32, 40); INK2 = (84, 94, 109); INK3 = (124, 134, 150)
ACCENT = (31, 111, 235); ON_ACCENT = (255, 255, 255); ACCENT_SOFT = (228, 238, 255)
GREEN = (20, 128, 78); GREEN_SOFT = (226, 246, 235)
AMBER = (150, 93, 9); AMBER_SOFT = (253, 241, 216)
RED = (180, 42, 42); RED_SOFT = (252, 230, 230)
PURPLE = (105, 72, 196); PURPLE_SOFT = (238, 233, 252)
TEAL = (9, 122, 131)
WHITE = (255, 255, 255)
ON_DARK = (205, 212, 223)
TXT = {
    'ink': INK, 'ink2': INK2, 'ink3': INK3, 'accent': ACCENT, 'onaccent': ON_ACCENT,
    'green': GREEN, 'amber': AMBER, 'red': RED, 'purple': PURPLE, 'teal': TEAL,
    'white': WHITE, 'ondark': ON_DARK,
}

SHADOW_RGB = (15, 23, 42)
BLUR_RADIUS = 0.8

FONT_CACHE = {}


def get_font(key: str, size: int):
    k = (key, int(size))
    f = FONT_CACHE.get(k)
    if f is None:
        f = ImageFont.truetype(str(FONT_FILES[key]), int(size))
        FONT_CACHE[k] = f
    return f


def rrect_mask(w: int, h: int, r: int, ss: int = 4) -> Image.Image:
    """Anti-aliased rounded-rect coverage mask (L), 4x supersampled then box-filtered."""
    if r <= 0:
        return Image.new('L', (w, h), 255)
    big = Image.new('L', (w * ss, h * ss), 0)
    ImageDraw.Draw(big).rounded_rectangle([0, 0, w * ss - 1, h * ss - 1], radius=r * ss, fill=255)
    return big.resize((w, h), Image.Resampling.BOX)


def ellipse_mask(w: int, h: int, ss: int = 4) -> Image.Image:
    big = Image.new('L', (w * ss, h * ss), 0)
    ImageDraw.Draw(big).ellipse([0, 0, w * ss - 1, h * ss - 1], fill=255)
    return big.resize((w, h), Image.Resampling.BOX)


def full_mask(small: Image.Image, x: int, y: int) -> Image.Image:
    m = Image.new('L', (W, H), 0)
    m.paste(small, (x, y))
    return m


def wallpaper_array() -> np.ndarray:
    """Deterministic procedural soft mesh-gradient backdrop (no RNG, no external asset)."""
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float64)
    r = 231.0 + 13.0 * np.sin(2 * np.pi * (xx / 173.0 + yy / 257.0)) + 5.0 * np.sin(2 * np.pi * (xx / 89.0 - yy / 151.0) + 1.3)
    g = 232.0 + 12.0 * np.sin(2 * np.pi * (xx / 211.0 - yy / 167.0) + 1.7) + 5.0 * np.sin(2 * np.pi * (xx / 97.0 + yy / 131.0) + 0.4)
    b = 238.0 + 11.0 * np.sin(2 * np.pi * (xx / 157.0 + yy / 193.0) + 2.6) + 5.0 * np.sin(2 * np.pi * (xx / 83.0 + yy / 109.0) + 2.1)
    arr = np.stack([r, g, b], axis=-1)
    return np.clip(np.round(arr), 0, 255).astype(np.uint8)


class Painter:
    def __init__(self, backdrop: str, shadow: int, aa: str):
        self.backdrop = backdrop
        self.shadow = bool(shadow)
        self.aa = aa
        self.sa = 1.0 if backdrop == 'flat' else 0.70
        if backdrop == 'flat':
            self.im = Image.new('RGB', (W, H), (221, 227, 236))
        else:
            self.im = Image.fromarray(wallpaper_array(), 'RGB')
        self.win_mask = full_mask(rrect_mask(WW, WH, 16), WX0, WY0)
        self.texts = []
        if self.shadow:
            sm = Image.new('L', (W, H), 0)
            sm.paste(rrect_mask(WW, WH, 16), (WX0, WY0 + 6))
            sm = sm.filter(ImageFilter.GaussianBlur(14))
            sm = sm.point(lambda v: int(round(v * 0.20)))
            self.im.paste(SHADOW_RGB, (0, 0), sm)
        # window surface
        if backdrop == 'flat':
            self.rrect(WX0, WY0, WW, WH, 16, (246, 248, 251))
        else:
            self.rrect(WX0, WY0, WW, WH, 16, WHITE, 0.76)

    def _paint(self, mask: Image.Image, x: int, y: int, color, alpha: float = 1.0, clip: bool = True):
        m = mask
        if clip:
            cm = self.win_mask.crop((x, y, x + mask.width, y + mask.height))
            m = ImageChops.multiply(m, cm)
        if alpha < 1.0:
            m = m.point(lambda v: int(round(v * alpha)))
        self.im.paste(tuple(color), (x, y), m)

    def rrect(self, x: int, y: int, w: int, h: int, r: int, color, alpha: float = 1.0, clip: bool = True):
        self._paint(rrect_mask(w, h, r), x, y, color, alpha, clip)

    def rect(self, x: int, y: int, w: int, h: int, color, alpha: float = 1.0, clip: bool = True):
        self.rrect(x, y, w, h, 0, color, alpha, clip)

    def circle(self, cx: float, cy: float, rad: float, color, alpha: float = 1.0, clip: bool = True):
        d = int(round(2 * rad))
        self._paint(ellipse_mask(d, d), int(round(cx - rad)), int(round(cy - rad)), color, alpha, clip)

    def shadow_for(self, x: int, y: int, w: int, h: int, r: int, dy: int = 4, blur: int = 10, opacity: float = 0.16):
        if not self.shadow:
            return
        full = Image.new('L', (W, H), 0)
        full.paste(rrect_mask(w, h, r), (x, y + dy))
        full = full.filter(ImageFilter.GaussianBlur(blur))
        full = ImageChops.multiply(full, self.win_mask)
        full = full.point(lambda v: int(round(v * opacity)))
        self.im.paste(SHADOW_RGB, (0, 0), full)

    def card(self, x: int, y: int, w: int, h: int, r: int = 12, color=WHITE, alpha: float = 1.0):
        self.shadow_for(x, y, w, h, r)
        self.rrect(x, y, w, h, r, color, alpha)

    def text(self, color: str, s: str, font: str, size: int, x: float, y: float):
        self.texts.append((color, s, font, int(size), float(x), float(y)))

    def text_right(self, color: str, s: str, font: str, size: int, right: float, y: float):
        self.text(color, s, font, size, right - get_font(font, size).getlength(s), y)

    def text_center(self, color: str, s: str, font: str, size: int, cx: float, y: float):
        self.text(color, s, font, size, cx - get_font(font, size).getlength(s) / 2.0, y)

    def paint_text(self):
        bycolor = {}
        for color, s, font, size, x, y in self.texts:
            bycolor.setdefault(color, []).append((s, font, size, x, y))
        for color, items in bycolor.items():
            if self.aa == 'ss4':
                big = Image.new('L', (W * 4, H * 4), 0)
                d = ImageDraw.Draw(big)
                for s, font, size, x, y in items:
                    d.text((x * 4, y * 4), s, font=get_font(font, size * 4), fill=255)
                m = big.resize((W, H), Image.Resampling.BOX)
                del big
            else:
                m = Image.new('L', (W, H), 0)
                d = ImageDraw.Draw(m)
                for s, font, size, x, y in items:
                    d.text((x, y), s, font=get_font(font, size), fill=255)
                if self.aa == 'bin':
                    m = m.point(lambda v: 255 if v >= 128 else 0)
            layer = Image.new('RGB', (W, H), TXT[color])
            self.im = Image.composite(layer, self.im, m)


# ---------------------------------------------------------------------------
# Layout A: settings window (English, Segoe UI + Segoe MDL2 icon glyphs)
# ---------------------------------------------------------------------------
def layout_a(p: Painter):
    sa = p.sa
    if p.backdrop == 'flat':
        p.rect(24, 20, 272, 760, (233, 238, 245))
    else:
        p.rect(24, 20, 272, 760, WHITE, 0.30)
    p.text('accent', '\ue713', 'icon', 24, 48, 46)
    p.text('ink', 'QOI Control', 'sb', 19, 86, 48)
    nav = [('\ue80f', 'Home'), ('\ue713', 'Display & sound'), ('\ue77b', 'Accounts'),
           ('\ue72e', 'Privacy'), ('\ue8f1', 'Apps'), ('\ue72c', 'Updates'), ('\ue946', 'About')]
    for i, (ic, label) in enumerate(nav):
        y = 114 + i * 44
        if i == 1:
            p.rrect(40, y - 6, 240, 38, 8, ACCENT_SOFT)
            col = 'accent'
        else:
            col = 'ink2'
        p.text(col, ic, 'icon', 18, 56, y)
        p.text(col, label, 'ui', 14, 88, y - 1)
    p.text('ink3', 'Version 8.0.121', 'ui', 12, 48, 736)

    p.text('ink', 'Display & sound', 'bold', 26, 332, 46)
    p.text('ink2', 'Adjust scale, brightness, and color profile for this display', 'ui', 14, 332, 90)
    p.rrect(948, 50, 284, 36, 18, WHITE, sa)
    p.text('ink3', '\ue721', 'icon', 15, 964, 58)
    p.text('ink3', 'Search settings', 'ui', 13, 992, 58)

    # card 1: display scale + brightness
    p.card(332, 130, 540, 196, 12, WHITE, sa)
    p.text('ink', 'Display scale', 'sb', 15, 356, 148)
    p.text('ink2', 'Choose how large text and apps appear', 'ui', 13, 356, 172)
    p.rrect(650, 146, 198, 34, 17, (237, 241, 247))
    p.rrect(717, 148, 64, 30, 15, ACCENT)
    for cx, lab, col in ((683, '100%', 'ink2'), (749, '125%', 'onaccent'), (815, '150%', 'ink2')):
        p.text_center(col, lab, 'ui', 12, cx, 154)
    p.rect(356, 202, 492, 1, (228, 233, 241))
    p.text('ink', 'Brightness', 'sb', 15, 356, 216)
    p.text('ink2', 'Adjust the brightness of the built-in display', 'ui', 13, 356, 240)
    p.text_right('ink2', '65%', 'sb', 13, 820, 219)
    p.rrect(356, 280, 464, 6, 3, (221, 228, 238))
    p.rrect(356, 280, 302, 6, 3, ACCENT)
    p.circle(658, 283, 10, ACCENT)
    p.circle(658, 283, 7, WHITE)

    # card 2: appearance
    p.card(332, 340, 540, 190, 12, WHITE, sa)
    p.text('ink', 'Appearance', 'sb', 15, 356, 356)
    p.text('ink2', 'Choose a theme for apps and the system', 'ui', 13, 356, 380)
    tiles = [
        (356, (242, 245, 249), 'ink', 'Light', True, None),
        (520, (32, 37, 46), 'ondark', 'Dark', False, None),
        (684, (232, 238, 246), 'ink', 'Auto', False, (32, 37, 46)),
    ]
    for tx, fill, tcol, lab, sel, extra in tiles:
        if sel:
            p.rrect(tx, 408, 148, 96, 10, ACCENT)
            p.rrect(tx + 2, 410, 144, 92, 9, (242, 245, 249))
        else:
            p.rrect(tx, 408, 148, 96, 10, fill)
        p.text(tcol, 'Aa', 'bold', 22, tx + 16, 420)
        if extra is not None:
            p.rrect(tx + 92, 418, 40, 42, 8, extra)
        p.text('accent' if sel else ('ondark' if tcol == 'ondark' else 'ink2'), lab, 'ui', 12, tx + 16, 474)

    # card 3: related settings
    p.card(332, 544, 540, 204, 12, WHITE, sa)
    p.text('ink', 'Related settings', 'sb', 15, 356, 560)
    rows = [('Color profile', 'sRGB IEC61966-2.1'),
            ('HDR', 'Not supported on this display'),
            ('Advanced display', '1280 × 800, 60 Hz')]
    for i, (t1, t2) in enumerate(rows):
        yy = 594 + i * 46
        p.text('ink', t1, 'ui', 14, 356, yy)
        p.text('ink3', t2, 'ui', 12, 356, yy + 21)
        p.text('ink3', '\ue76c', 'icon', 14, 820, yy + 2)
        if i < 2:
            p.rect(356, yy + 41, 492, 1, (228, 233, 241))

    # R1: preview
    p.card(896, 130, 348, 258, 12, WHITE, sa)
    p.text('ink', 'Preview', 'sb', 15, 920, 148)
    p.rrect(920, 182, 300, 150, 8, (238, 242, 248))
    p.text('ink', 'Aa', 'bold', 30, 940, 194)
    p.text('ink', 'The quick brown fox', 'ui', 15, 940, 244)
    p.text('ink2', 'jumps over the lazy dog.', 'ui', 13, 940, 268)
    p.rrect(940, 294, 84, 28, 14, ACCENT)
    p.text_center('onaccent', 'Apply', 'ui', 12, 982, 300)
    p.text('ink3', 'Same layout at 100%, 125% and 150%.', 'ui', 12, 920, 348)

    # R2: system info
    p.card(896, 400, 348, 348, 12, WHITE, sa)
    p.text('ink', 'System', 'sb', 15, 920, 416)
    sysrows = [('Resolution', '1280 × 800'), ('Refresh rate', '60 Hz'), ('Scale', '125%'),
               ('Color depth', '32-bit'), ('Graphics', 'Intel UHD 630'), ('Driver', '31.0.101.2111')]
    for i, (k, v) in enumerate(sysrows):
        yy = 454 + i * 46
        p.text('ink2', k, 'ui', 13, 920, yy)
        p.text_right('ink', v, 'sb', 13, 1220, yy)
        if i < len(sysrows) - 1:
            p.rect(920, yy + 32, 300, 1, (230, 235, 242))


# ---------------------------------------------------------------------------
# Layout B: chat / card feed (English)
# ---------------------------------------------------------------------------
def layout_b(p: Painter):
    sa = p.sa
    p.rect(24, 20, 1232, 74, WHITE, sa)
    p.rect(24, 94, 1232, 1, (228, 233, 241))
    p.circle(70, 57, 18, ACCENT)
    p.text('onaccent', '\ue8bd', 'icon', 20, 57, 45)
    p.text('ink', 'Design review', 'sb', 18, 102, 34)
    p.text('ink2', '12 members · 4 online', 'ui', 12, 102, 60)
    p.rrect(800, 40, 240, 36, 18, (240, 243, 248))
    p.text('ink3', '\ue721', 'icon', 15, 816, 48)
    p.text('ink3', 'Search messages', 'ui', 13, 844, 48)
    p.text('ink2', '\ue715', 'icon', 19, 1074, 44)
    p.text('ink2', '\ue716', 'icon', 19, 1118, 44)
    p.text('ink2', '\ue712', 'icon', 19, 1162, 44)
    p.circle(1220, 58, 18, PURPLE)
    p.text_center('onaccent', 'ML', 'sb', 11, 1220, 51)

    p.card(892, 112, 348, 436, 12, WHITE, sa)
    p.text('ink', 'Members', 'sb', 16, 916, 130)
    p.text_right('ink3', '12', 'ui', 12, 1220, 132)
    members = [('Maya Lin', 'Owner', PURPLE, True), ('Jonas Keller', 'Designer', TEAL, True),
               ('Rita Santos', 'Engineer', AMBER, False), ('Theo Wu', 'Product', ACCENT, True),
               ('Aiko Tanaka', 'Designer', GREEN, False), ('Samir Patel', 'Engineer', RED, True),
               ('Elena Rossi', 'Research', PURPLE, False), ('Noah Kim', 'Intern', TEAL, False)]
    for i, (nm, role, col, online) in enumerate(members):
        yy = 176 + i * 44
        p.circle(938, yy + 12, 14, col)
        a, b = nm.split()
        p.text_center('onaccent', a[0] + b[0], 'sb', 10, 938, yy + 6)
        p.text('ink', nm, 'ui', 13, 964, yy - 1)
        p.text('ink3', role, 'ui', 12, 964, yy + 18)
        p.circle(1220, yy + 12, 4, GREEN if online else (193, 201, 212))

    p.card(892, 564, 348, 144, 12, WHITE, sa)
    p.text('ink', 'Shared files', 'sb', 15, 916, 580)
    for i, (fn, sz) in enumerate([('display-spec.pdf', '412 KB'), ('theme-tokens.json', '18 KB'), ('palette.png', '6 KB')]):
        yy = 610 + i * 28
        p.text('ink2', '\ue8a5', 'icon', 14, 916, yy)
        p.text('ink', fn, 'ui', 13, 944, yy)
        p.text_right('ink3', sz, 'ui', 11, 1220, yy + 2)

    feed = [
        ('ML', PURPLE, 'Maya Lin', '09:24',
         ['Updated the display controls — the new scale selector keeps the same',
          'footprint at 100%, 125% and 150%.'], None),
        ('JK', TEAL, 'Jonas Keller', '09:31',
         ['The blur pass is only 0.8 px, but it turns hard glyph edges into a',
          'long tail of tiny deltas.'], 'QOI_OP_RUN  ->  1 byte / up to 62 pixels'),
        ('RS', AMBER, 'Rita Santos', '09:47',
         ['I pinned the palette card: four accent colours, one neutral text',
          'ramp. No images, no gradients.'], None),
        ('TW', ACCENT, 'Theo Wu', '10:02',
         ["Let's test shadows separately from blur — they change different",
          'parts of the frame.'], None),
    ]
    for i, (ini, col, nm, tm, body, codex) in enumerate(feed):
        cy = 112 + i * 152
        p.card(44, cy, 824, 140, 12, WHITE, sa)
        p.circle(80, cy + 28, 20, col)
        p.text_center('onaccent', ini, 'sb', 13, 80, cy + 20)
        p.text('ink', nm, 'sb', 15, 116, cy + 10)
        nx = 116 + get_font('sb', 15).getlength(nm) + 12
        p.text('ink3', tm, 'ui', 12, nx, cy + 12)
        p.text('ink', body[0], 'ui', 14, 116, cy + 38)
        p.text('ink', body[1], 'ui', 14, 116, cy + 62)
        if codex is not None:
            p.rrect(116, cy + 94, 440, 30, 8, (240, 243, 248))
            p.text('ink', codex, 'mono', 12, 128, cy + 100)
        else:
            p.rrect(116, cy + 94, 76, 26, 13, (240, 243, 248))
            p.text_center('ink2', 'Like', 'ui', 12, 154, cy + 99)
            p.rrect(200, cy + 94, 64, 26, 13, (240, 243, 248))
            p.text_center('ink2', 'Reply', 'ui', 12, 232, cy + 99)

    p.rrect(44, 720, 824, 40, 20, WHITE, sa)
    p.text('ink3', 'Message #design-review', 'ui', 13, 68, 732)
    p.circle(838, 740, 14, ACCENT)
    p.text('onaccent', '\ue710', 'icon', 17, 826, 729)


# ---------------------------------------------------------------------------
# Layout C: dashboard (Chinese labels via Microsoft YaHei, Latin via Segoe UI)
# ---------------------------------------------------------------------------
def layout_c(p: Painter):
    sa = p.sa
    p.text('ink', '系统监控', 'cjkb', 24, 48, 36)
    p.text('ink2', '实时概览 · 最近更新 10:02', 'cjk', 13, 216, 48)
    p.rrect(828, 40, 224, 36, 18, (233, 238, 245))
    p.rrect(895, 43, 86, 30, 15, ACCENT)
    p.text_center('ink2', '1 小时', 'cjk', 12, 862, 50)
    p.text_center('onaccent', '24 小时', 'cjk', 12, 938, 50)
    p.text_center('ink2', '7 天', 'cjk', 12, 1010, 50)
    p.text('ink2', '\ue72c', 'icon', 20, 1112, 44)
    p.text('ink2', '\ue713', 'icon', 20, 1160, 44)
    p.circle(1228, 58, 16, ACCENT)
    p.text_center('onaccent', 'Q', 'sb', 13, 1228, 50)

    stats = [
        (48, 'CPU 使用率', '23.4%', '+2.1% 较上小时', 'green', ACCENT_SOFT, 'accent', '\ue9d2'),
        (350, '内存占用', '6.8 GB', '+0.3 GB 较上小时', 'amber', GREEN_SOFT, 'green', '\ue8f1'),
        (652, '网络吞吐', '142 Mbps', '-18 Mbps 较上小时', 'green', AMBER_SOFT, 'amber', '\ue72c'),
        (954, '活跃会话', '1,284', '+96 较上小时', 'green', PURPLE_SOFT, 'purple', '\ue716'),
    ]
    for x, lab, val, delta, dcol, soft, icol, ic in stats:
        p.card(x, 100, 286, 136, 12, WHITE, sa)
        p.text('ink2', lab, 'cjk', 13, x + 20, 114)
        p.text('ink', val, 'sb', 32, x + 20, 136)
        p.text(dcol, delta, 'cjk', 12, x + 20, 194)
        p.rrect(x + 236, 114, 32, 32, 10, soft)
        p.text(icol, ic, 'icon', 18, x + 243, 121)

    p.card(48, 252, 812, 308, 12, WHITE, sa)
    p.text('ink', '网络吞吐（近 24 小时）', 'cjk', 15, 72, 268)
    p.circle(602, 282, 4, ACCENT)
    p.text('ink2', '吞吐量', 'cjk', 12, 614, 272)
    p.circle(692, 282, 4, AMBER)
    p.text('ink2', '峰值', 'cjk', 12, 704, 272)
    for yy, lab in ((336, '300'), (388, '225'), (440, '150'), (492, '75'), (536, '0')):
        p.rect(96, yy, 736, 1, (232, 237, 243))
        p.text_right('ink3', lab, 'ui', 11, 86, yy - 7)
    heights = [96, 120, 110, 142, 160, 138, 176, 204, 188, 172, 214, 232,
               206, 186, 224, 246, 210, 192, 228, 252, 238, 262, 236, 218]
    for i, hv in enumerate(heights):
        bx = 104 + i * 30
        hpix = int(round(hv * 0.84))
        col = 'amber' if i in (19, 21) else 'accent'
        p.rrect(bx, 536 - hpix, 18, hpix, 2, TXT[col])
    p.rect(96, 536, 736, 1, (200, 208, 220))

    p.card(876, 252, 364, 308, 12, WHITE, sa)
    p.text('ink', '服务状态', 'cjk', 15, 900, 268)
    p.text_right('ink3', '6 项', 'cjk', 12, 1216, 270)
    services = [('认证服务', '正常', 'green', GREEN_SOFT), ('消息队列', '正常', 'green', GREEN_SOFT),
                ('对象存储', '延迟', 'amber', AMBER_SOFT), ('搜索索引', '正常', 'green', GREEN_SOFT),
                ('账单服务', '正常', 'green', GREEN_SOFT), ('推送网关', '离线', 'red', RED_SOFT)]
    for i, (nm, st, col, soft) in enumerate(services):
        yy = 312 + i * 38
        p.circle(908, yy + 12, 4, TXT[col])
        p.text('ink', nm, 'cjk', 13, 922, yy)
        p.rrect(1128, yy, 88, 25, 12, soft)
        p.text_center(col, st, 'cjk', 12, 1172, yy + 3)

    p.card(48, 576, 1192, 180, 12, WHITE, sa)
    p.text('ink', '最近事件', 'cjk', 15, 72, 592)
    p.text_right('accent', '查看全部', 'cjk', 12, 1216, 594)
    p.rect(72, 624, 1144, 1, (232, 237, 243))
    p.text('ink3', '时间', 'cjk', 12, 72, 632)
    p.text('ink3', '服务', 'cjk', 12, 200, 632)
    p.text('ink3', '事件', 'cjk', 12, 380, 632)
    p.text('ink3', '状态', 'cjk', 12, 1128, 632)
    events = [('10:02:18', '认证服务', '令牌刷新完成', '正常', 'green', GREEN_SOFT),
              ('10:01:44', '对象存储', '分片上传重试', '重试', 'amber', AMBER_SOFT),
              ('10:00:57', '推送网关', '连接超时', '失败', 'red', RED_SOFT)]
    for i, (tm, svc, ev, st, col, soft) in enumerate(events):
        yy = 664 + i * 30
        p.text('ink2', tm, 'ui', 13, 72, yy)
        p.text('ink', svc, 'cjk', 13, 200, yy)
        p.text('ink2', ev, 'cjk', 13, 380, yy)
        p.rrect(1128, yy - 2, 72, 24, 12, soft)
        p.text_center(col, st, 'cjk', 12, 1164, yy + 1)


LAYOUTS = {'A': layout_a, 'B': layout_b, 'C': layout_c}
LAYOUT_NAMES = {'A': 'settings', 'B': 'chat_feed', 'C': 'dashboard'}
AAS = ['bin', 'gray', 'ss4']
BLURS = [0, 1]
SHADOWS = [0, 1]
BACKDROPS = ['flat', 'acrylic']


def i420_from_rgb(rgb: np.ndarray):
    # Copied from research/qoi-next/realset/build_dataset.py (BT.601 limited-range
    # integer approximation; 2x2 box-averaged chroma; layout Y | U | V).
    h, w = rgb.shape[:2]
    R = rgb[..., 0].astype(np.int32); G = rgb[..., 1].astype(np.int32); B = rgb[..., 2].astype(np.int32)
    Y = ((((66 * R + 129 * G + 25 * B + 128) >> 8) + 16).clip(0, 255)).astype(np.uint8)
    U = ((((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128).clip(0, 255)).astype(np.uint8)
    V = ((((112 * R - 94 * G - 18 * B + 128) >> 8) + 128).clip(0, 255)).astype(np.uint8)
    cw, ch = (w + 1) // 2, (h + 1) // 2
    if w & 1:
        U = np.pad(U, ((0, 0), (0, 1)), mode='edge'); V = np.pad(V, ((0, 0), (0, 1)), mode='edge')
    if h & 1:
        U = np.pad(U, ((0, 1), (0, 0)), mode='edge'); V = np.pad(V, ((0, 1), (0, 0)), mode='edge')
    Uc = (((U.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2)).astype(np.uint8)
    Vc = (((V.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2)).astype(np.uint8)
    return Y.tobytes() + Uc.tobytes() + Vc.tobytes()


def sha256_bytes(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def matrix():
    items = []
    idx = 0
    for lay in ('A', 'B', 'C'):
        for aa in AAS:
            for blur in BLURS:
                for shadow in SHADOWS:
                    for backdrop in BACKDROPS:
                        items.append(dict(id=f'uic{idx:03d}', layout=lay, aa=aa, blur=blur, shadow=shadow, backdrop=backdrop))
                        idx += 1
    return items


def render(item, save=True):
    aa = item['aa']
    blur = item['blur']
    shadow = item['shadow']
    backdrop = item['backdrop']
    p = Painter(backdrop, shadow, aa)
    LAYOUTS[item['layout']](p)
    p.paint_text()
    im = p.im
    if blur:
        im = im.filter(ImageFilter.GaussianBlur(BLUR_RADIUS))
    arr = np.asarray(im, dtype=np.uint8)
    assert arr.shape == (H, W, 3)
    assert arr.shape == (H, W, 3)
    if save:
        PNG.mkdir(parents=True, exist_ok=True)
        RAW.mkdir(parents=True, exist_ok=True)
        im.save(PNG / (item['id'] + '.png'), format='PNG')
        rgb_bytes = arr.tobytes()
        i420 = i420_from_rgb(arr)
        (RAW / (item['id'] + '_rgb24.raw')).write_bytes(rgb_bytes)
        (RAW / (item['id'] + '_i420.raw')).write_bytes(i420)
        item['rgb24_bytes'] = len(rgb_bytes)
        item['i420_bytes'] = len(i420)
        item['rgb24_sha256'] = sha256_bytes(rgb_bytes)
        item['i420_sha256'] = sha256_bytes(i420)
        item['uniq_rgb'] = int(np.unique(arr.reshape(-1, 3), axis=0).shape[0])
    return arr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--only', default='', help='comma separated ids (pilot); manifest is not rewritten')
    args = ap.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    PNG.mkdir(parents=True, exist_ok=True)
    RAW.mkdir(parents=True, exist_ok=True)
    items = matrix()
    only = set(x for x in args.only.split(',') if x)
    todo = [it for it in items if not only or it['id'] in only]
    t0 = time.time()
    for i, it in enumerate(todo):
        render(it, save=True)
        if (i + 1) % 6 == 0 or i == len(todo) - 1:
            print(f"[render] {i + 1}/{len(todo)} {it['id']} {time.time() - t0:.1f}s", flush=True)
    if not only:
        cols = ['id', 'layout', 'layout_name', 'aa', 'blur_px', 'shadow', 'backdrop',
                'width', 'height', 'px', 'png', 'rgb24_raw', 'i420_raw',
                'rgb24_bytes', 'i420_bytes', 'rgb24_sha256', 'i420_sha256', 'uniq_rgb']
        with open(OUT / 'manifest.csv', 'w', newline='', encoding='utf-8') as f:
            w = csv.writer(f, lineterminator='\n')
            w.writerow(cols)
            for it in items:
                w.writerow([it['id'], it['layout'], LAYOUT_NAMES[it['layout']], it['aa'],
                            ('0' if it['blur'] == 0 else str(BLUR_RADIUS)), it['shadow'], it['backdrop'],
                            W, H, W * H, 'png/' + it['id'] + '.png',
                            'raw/' + it['id'] + '_rgb24.raw', 'raw/' + it['id'] + '_i420.raw',
                            it['rgb24_bytes'], it['i420_bytes'], it['rgb24_sha256'], it['i420_sha256'], it['uniq_rgb']])
        print('[manifest] wrote', OUT / 'manifest.csv', 'items', len(items))
    print('[render] done', len(todo), 'items in', round(time.time() - t0, 1), 's')


if __name__ == '__main__':
    main()
