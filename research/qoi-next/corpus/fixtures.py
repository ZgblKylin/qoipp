#!/usr/bin/env python3
"""Deterministic synthetic fixtures for the QOI Next round-3 corpus.

Run with the Windows CPython that has Pillow + numpy (see build_corpus.py).
All fixtures are generated from fixed constants and fixed seeds; no external
images or downloads are used. Real Windows fonts are referenced by path and
their SHA-256 values are recorded in the corpus manifest by build_corpus.py.
"""
from __future__ import annotations

import math
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

FONT_DIR = Path(r"C:\Windows\Fonts")
FONT_FILES = {
    "segoe": "segoeui.ttf",
    "segoe_bold": "segoeuib.ttf",
    "segoe_semibold": "seguisb.ttf",
    "msyh": "msyh.ttc",
    "msyh_bold": "msyhbd.ttc",
    "consola": "consola.ttf",
    "consolab": "consolab.ttf",
}


@lru_cache(maxsize=None)
def font(key: str, size: int) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(str(FONT_DIR / FONT_FILES[key]), size)


def _text(draw, xy, text, key, size, fill, anchor="la"):
    draw.text(xy, text, font=font(key, size), fill=fill, anchor=anchor)


def _hex(c: str):
    c = c.lstrip("#")
    return tuple(int(c[i:i + 2], 16) for i in (0, 2, 4))


def _gradient_rgb(w: int, h: int, top, bottom) -> Image.Image:
    top = np.array(top, dtype=np.float32)
    bottom = np.array(bottom, dtype=np.float32)
    t = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None, None]
    arr = np.round(top[None, None, :] * (1 - t) + bottom[None, None, :] * t).clip(0, 255).astype(np.uint8)
    arr = np.broadcast_to(arr, (h, w, 3)).copy()
    return Image.fromarray(arr, "RGB")


def _draw_alpha_text(canvas: Image.Image, xy, text, key, size, rgb, opacity=1.0, anchor="la"):
    """Draw antialiased text with a per-pixel alpha mask onto an RGBA canvas."""
    mask = Image.new("L", canvas.size, 0)
    ImageDraw.Draw(mask).text(xy, text, font=font(key, size), fill=255, anchor=anchor)
    if opacity < 1.0:
        arr = np.asarray(mask, dtype=np.float32) * float(opacity)
        mask = Image.fromarray(np.round(arr).clip(0, 255).astype(np.uint8), "L")
    layer = Image.new("RGBA", canvas.size, tuple(rgb) + (0,))
    layer.putalpha(mask)
    canvas.alpha_composite(layer)


def _supersample_rgb(w: int, h: int, scale: int, draw_fn) -> Image.Image:
    big = Image.new("RGB", (w * scale, h * scale), "#FFFFFF")
    draw_fn(ImageDraw.Draw(big), scale)
    return big.resize((w, h), Image.Resampling.LANCZOS)


