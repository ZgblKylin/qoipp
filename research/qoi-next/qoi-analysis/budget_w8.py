"""W8/GW8 预算复核：按 round6 probe.ps1 的位计数重算标签、载荷、短尾。

只做计数，不生成新码流。输入 raw 仅从 ignored bin/ 读取。
"""
from __future__ import annotations

import numpy as np

ALLOWED_WIDTHS = (0, 2, 3, 4, 5, 6, 7, 8)
_WIDTH_MAP = np.zeros(256, dtype=np.uint8)
for _v in range(1, 256):
    _WIDTH_MAP[_v] = max(2, _v.bit_length())


def _chunk_columns(width: int):
    """返回 8 样本组首列和每行按原值保留的短尾列。"""
    starts = []
    tails = []
    x = 0
    while x < width:
        ln = min(16, width - x)
        j = 0
        while j + 8 <= ln:
            starts.append(x + j)
            j += 8
        tails.extend(range(x + j, x + ln))
        x += 16
    return np.asarray(starts, dtype=np.int64), np.asarray(tails, dtype=np.int64)


def _empty_plane():
    return {
        "group_count": 0,
        "width_hist": {str(w): 0 for w in ALLOWED_WIDTHS},
        "tag_bits": 0,
        "payload_bits": 0,
        "tail_bits": 0,
        "tail_samples": 0,
    }


def _add_plane(stats: dict, values: np.ndarray, *, carry_rows: bool = False):
    """LEFT 差分（每行首从 0；carry_rows 时改为接上一行末样本）。"""
    h, w = values.shape
    vals = values.astype(np.int32, copy=False)
    d = np.empty_like(vals)
    d[:, 0] = vals[:, 0]
    if w > 1:
        d[:, 1:] = vals[:, 1:] - vals[:, :-1]
    if carry_rows and h > 1:
        d[1:, 0] = vals[1:, 0] - vals[:-1, -1]
    delta = ((d + 128) % 256) - 128
    u = np.where(delta >= 0, delta * 2, -delta * 2 - 1).astype(np.int32)
    starts, tails = _chunk_columns(w)
    st = stats["_plane"]
    tail_n = int(tails.size)
    st["tail_samples"] += tail_n * h
    st["tail_bits"] += int(tail_n * h * 8)
    st["rows"] = int(h)
    st["width"] = int(w)
    if starts.size == 0:
        return
    g = int(starts.size)
    cols = starts[:, None] + np.arange(8, dtype=np.int64)[None, :]
    ug = u[:, cols].reshape(h, g, 8)
    m = np.bitwise_or.reduce(ug, axis=2)
    widths = _WIDTH_MAP[m]
    hist = np.bincount(widths.ravel(), minlength=9)
    groups = int(h * g)
    st["group_count"] += groups
    st["rows"] = int(h)
    for iw in ALLOWED_WIDTHS:
        st["width_hist"][str(iw)] += int(hist[iw])
    st["tag_bits"] += groups * 3
    st["payload_bits"] += int(sum(int(hist[iw]) * iw * 8 for iw in ALLOWED_WIDTHS))


def _plane_row(name: str, st: dict) -> dict:
    row = {"plane": name}
    row.update(st)
    return row


def _finish(planes: list[dict]) -> dict:
    hist = {str(w): 0 for w in ALLOWED_WIDTHS}
    out = {
        "group_count": 0,
        "tag_bits": 0,
        "payload_bits": 0,
        "tail_bits": 0,
        "tail_samples": 0,
        "width_hist": hist,
        "planes": planes,
    }
    for p in planes:
        for k in ("group_count", "tag_bits", "payload_bits", "tail_bits", "tail_samples"):
            out[k] += p[k]
        for w in ALLOWED_WIDTHS:
            hist[str(w)] += p["width_hist"][str(w)]
    body_bits = out["tag_bits"] + out["payload_bits"] + out["tail_bits"]
    out["body_bits"] = body_bits
    out["header_bytes"] = 32
    out["total_bytes"] = 32 + (body_bits + 7) // 8
    out["pad_bits"] = out["total_bytes"] * 8 - 256 - body_bits
    out["zero_groups"] = hist["0"]
    out["raw8_groups"] = hist["8"]
    out["nonzero_groups"] = out["group_count"] - hist["0"]
    out["tag_free_floor_bytes"] = 32 + (out["payload_bits"] + out["tail_bits"] + 7) // 8
    # 仅把 w=0 组的 3 bit 标签当作免费；作为 zero-run 可省标签的绝对上界。
    out["zero_tag_free_floor_bytes"] = 32 + (body_bits - out["zero_groups"] * 3 + 7) // 8
    return out


def budget_i420(raw_u8: np.ndarray, width: int, height: int, *, carry_rows: bool = False) -> dict:
    pixels = width * height
    cw, ch = (width + 1) // 2, (height + 1) // 2
    assert raw_u8.size == pixels + 2 * cw * ch
    y = raw_u8[:pixels].reshape(height, width)
    u = raw_u8[pixels:pixels + cw * ch].reshape(ch, cw)
    v = raw_u8[pixels + cw * ch:].reshape(ch, cw)
    planes = []
    for name, arr in (("Y", y), ("U", u), ("V", v)):
        s = {"_plane": _empty_plane()}
        _add_plane(s, arr, carry_rows=carry_rows)
        planes.append(_plane_row(name, s["_plane"]))
    return _finish(planes)


def budget_rgb24(raw_u8: np.ndarray, width: int, height: int, *, green: bool, carry_rows: bool = False) -> dict:
    pixels = width * height
    assert raw_u8.size == pixels * 3
    rgb = raw_u8.reshape(height, width, 3)
    r = rgb[:, :, 0].astype(np.int32)
    g = rgb[:, :, 1].astype(np.int32)
    b = rgb[:, :, 2].astype(np.int32)
    if green:
        vals = (("R-G", r - g), ("G", g), ("B-G", b - g))
    else:
        vals = (("R", r), ("G", g), ("B", b))
    planes = []
    for name, arr in vals:
        s = {"_plane": _empty_plane()}
        _add_plane(s, arr, carry_rows=carry_rows)
        planes.append(_plane_row(name, s["_plane"]))
    return _finish(planes)