# ---------------------------------------------------------------------------
# Opaque screen-content fixtures (RGB24)
# ---------------------------------------------------------------------------
def ui_dashboard_light() -> Image.Image:
    W, H = 1600, 900
    im = Image.new("RGB", (W, H), "#F1F5F9")
    d = ImageDraw.Draw(im)
    # sidebar
    d.rectangle([0, 0, 255, H], fill="#FFFFFF")
    d.line([(256, 0), (256, H)], fill="#E2E8F0", width=1)
    d.rounded_rectangle([24, 22, 72, 70], radius=14, fill="#2563EB")
    _text(d, (48, 46), "Q", "segoe_bold", 26, "#FFFFFF", anchor="mm")
    _text(d, (86, 22), "QOI Next", "segoe_bold", 21, "#0F172A")
    _text(d, (86, 50), "Control Center", "segoe", 12, "#64748B")
    nav = ["总览", "订单", "客户", "商品", "报表", "设置"]
    for i, label in enumerate(nav):
        y = 112 + i * 56
        active = i == 0
        if active:
            d.rounded_rectangle([16, y, 240, y + 44], radius=10, fill="#EFF6FF")
            d.rectangle([16, y + 8, 20, y + 36], fill="#2563EB")
        d.rounded_rectangle([32, y + 12, 52, y + 32], radius=5,
                            fill="#2563EB" if active else "#94A3B8")
        _text(d, (64, y + 10), label, "msyh", 16, "#2563EB" if active else "#475569")
    # sidebar storage card
    d.rounded_rectangle([16, 752, 240, 868], radius=14, fill="#0F172A")
    _text(d, (32, 766), "存储空间", "msyh", 13, "#CBD5E1")
    _text(d, (32, 786), "68%", "segoe_bold", 26, "#FFFFFF")
    d.rounded_rectangle([32, 830, 224, 840], radius=5, fill="#334155")
    d.rounded_rectangle([32, 830, 32 + int(192 * 0.68), 840], radius=5, fill="#22C55E")
    _text(d, (32, 846), "6.8 / 10 GB", "segoe", 11, "#94A3B8")
    # header
    d.rectangle([257, 0, W, 72], fill="#FFFFFF")
    d.line([(257, 72), (W, 72)], fill="#E2E8F0", width=1)
    _text(d, (288, 12), "运营总览 Dashboard", "msyh_bold", 24, "#0F172A")
    _text(d, (288, 46), "2026-12-25 · 实时数据 · Asia/Shanghai", "msyh", 12, "#64748B")
    d.rounded_rectangle([930, 18, 1230, 54], radius=10, fill="#F1F5F9", outline="#E2E8F0", width=1)
    _text(d, (948, 26), "搜索订单、商品或客户…", "msyh", 14, "#94A3B8")
    d.ellipse([1460, 16, 1498, 54], fill="#DBEAFE")
    _text(d, (1479, 35), "研", "msyh_bold", 16, "#2563EB", anchor="mm")
    _text(d, (1508, 26), "研究员", "msyh", 13, "#334155")
    # KPI cards
    cards = [("总营收", "¥ 1,284,560", "+12.8%", "#2563EB", "#16A34A"),
             ("订单量", "24,891", "+6.4%", "#10B981", "#16A34A"),
             ("按时交付率", "98.6%", "+0.7 pp", "#F59E0B", "#16A34A"),
             ("活跃客户", "3,412", "-1.2%", "#EF4444", "#DC2626")]
    for i, (label, value, delta, color, dcol) in enumerate(cards):
        x = 284 + i * 326
        y = 96
        d.rounded_rectangle([x, y, x + 304, y + 132], radius=14, fill="#FFFFFF",
                            outline="#E2E8F0", width=1)
        d.rounded_rectangle([x + 20, y + 20, x + 62, y + 62], radius=10, fill=color)
        d.ellipse([x + 32, y + 32, x + 50, y + 50], fill="#FFFFFF")
        _text(d, (x + 78, y + 20), label, "msyh", 14, "#64748B")
        _text(d, (x + 20, y + 70), value, "segoe_bold", 30, "#0F172A")
        _text(d, (x + 20, y + 106), delta + "  同比上月", "msyh", 12, dcol)
    # revenue bar chart card
    cx, cy, cw, ch = 284, 252, 800, 320
    d.rounded_rectangle([cx, cy, cx + cw, cy + ch], radius=14, fill="#FFFFFF",
                        outline="#E2E8F0", width=1)
    _text(d, (cx + 22, cy + 16), "月度收入（万元）", "msyh_bold", 18, "#0F172A")
    _text(d, (cx + 22, cy + 44), "2026 年 · 全部业务线", "msyh", 12, "#64748B")
    d.rectangle([cx + 630, cy + 24, cx + 644, cy + 38], fill="#3B82F6")
    _text(d, (cx + 652, cy + 22), "实际", "msyh", 12, "#475569")
    d.rectangle([cx + 704, cy + 24, cx + 718, cy + 38], fill="#F59E0B")
    _text(d, (cx + 726, cy + 22), "目标", "msyh", 12, "#475569")
    vals = [42, 58, 51, 73, 66, 89, 78, 96, 84, 102, 91, 118]
    base_y = cy + 270
    plot_l, plot_r = cx + 56, cx + cw - 28
    step = (plot_r - plot_l) / len(vals)
    for g in range(5):
        gy = base_y - g * 50
        d.line([(plot_l, gy), (plot_r, gy)], fill="#E2E8F0", width=1)
        _text(d, (plot_l - 8, gy), str(g * 30), "segoe", 10, "#94A3B8", anchor="rm")
    for i, v in enumerate(vals):
        x0 = plot_l + i * step + 8
        x1 = plot_l + (i + 1) * step - 8
        y0 = base_y - int(v * 1.9)
        d.rectangle([x0, y0, x1, base_y], fill="#3B82F6" if i % 2 == 0 else "#60A5FA")
        _text(d, ((x0 + x1) / 2, base_y + 8), str(i + 1) + "月", "msyh", 10, "#64748B", anchor="ma")
    target = [48, 55, 60, 68, 72, 80, 86, 92, 96, 100, 104, 110]
    pts = [(plot_l + (i + 0.5) * step, base_y - int(v * 1.9)) for i, v in enumerate(target)]
    d.line(pts, fill="#F59E0B", width=3, joint="curve")
    for px, py in pts:
        d.ellipse([px - 4, py - 4, px + 4, py + 4], fill="#FFFFFF", outline="#F59E0B", width=2)
    # channel donut card
    dx, dy, dw, dh = 1104, 252, 468, 320
    d.rounded_rectangle([dx, dy, dx + dw, dy + dh], radius=14, fill="#FFFFFF",
                        outline="#E2E8F0", width=1)
    _text(d, (dx + 22, dy + 16), "渠道分布", "msyh_bold", 18, "#0F172A")
    shares = [38, 27, 19, 16]
    cols = ["#2563EB", "#22C55E", "#F59E0B", "#A855F7"]
    names = ["自然流量", "投放广告", "社交媒体", "直接访问"]
    start = -90
    box = [dx + 34, dy + 80, dx + 214, dy + 260]
    for s, c in zip(shares, cols):
        end = start + s * 3.6
        d.pieslice(box, start=start, end=end, fill=c)
        start = end
    d.ellipse([dx + 84, dy + 130, dx + 164, dy + 210], fill="#FFFFFF")
    _text(d, (dx + 124, dy + 156), "12,480", "segoe_bold", 19, "#0F172A", anchor="mm")
    _text(d, (dx + 124, dy + 182), "总访问", "msyh", 12, "#64748B", anchor="mm")
    for i, (s, c, nm) in enumerate(zip(shares, cols, names)):
        ly = dy + 84 + i * 42
        d.rounded_rectangle([dx + 240, ly + 4, dx + 252, ly + 16], radius=3, fill=c)
        _text(d, (dx + 262, ly), nm, "msyh", 13, "#334155")
        _text(d, (dx + 440, ly), str(s) + "%", "segoe_bold", 13, "#0F172A", anchor="ra")
    # table card
    tx, ty, tw, th = 284, 596, 1288, 268
    d.rounded_rectangle([tx, ty, tx + tw, ty + th], radius=14, fill="#FFFFFF",
                        outline="#E2E8F0", width=1)
    _text(d, (tx + 22, ty + 14), "最近订单", "msyh_bold", 18, "#0F172A")
    _text(d, (tx + tw - 22, ty + 18), "查看全部 →", "msyh", 13, "#2563EB", anchor="ra")
    cols_x = [tx + 22, tx + 188, tx + 430, tx + 780, tx + 930, tx + 1090]
    heads = ["订单号", "客户", "商品", "金额", "状态", "时间"]
    d.rounded_rectangle([tx + 8, ty + 54, tx + tw - 8, ty + 90], radius=8, fill="#F8FAFC")
    for x, hd in zip(cols_x, heads):
        _text(d, (x, ty + 63), hd, "msyh", 12, "#64748B")
    rows = [("QN-20261225-001", "星河科技", "企业版授权 × 20", "¥ 38,600", "已支付", "01:42"),
            ("QN-20261225-002", "云杉设计", "专业版授权 × 5", "¥ 4,995", "处理中", "01:31"),
            ("QN-20261225-003", "远山制造", "硬件加速卡 × 2", "¥ 12,800", "已发货", "01:18"),
            ("QN-20261225-004", "青禾教育", "教育版授权 × 50", "¥ 24,500", "已支付", "00:57"),
            ("QN-20261225-005", "北辰传媒", "专业版授权 × 12", "¥ 11,988", "待付款", "00:36")]
    stat_col = {"已支付": ("#DCFCE7", "#166534"), "处理中": ("#FEF3C7", "#92400E"),
                "已发货": ("#DBEAFE", "#1E40AF"), "待付款": ("#FEE2E2", "#991B1B")}
    for r, row in enumerate(rows):
        ry = ty + 98 + r * 32
        if r % 2 == 1:
            d.rectangle([tx + 8, ry - 2, tx + tw - 8, ry + 28], fill="#F8FAFC")
        for x, val in zip(cols_x, row[:4]):
            _text(d, (x, ry + 4), val, "msyh" if any(ord(ch) > 127 for ch in val) else "segoe", 12, "#1E293B")
        bg, fg = stat_col[row[4]]
        d.rounded_rectangle([cols_x[4], ry + 1, cols_x[4] + 64, ry + 25], radius=12, fill=bg)
        _text(d, (cols_x[4] + 32, ry + 13), row[4], "msyh", 11, fg, anchor="mm")
        _text(d, (cols_x[5], ry + 4), row[5], "segoe", 12, "#64748B")
    return im


def ui_dashboard_dark() -> Image.Image:
    W, H = 1600, 900
    im = Image.new("RGB", (W, H), "#0B1220")
    d = ImageDraw.Draw(im)
    # side rail
    d.rectangle([0, 0, 231, H], fill="#0F172A")
    d.line([(232, 0), (232, H)], fill="#1E293B", width=1)
    d.rounded_rectangle([22, 22, 60, 60], radius=12, fill="#22D3EE")
    _text(d, (41, 41), "C", "segoe_bold", 22, "#0B1220", anchor="mm")
    _text(d, (74, 24), "Cluster", "segoe_bold", 19, "#E2E8F0")
    _text(d, (74, 48), "Monitor", "segoe", 12, "#64748B")
    nav = ["实时监控", "服务状态", "告警中心", "容量规划", "日志", "设置"]
    for i, label in enumerate(nav):
        y = 104 + i * 52
        active = i == 0
        if active:
            d.rounded_rectangle([12, y, 220, y + 42], radius=10, fill="#1E293B")
            d.rectangle([12, y + 8, 16, y + 34], fill="#22D3EE")
        _text(d, (38, y + 10), label, "msyh", 15, "#22D3EE" if active else "#94A3B8")
    # header
    _text(d, (264, 20), "集群监控 · Cluster Overview", "msyh_bold", 24, "#E2E8F0")
    _text(d, (264, 54), "prod-ap-east · 12 nodes · 2026-12-25 01:57 UTC+8", "segoe", 12, "#64748B")
    d.rounded_rectangle([1392, 22, 1520, 58], radius=16, fill="#052E16", outline="#166534", width=1)
    d.ellipse([1408, 34, 1420, 46], fill="#22C55E")
    _text(d, (1428, 29), "运行中", "msyh", 13, "#86EFAC")
    d.rounded_rectangle([1534, 22, 1576, 58], radius=10, fill="#1E293B")
    _text(d, (1555, 40), "…", "segoe_bold", 20, "#E2E8F0", anchor="mm")
    # three stat cards with sparklines
    stats = [("CPU 利用率", "72.4%", "#22D3EE", "较昨日 +4.1%", [40, 46, 43, 55, 52, 64, 60, 68, 66, 74, 70, 72]),
             ("内存使用", "41.2 / 64 GB", "#A78BFA", "较昨日 +0.8 GB", [30, 34, 32, 38, 40, 39, 44, 46, 45, 49, 52, 53]),
             ("请求速率", "18.6k req/s", "#34D399", "峰值 24.1k", [22, 26, 24, 30, 29, 34, 31, 38, 36, 42, 40, 46])]
    for i, (label, value, color, sub, series) in enumerate(stats):
        x = 260 + i * 436
        y = 86
        d.rounded_rectangle([x, y, x + 412, y + 148], radius=14, fill="#111C2E",
                            outline="#1E293B", width=1)
        _text(d, (x + 22, y + 16), label, "msyh", 13, "#94A3B8")
        _text(d, (x + 22, y + 40), value, "segoe_bold", 30, "#F1F5F9")
        _text(d, (x + 22, y + 96), sub, "msyh", 12, color)
        pts = [(x + 230 + j * 15, y + 120 - int(v * 1.5)) for j, v in enumerate(series)]
        d.line(pts, fill=color, width=3, joint="curve")
        for px, py in pts:
            d.ellipse([px - 2, py - 2, px + 2, py + 2], fill=color)
    # services table
    tx, ty, tw, th = 260, 258, 856, 380
    d.rounded_rectangle([tx, ty, tx + tw, ty + th], radius=14, fill="#111C2E",
                        outline="#1E293B", width=1)
    _text(d, (tx + 22, ty + 14), "服务实例", "msyh_bold", 18, "#E2E8F0")
    _text(d, (tx + tw - 22, ty + 18), "实时刷新 · 5s", "msyh", 12, "#64748B", anchor="ra")
    cx = [tx + 22, tx + 190, tx + 330, tx + 430, tx + 570, tx + 690, tx + 800]
    hd = ["实例", "区域", "版本", "CPU", "内存", "延迟", "状态"]
    d.rounded_rectangle([tx + 8, ty + 50, tx + tw - 8, ty + 86], radius=8, fill="#0B1626")
    for x, hh in zip(cx, hd):
        _text(d, (x, ty + 60), hh, "msyh", 12, "#64748B")
    rows = [("api-gateway-01", "ap-east-1a", "v2.14.3", 0.72, 0.61, "8.4 ms", "健康", "#22C55E"),
            ("api-gateway-02", "ap-east-1b", "v2.14.3", 0.68, 0.58, "9.1 ms", "健康", "#22C55E"),
            ("encode-worker-01", "ap-east-1a", "v3.1.0", 0.91, 0.77, "21.0 ms", "高负载", "#F59E0B"),
            ("encode-worker-02", "ap-east-1c", "v3.1.0", 0.64, 0.55, "12.6 ms", "健康", "#22C55E"),
            ("index-builder-01", "ap-east-1b", "v1.8.7", 0.48, 0.66, "16.3 ms", "健康", "#22C55E"),
            ("cache-proxy-01", "ap-east-1a", "v4.0.2", 0.35, 0.82, "3.2 ms", "健康", "#22C55E"),
            ("cold-store-01", "ap-east-1c", "v1.2.9", 0.22, 0.44, "48.0 ms", "降级", "#EF4444")]
    for r, row in enumerate(rows):
        ry = ty + 96 + r * 38
        if r % 2 == 1:
            d.rectangle([tx + 8, ry - 2, tx + tw - 8, ry + 32], fill="#0E192A")
        _text(d, (cx[0], ry + 6), row[0], "consola", 13, "#E2E8F0")
        _text(d, (cx[1], ry + 7), row[1], "segoe", 12, "#94A3B8")
        _text(d, (cx[2], ry + 7), row[2], "consola", 12, "#94A3B8")
        for j, (col, val) in enumerate(((3, row[3]), (4, row[4]))):
            bx = cx[col]
            d.rounded_rectangle([bx, ry + 10, bx + 86, ry + 20], radius=5, fill="#1E293B")
            d.rounded_rectangle([bx, ry + 10, bx + int(86 * val), ry + 20], radius=5,
                                fill="#22D3EE" if val < 0.75 else "#F59E0B")
            _text(d, (bx + 92, ry + 5), str(int(val * 100)) + "%", "segoe", 11, "#94A3B8")
        _text(d, (cx[5], ry + 7), row[5], "segoe", 12, "#CBD5E1")
        d.rounded_rectangle([cx[6], ry + 3, cx[6] + 62, ry + 27], radius=12,
                            fill="#0B2A22" if row[6] == "健康" else ("#3B2A0B" if row[6] == "高负载" else "#3B1010"))
        _text(d, (cx[6] + 31, ry + 15), row[6], "msyh", 11, row[7], anchor="mm")
    # error-rate chart card
    gx, gy, gw, gh = 1136, 258, 436, 380
    d.rounded_rectangle([gx, gy, gx + gw, gy + gh], radius=14, fill="#111C2E",
                        outline="#1E293B", width=1)
    _text(d, (gx + 22, gy + 14), "错误率（最近 24h）", "msyh_bold", 18, "#E2E8F0")
    _text(d, (gx + 22, gy + 42), "5xx / 全部请求", "msyh", 12, "#64748B")
    _text(d, (gx + 22, gy + 70), "0.42%", "segoe_bold", 30, "#F87171")
    _text(d, (gx + 118, gy + 84), "SLO 0.50%", "segoe", 12, "#94A3B8")
    base_y = gy + 300
    for j in range(4):
        gy2 = base_y - j * 55
        d.line([(gx + 46, gy2), (gx + gw - 24, gy2)], fill="#1E293B", width=1)
        _text(d, (gx + 40, gy2), str(j * 20) + "bp", "segoe", 10, "#64748B", anchor="rm")
    err = [12, 15, 11, 18, 22, 16, 20, 28, 24, 31, 25, 22, 19, 27, 34, 29, 26, 30, 24, 21, 36, 44, 38, 33]
    pts = [(gx + 48 + i * ((gw - 76) / (len(err) - 1)), base_y - 8 - v * 2.6) for i, v in enumerate(err)]
    d.line(pts, fill="#F87171", width=3, joint="curve")
    d.line([(gx + 46, base_y - 8 - 0.42 * 100 * 2.6 + 0), (gx + gw - 24, base_y - 8 - 0.42 * 100 * 2.6)], fill="#F59E0B", width=2)
    for k, lab in enumerate(["00:00", "06:00", "12:00", "18:00", "24:00"]):
        lx = gx + 48 + k * ((gw - 76) / 4)
        _text(d, (lx, base_y + 10), lab, "segoe", 10, "#64748B", anchor="ma")
    # bottom bars
    bx, by, bw, bh = 260, 656, 1312, 208
    d.rounded_rectangle([bx, by, bx + bw, by + bh], radius=14, fill="#111C2E",
                        outline="#1E293B", width=1)
    _text(d, (bx + 22, by + 14), "各节点吞吐（M pix/s）", "msyh_bold", 18, "#E2E8F0")
    names = ["node-01", "node-02", "node-03", "node-04", "node-05", "node-06", "node-07", "node-08"]
    vals2 = [78, 92, 86, 104, 71, 96, 88, 99]
    for i, (nm, v) in enumerate(zip(names, vals2)):
        x = bx + 34 + i * 158
        hgt = int(v * 0.85)
        d.rounded_rectangle([x, by + 164 - hgt, x + 92, by + 164], radius=6, fill="#22D3EE" if i % 2 == 0 else "#0EA5E9")
        _text(d, (x + 46, by + 164 - hgt - 22), str(v), "segoe_bold", 15, "#E2E8F0", anchor="ma")
        _text(d, (x + 46, by + 172), nm, "segoe", 11, "#94A3B8", anchor="ma")
    return im


def ui_code_editor_dark() -> Image.Image:
    W, H = 1280, 800
    im = Image.new("RGB", (W, H), "#1E1E1E")
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, W, 36], fill="#323233")
    d.rounded_rectangle([0, 0, 44, 44], radius=0, fill="#333333")
    d.rounded_rectangle([14, 10, 34, 30], radius=5, outline="#22D3EE", width=3)
    d.rounded_rectangle([60, 4, 280, 34], radius=6, fill="#1E1E1E")
    _text(d, (76, 11), "qoi_next_proto.c", "segoe", 13, "#D4D4D4")
    _text(d, (296, 11), "tier_bench.cpp", "segoe", 13, "#858585")
    _text(d, (456, 11), "REPORT.md", "segoe", 13, "#858585")
    for i in range(4):
        yy = 62 + i * 46
        d.rectangle([14, yy + 4, 34, yy + 26], outline="#858585", width=2)
        if i == 0:
            d.line([(18, yy + 11), (30, yy + 11)], fill="#BBBBBB", width=2)
            d.line([(18, yy + 17), (30, yy + 17)], fill="#BBBBBB", width=2)
    # explorer
    d.rectangle([44, 36, 286, H], fill="#252526")
    d.line([(287, 36), (287, H)], fill="#1E1E1E", width=1)
    _text(d, (60, 48), "资源管理器", "msyh", 12, "#BBBBBB")
    _text(d, (60, 76), "v QOI-NEXT", "segoe_bold", 12, "#E0E0E0")
    tree = ["v src", "    qoi_next_proto.c", "    qoi_next_proto.h", "    qn_tier_decode.hpp",
            "    qn_tier_encode.hpp", "    qn_fast_decode.hpp", "v benchmark", "    bench_image.cpp",
            "    qoypp_bench_image.cpp", "v research", "    qoi-next/PLAN.md", "    qoi-next/README.md"]
    for i, line in enumerate(tree):
        col = "#4EC9B0" if line.startswith("v ") else "#CCCCCC"
        if "qn_fast_decode" in line:
            d.rectangle([48, 104 + i * 24 - 2, 280, 104 + i * 24 + 20], fill="#094771")
            col = "#FFFFFF"
        _text(d, (58, 104 + i * 24), line, "consola", 12, col)
    # editor area
    ex = 288
    d.rectangle([ex, 36, W, H - 24], fill="#1E1E1E")
    lines = [
        ("", ""),
        ("#include \"qoi_next_proto.h\"", "plain"),
        ("#include <stdint.h>", "plain"),
        ("#include <string.h>", "plain"),
        ("", ""),
        ("/* 16-sample block classifier: RUN -> DIFF2 -> DIFF4 -> RAW */", "comment"),
        ("static int qn_sdiff(int x, int left) {", "plain"),
        ("    int d = (x - left) & 255;", "plain"),
        ("    return d >= 128 ? d - 256 : d;", "plain"),
        ("}", "plain"),
        ("", ""),
        ("int qn_encode_frame(const qn_options *opt, const uint8_t *src,", "plain"),
        ("                  size_t src_size, uint8_t *dst, size_t *dst_size) {", "plain"),
        ("    if (!opt || !src || !dst || !dst_size) return QN_ERR_ARG;", "plain"),
        ("    const uint32_t w = opt->width, h = opt->height;", "plain"),
        ("    if ((w % 32u) != 0 || (h % 2u) != 0) return QN_ERR_GEOMETRY;", "plain"),
        ("    qn_state st;", "plain"),
        ("    qn_state_reset(&st, opt);", "plain"),
        ("    uint8_t *op = dst + QN_HEADER_SIZE;", "plain"),
        ("    for (uint32_t gy = 0; gy < h / 2u; ++gy) {", "plain"),
        ("        for (uint32_t gx = 0; gx < w; gx += 32u) {", "plain"),
        ("            qn_encode_group(&st, opt, src, gx, gy, &op);", "plain"),
        ("        }", "plain"),
        ("    }", "plain"),
        ("    if ((size_t)(op - dst) > *dst_size) return QN_ERR_CAPACITY;", "plain"),
        ("    *dst_size = (size_t)(op - dst);", "plain"),
        ("    return qn_write_header(dst, opt, *dst_size);", "plain"),
        ("}", "plain"),
        ("", ""),
        ("/* tier cost table: payload bytes = 1 tag + 2 * bits */", "comment"),
        ("static const uint8_t kTierCost[8] = { 1, 5, 7, 9, 11, 13, 15, 17 };", "plain"),
        ("", ""),
    ]
    for i, (line, kind) in enumerate(lines):
        y = 58 + i * 22
        _text(d, (ex + 8, y), str(i + 1), "consola", 12, "#6E7681")
        if i == 12:
            d.rectangle([ex + 42, y - 2, W, y + 19], fill="#2A2D2E")
        # colourise tokens with simple per-line drawing
        col = "#D4D4D4"
        if kind == "comment":
            col = "#6A9955"
        _text(d, (ex + 46, y), line, "consola", 13, col)
    # overwrite selected keyword highlights by drawing segments is not needed; add a few coloured overlays
    def overlay(i, substr, color):
        line = lines[i][0]
        idx = line.find(substr)
        if idx < 0:
            return
        x = ex + 46 + d.textlength(line[:idx], font=font("consola", 13))
        d.text((x, 58 + i * 22), substr, font=font("consola", 13), fill=color)
    for i in (6, 11, 12, 13, 15, 27):
        for kw, c in (("static", "#569CD6"), ("int", "#569CD6"), ("const", "#569CD6"),
                      ("if", "#C586C0"), ("return", "#C586C0"), ("uint32_t", "#4EC9B0"),
                      ("uint8_t", "#4EC9B0"), ("size_t", "#4EC9B0"), ("QN_ERR_ARG", "#D7BA7D")):
            overlay(i, kw, c)
    for i in (30,):
        overlay(i, "kTierCost", "#DCDCAA")
    for i, (s, c) in ((7, ("int d", "#9CDCFE")),):
        overlay(i, s, c)
    # status bar
    d.rectangle([0, H - 24, W, H], fill="#007ACC")
    _text(d, (14, H - 19), "git: main*", "segoe", 12, "#FFFFFF")
    _text(d, (130, H - 19), "QOI Next · C99", "segoe", 12, "#FFFFFF")
    _text(d, (W - 250, H - 19), "Ln 13, Col 35   Spaces: 4   UTF-8   LF", "segoe", 11, "#FFFFFF")
    return im


def chart_vector() -> Image.Image:
    W, H = 1200, 800
    S = 3

    def draw(d, s):
        def T(xy, text, key, size, fill, anchor="la"):
            d.text(xy, text, font=font(key, size * s), fill=fill, anchor=anchor)

        d.rectangle([0, 0, W * s, H * s], fill="#FFFFFF")
        T((56 * s, 30 * s), "季度访问量与转化趋势", "msyh_bold", 28, "#0F172A")
        T((56 * s, 74 * s), "2026 Q1–Q4 · 单位：万次 / %", "msyh", 13, "#64748B")
        # legend
        for i, (lab, c) in enumerate((("访问量", "#2563EB"), ("注册转化", "#F59E0B"), ("付费转化", "#10B981"))):
            lx = (760 + i * 130) * s
            d.rounded_rectangle([lx, 48 * s, lx + 18 * s, 58 * s], radius=3 * s, fill=c)
            T((lx + 26 * s, 42 * s), lab, "msyh", 13, "#334155")
        px0, py0, px1, py1 = 90 * s, 130 * s, 1130 * s, 680 * s
        d.rounded_rectangle([44 * s, 112 * s, 1156 * s, 748 * s], radius=12 * s, fill="#F8FAFC", outline="#E2E8F0", width=1 * s)
        # y grid
        for j in range(6):
            gy = py1 - j * (py1 - py0) // 5
            d.line([(px0, gy), (px1, gy)], fill="#E2E8F0", width=1 * s)
            T(((px0 - 12) * 1, gy), str(j * 25), "segoe", 11, "#64748B", anchor="rm")
        d.line([(px0, py0), (px0, py1)], fill="#94A3B8", width=2 * s)
        d.line([(px0, py1), (px1, py1)], fill="#94A3B8", width=2 * s)
        months = ["1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月", "12月"]
        n = len(months)
        xs = [px0 + int((i + 0.5) * (px1 - px0) / n) for i in range(n)]
        bars = [38, 46, 42, 55, 61, 58, 66, 71, 69, 78, 82, 88]
        bw = int((px1 - px0) / n * 0.46)
        for x, v in zip(xs, bars):
            top = py1 - int((py1 - py0) * v / 125)
            d.rounded_rectangle([x - bw // 2, top, x + bw // 2, py1], radius=4 * s, fill="#BFDBFE")
        for j, m in enumerate(months):
            T((xs[j], py1 + 12 * s), m, "msyh", 11, "#475569", anchor="ma")
        # smooth curves
        def smooth(vals):
            pts = []
            for i in range(len(vals) - 1):
                x0, y0 = xs[i], py1 - int((py1 - py0) * vals[i] / 125)
                x1, y1 = xs[i + 1], py1 - int((py1 - py0) * vals[i + 1] / 125)
                for k in range(8):
                    t = k / 8.0
                    u = t * t * (3 - 2 * t)
                    pts.append((int(x0 + (x1 - x0) * t), int(y0 + (y1 - y0) * u)))
            pts.append((xs[-1], py1 - int((py1 - py0) * vals[-1] / 125)))
            return pts

        s1 = [20, 23, 25, 28, 31, 34, 36, 39, 43, 46, 50, 54]
        s2 = [8, 9, 10, 12, 13, 15, 16, 18, 20, 22, 24, 27]
        for vals, c in ((s1, "#F59E0B"), (s2, "#10B981")):
            pts = smooth(vals)
            d.line(pts, fill=c, width=4 * s, joint="curve")
            for x, v in zip(xs, vals):
                y = py1 - int((py1 - py0) * v / 125)
                d.ellipse([x - 7 * s, y - 7 * s, x + 7 * s, y + 7 * s], fill="#FFFFFF", outline=c, width=3 * s)
        # annotations
        T((90 * s, 708 * s), "柱：月访问量（万次）", "msyh", 12, "#64748B")
        T((340 * s, 708 * s), "线：注册转化率 / 付费转化率 相对 125 刻度", "msyh", 12, "#64748B")
        T((1130 * s, 708 * s), "数据：确定性合成", "msyh", 12, "#94A3B8", anchor="ra")
        # a couple of bar value labels
        for x, v in ((xs[0], bars[0]), (xs[5], bars[5]), (xs[11], bars[11])):
            top = py1 - int((py1 - py0) * v / 125)
            T((x, top - 8 * s), str(v), "segoe_bold", 12, "#1D4ED8", anchor="md")
    return _supersample_rgb(W, H, S, draw)


# ---------------------------------------------------------------------------
# RGBA alpha fixtures
# ---------------------------------------------------------------------------
def text_strip_alpha() -> Image.Image:
    W, H = 1536, 384
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    # translucent rounded pill behind line 3
    pill = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(pill).rounded_rectangle([26, 146, 1100, 204], radius=16, fill=(56, 189, 248, 56))
    im.alpha_composite(pill)
    _draw_alpha_text(im, (32, 24), "QOI Next 文本样张 — 抗锯齿透明文字", "msyh_bold", 52, (245, 248, 252))
    _draw_alpha_text(im, (34, 108), "The quick brown fox jumps over the lazy dog 0123456789", "segoe", 28, (96, 165, 250))
    _draw_alpha_text(im, (52, 157), "半透明次级文字 alpha ≈ 160 · regular · 12.5 pt · 中文与数字 2026", "msyh", 24, (255, 255, 255), opacity=0.63)
    _draw_alpha_text(im, (32, 220), "Bold 标题 / 粗体：轻量级块编码与逐像素 QOI 的对比", "msyh_bold", 30, (251, 191, 36))
    _draw_alpha_text(im, (32, 268), "monospace 0123456789 += {}[](); // comment  /* block */", "consola", 24, (52, 211, 153))
    _draw_alpha_text(im, (32, 318), "最后一行——边界与标点：，。！？（）【】《》… 0123456789", "msyh", 22, (248, 113, 113))
    return im


def alpha_ramp() -> Image.Image:
    W, H = 1024, 512
    x = np.linspace(0.0, 1.0, W, dtype=np.float32)[None, :]
    y = np.linspace(0.0, 1.0, H, dtype=np.float32)[:, None]
    R = np.round(32 + 190 * x + 24 * y).clip(0, 255)
    G = np.round(24 + 180 * (1 - x) * (1 - y) + 30 * y).clip(0, 255)
    B = np.round(220 - 110 * x + 30 * (1 - y)).clip(0, 255)
    A = np.round(255 * np.clip(0.0 + 0.92 * x + 0.08 * (1 - y), 0.0, 1.0)).clip(0, 255)
    arr = np.stack([np.broadcast_to(R, (H, W)), np.broadcast_to(G, (H, W)),
                    np.broadcast_to(B, (H, W)), np.broadcast_to(A, (H, W))], axis=-1).astype(np.uint8)
    return Image.fromarray(arr, "RGBA")


def alpha_radial() -> Image.Image:
    W = H = 768
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    def blob(cx, cy, sx, sy, peak):
        g = np.exp(-(((xx - cx) / sx) ** 2 + ((yy - cy) / sy) ** 2))
        return (g * peak).clip(0, 1)
    a1 = blob(300, 320, 150, 130, 0.88)
    a2 = blob(480, 430, 180, 170, 0.72)
    a3 = blob(390, 380, 60, 60, 0.55)
    a = 1.0 - (1.0 - a1) * (1.0 - a2) * (1.0 - a3)
    c1 = np.array([255, 138, 76], dtype=np.float32)
    c2 = np.array([56, 189, 248], dtype=np.float32)
    c3 = np.array([255, 255, 255], dtype=np.float32)
    wsum = a1 + a2 + a3 + 1e-6
    rgb = (c1[None, None, :] * a1[..., None] + c2[None, None, :] * a2[..., None] + c3[None, None, :] * a3[..., None]) / wsum[..., None]
    arr = np.empty((H, W, 4), dtype=np.uint8)
    arr[..., :3] = np.round(rgb).clip(0, 255).astype(np.uint8)
    arr[..., 3] = np.round(a * 255).clip(0, 255).astype(np.uint8)
    # keep straight alpha; anchor RGB of zero-alpha pixels to black for determinism
    arr[arr[..., 3] == 0, :3] = 0
    return Image.fromarray(arr, "RGBA")


def sprite_flat() -> Image.Image:
    W = H = 512
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    palette = [(37, 99, 235, 255), (16, 185, 129, 255), (245, 158, 11, 255), (239, 68, 68, 255),
               (139, 92, 246, 255), (236, 72, 153, 255), (20, 184, 166, 255), (250, 204, 21, 255)]
    idx = 0
    cell, gap, origin = 72, 8, 28
    for gy in range(6):
        for gx in range(6):
            x0 = origin + gx * (cell + gap)
            y0 = origin + gy * (cell + gap)
            col = palette[idx % len(palette)]
            idx += 1
            kind = (gx * 3 + gy * 5) % 7
            if kind == 0:
                continue  # empty transparent cell
            elif kind == 1:
                d.rounded_rectangle([x0, y0, x0 + cell, y0 + cell], radius=14, fill=col)
            elif kind == 2:
                d.ellipse([x0, y0, x0 + cell, y0 + cell], fill=col)
            elif kind == 3:
                d.polygon([(x0 + cell // 2, y0), (x0 + cell, y0 + cell), (x0, y0 + cell)], fill=col)
            elif kind == 4:
                c2 = col[:3] + (128,)
                d.rounded_rectangle([x0, y0, x0 + cell, y0 + cell], radius=10, fill=c2)
            elif kind == 5:
                for py in range(4):
                    for px in range(4):
                        if (px + py) % 2 == 0 or (px == 1 and py == 2):
                            d.rectangle([x0 + px * 18, y0 + py * 18, x0 + px * 18 + 17, y0 + py * 18 + 17], fill=col)
            else:
                d.rounded_rectangle([x0, y0, x0 + cell, y0 + cell], radius=6, fill=col)
                d.rectangle([x0 + 18, y0 + 18, x0 + cell - 18, y0 + cell - 18], fill=(255, 255, 255, 0))
    # a semi-transparent flat band overlapping crisp blocks
    overlay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(overlay).rounded_rectangle([28, 420, 484, 484], radius=18, fill=(15, 23, 42, 140))
    im.alpha_composite(overlay)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([48, 438, 78, 468], radius=8, fill=(255, 255, 255, 255))
    d.text((94, 441), "flat-color sprites · alpha 255 / 128 / 0", font=font("segoe_bold", 18), fill=(255, 255, 255, 255))
    return im


def icon_antialiased() -> Image.Image:
    W = H = 512
    S = 4
    big = Image.new("RGBA", (W * S, H * S), (0, 0, 0, 0))
    bd = ImageDraw.Draw(big)
    # two-tone rounded badge: blue gradient approximated by horizontal strips inside a mask
    grad = _gradient_rgb(W * S, H * S, (59, 130, 246), (30, 64, 175)).convert("RGBA")
    mask = Image.new("L", (W * S, H * S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([64 * S, 64 * S, 448 * S, 448 * S], radius=96 * S, fill=255)
    grad.putalpha(mask)
    big.alpha_composite(grad)
    # ring
    bd = ImageDraw.Draw(big)
    bd.ellipse([146 * S, 146 * S, 366 * S, 366 * S], outline=(255, 255, 255, 255), width=24 * S)
    # check mark
    bd.line([(192 * S, 266 * S), (236 * S, 310 * S), (322 * S, 206 * S)], fill=(255, 255, 255, 255),
            width=28 * S, joint="curve")
    for px, py in ((192, 266), (236, 310), (322, 206)):
        bd.ellipse([(px - 14) * S, (py - 14) * S, (px + 14) * S, (py + 14) * S], fill=(255, 255, 255, 255))
    # notification dot
    bd.ellipse([356 * S, 74 * S, 448 * S, 166 * S], fill=(251, 146, 60, 255))
    bd.ellipse([384 * S, 102 * S, 420 * S, 138 * S], fill=(255, 255, 255, 255))
    return big.convert("RGBa").resize((W, H), Image.Resampling.LANCZOS).convert("RGBA")


def flat_transparent() -> Image.Image:
    return Image.new("RGBA", (256, 256), (0, 0, 0, 0))


def flat_semitransparent() -> Image.Image:
    return Image.new("RGBA", (256, 256), (64, 128, 192, 128))


def generate_all():
    """Return a list of dicts: name, category, tags, note, image, kind (rgb|rgba)."""
    specs = [
        ("syn_ui_dashboard_light", "ui_dashboard_light", ["ui", "screen", "text", "chart", "light", "opaque"],
         "浅色运营仪表盘：大色块卡片、侧栏与表格、真实字体抗锯齿中英文文字、柱状+环形图（PIL 直接栅格化）", ui_dashboard_light, "rgb"),
        ("syn_ui_dashboard_dark", "ui_dashboard_dark", ["ui", "screen", "text", "chart", "dark", "opaque"],
         "深色集群监控仪表盘：深底彩字、实时表格、迷你折线与错误率曲线（PIL 直接栅格化）", ui_dashboard_dark, "rgb"),
        ("syn_ui_code_editor_dark", "ui_code_editor", ["ui", "screen", "text", "dark", "monospace", "opaque"],
         "深色代码编辑器：文件树、行号、语法着色等宽文字（Consolas 抗锯齿，小字号高频文字）", ui_code_editor_dark, "rgb"),
        ("syn_chart_vector", "vector_chart", ["chart", "vector", "antialias", "text", "light", "opaque"],
         "3x 超采样后 LANCZOS 缩小的矢量风组合图：柱、两条平滑折线、图例与坐标轴（light 背景）", chart_vector, "rgb"),
        ("syn_text_strip_aa", "antialias_text_transparent", ["text", "antialias", "alpha", "transparent", "cjk"],
         "透明底 6 行抗锯齿文字（雅黑粗/常规、Segoe UI、Consolas；CJK+拉丁+数字+标点，含半透明行与半透明底 pill）", text_strip_alpha, "rgba"),
        ("syn_alpha_ramp", "alpha_ramp", ["alpha", "gradient", "semtransparent", "smooth"],
         "RGB 双轴平滑渐变 + 连续 alpha 斜坡（从左到右 0→255，带纵向扰动）", alpha_ramp, "rgba"),
        ("syn_alpha_radial", "alpha_radial", ["alpha", "gradient", "semtransparent", "smooth", "glow"],
         "透明底三团重叠径向 alpha 光晕（alpha 连续 0..255，直通 alpha 合成）", alpha_radial, "rgba"),
        ("syn_sprite_flat", "flat_color_sprites", ["sprite", "icon", "alpha", "flat_color", "crisp", "transparent"],
         "透明底平色 sprite 网格（圆/方/三角/像素格，alpha 0/255 与 128 平色块，底部半透明横条+文字）", sprite_flat, "rgba"),
        ("syn_icon_antialiased", "antialiased_icon", ["icon", "antialias", "alpha", "transparent", "gradient"],
         "4x 超采样后 LANCZOS 缩小的蓝渐变圆角图标（白环+对勾+橙点），平滑边缘 alpha", icon_antialiased, "rgba"),
        ("syn_flat_transparent", "flat_transparent", ["alpha", "flat_color", "transparent", "degenerate"],
         "全透明平色 256x256 RGBA=(0,0,0,0)", flat_transparent, "rgba"),
        ("syn_flat_semitransparent", "flat_semitransparent", ["alpha", "flat_color", "semtransparent", "degenerate"],
         "半透明平色 256x256 RGBA=(64,128,192,128)", flat_semitransparent, "rgba"),
    ]
    out = []
    for name, category, tags, note, fn, kind in specs:
        out.append({"name": name, "category": category, "tags": tags, "note": note,
                    "image": fn(), "kind": kind})
    return out