"""Regenerate the two-page wire specification with ReportLab.

Usage: python docs/make-qoi-next-spec.py [regular.ttf bold.ttf mono.ttf]
Provide two CJK TrueType fonts and a Latin fixed-width font if not on Windows.
"""
import sys
from pathlib import Path

from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import A4
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas

fonts = sys.argv[1:] or [f"C:/Windows/Fonts/{f}.ttf" for f in ("Deng", "Dengb", "consola")]
for name, path in zip(("Text", "Bold", "Mono"), fonts, strict=True):
    pdfmetrics.registerFont(TTFont(name, path))

W, H = A4
L = 35
R = W - L
ink, grey, teal = "#122B3C", "#435968", "#006B65"
mint, pale, rule = "#D9F2E9", "#F1F5F6", "#C8D7DB"
pdf = canvas.Canvas(str(Path(__file__).with_name("qoi-next-spec.pdf")), pagesize=A4, invariant=1)
pdf.setTitle("QOI Next v2 | 无损图像码流规范")
pdf.setAuthor("QOI Next")


def text(x, y, message, size=10.5, face="Text", color=ink, width=None):
    if face in ("Text", "Bold", "Mono"):
        glyphs = pdfmetrics.getFont(face).face.charToGlyph
        missing = {c for c in message if not glyphs.get(ord(c))}
        if missing:
            raise ValueError(f"{face} is missing glyphs on line {y}: {missing}")
    limit = R-x if width is None else width
    length = pdfmetrics.stringWidth(message, face, size)
    if length > limit + 0.5:
        raise ValueError(f"Line {y} needs {length:.1f} points, available {limit:.1f}: {message}")
    pdf.setFillColor(HexColor(color))
    pdf.setFont(face, size)
    pdf.drawString(x, H-y, message)


def box(x, y, w, h, color):
    pdf.setFillColor(HexColor(color))
    pdf.rect(x, H-y-h, w, h, stroke=0, fill=1)


def page(n, title, intro):
    box(L, 27, 10, 10, teal)
    text(L+17, 36, "QOI NEXT", 12, "Helvetica-Bold")
    text(L+97, 36, "无损图像码流规范   /   版本 2", 10, "Bold", teal)
    text(R-39, 36, f"0{n} / 02", 10, "Mono", grey)
    box(L, 47, R-L, 0.8, rule)
    text(L, 79, title, 23, "Bold")
    text(L, 100, intro, 10.5, "Text", grey)
    box(L, 795, R-L, 0.8, rule)
    text(L, 813, "QOI NEXT    /    V2", 9, "Helvetica-Bold", teal)
    text(L+100, 813, "所有偏移从 0 开始，多字节整数均为无符号小端序。", 9, "Text", grey)
    text(R-37, 813, "8 BIT", 10, "Mono", grey)


def title(y, number, message):
    text(L, y, number, 13, "Mono", teal)
    text(L+27, y, message, 14, "Bold")


def table(y, cols, rows, rh=23, code_columns=(0,)):
    for index, row in enumerate(rows):
        box(L, y, R-L, rh, ink if index == 0 else (pale if index%2 else "#FFFFFF"))
        for j, (dx, val) in enumerate(zip(cols, row, strict=True)):
            width = (cols[j+1] if j+1 < len(cols) else R-L)-dx-12
            font = "Bold" if index == 0 else ("Mono" if j in code_columns else "Text")
            text(L+dx+7, y+rh/2+3.5, val, 10.2, font,
                 "#FFFFFF" if not index else (teal if j == 0 else ink), width)
        y += rh
    box(L, y, R-L, 0.7, rule)


page(1, "帧结构与扫描顺序", "一帧保存一幅 8 位无损图像。解码器先读帧头和块目录，再按逻辑分量还原每个独立块。")
title(132, "01", "帧头占 16 字节")
table(145, [0, 76, 174], [
    ("字节偏移", "字段", "合法值与含义"),
    ("0–3", "标识", "ASCII 字符 qoin，十六进制为 71 6F 69 6E。"),
    ("4", "版本", "固定为 2。"),
    ("5", "模型 M", "取值 0 至 7，见下表。奇数表示带有全分辨率 alpha。"),
    ("6", "色彩标记", "0 为 sRGB，1 为线性。只保留标记，不进行颜色转换。"),
    ("7", "保留字节", "必须为 0。"),
    ("8–11", "宽度 W", "以像素为单位，W 和 H 均大于 0。"),
    ("12–15", "高度 H", "使用足够宽的整数验证 W × H 不超过 200 000 000。"),
], 22)
title(355, "02", "按模型划分分量组")
text(L, 376, "下表中，斜线分隔独立分组，逗号分隔同组内的分量。方括号内的 A 只在 M 为奇数时出现。")
table(389, [0, 72, 164, 323], [
    ("M", "样本模型", "分组与行内分量顺序", "各组的样本尺寸"),
    ("0 / 1", "RGB", "G, R-G, B-G [, A]", "整个组为 W × H。"),
    ("2 / 3", "YUV 4:4:4", "Y / U / V [/ A]", "所有组均为 W × H。"),
    ("4 / 5", "YUV 4:2:2", "Y / U / V [/ A]", "U、V 各为 ceil(W/2) × H。"),
    ("6 / 7", "YUV 4:2:0", "Y / U / V [/ A]", "U、V 各为 ceil(W/2) × ceil(H/2)。"),
], 23)
text(L, 524, "Y 和 A 始终为 W × H。ceil 表示向上取整。解码保持原始色度网格和直通 alpha，透明像素的颜色也须保留。")
text(L, 541, "RGB 的色差按模 256 计算。重建后分别把 G 加回两个色差，按模 256 得到 R、B。")
title(574, "03", "目录给出每个块的结束偏移")
x = L
for width, label, color in [(87, "帧头　16 B", mint), (120, "目录　4 × T 字节", "#C8E7E0"),
                            (101, "块 0", pale), (98, "块 1 …", "#E3EBED"), (R-L-406, "块 T - 1", pale)]:
    box(x, 590, width-1, 29, color)
    text(x+10, 609, label, 10.2, "Bold", ink, width-12)
    x += width
text(L, 641, "每组按 256 列 × 64 行划块，仅右端和下端裁短。块内按行从上至下扫描，样本从左到右，块间无预测依赖。")
text(L, 659, "宽 w、高 h 的分组有 ceil(w/256) × ceil(h/64) 个块。T 为各组块数之和。先按组序，再按块行、块列递增。")
text(L, 677, "目录从偏移 16 开始，有 T 个 32 位整数。每项指向该块之后的首字节，偏移相对帧首。首块始于 16 + 4 × T，")
text(L, 695, "其余块紧接前块。结束偏移必须严格递增且在帧内，末项等于帧总字节数。每个块必须恰好用尽其字节。")
box(L, 716, R-L, 58, mint)
text(L+11, 737, "拒绝条件", 10.7, "Bold", teal)
text(L+11, 756, "拒绝未定义的字段或操作、无效目录、长度溢出、截断、越界、块内剩余字节和帧尾多余数据。", 10)
pdf.showPage()

page(2, "行记录与样本还原", "除示例和标识外，数值均为十进制。位 0 为最低位。每个分量在块顶都有一条全零的虚拟前行。")
title(131, "04", "按行读取控制字节")
text(L, 152, "设块宽为 n，B = ceil(n/16)。若行首字节为 1 至 64，执行整组重复。否则从该字节起按分量顺序各读一条记录。")
text(L, 169, "每条记录以控制字节开始。位 0 至 6 表示操作 c，位 7 表示预测方式 P。仅当 c 为 67 至 76 时才允许 P = 1。")
table(181, [0, 72, 225], [
    ("操作 c", "后续字节", "解码动作"),
    ("0", "无", "复制该分量的前行。"),
    ("1–64", "无，仅可出现在行首", "整组复制前行这么多次。不得超过块内剩余行数。"),
    ("65", "n 字节", "依次作为该分量的原值。"),
    ("66", "1 字节", "用该值填满该分量的整行。"),
    ("67", "B 个标签字节，随后是载荷", "每个标签字节描述相邻两组各 8 个残差。"),
    ("68–76", "2 字节位图、标签字节、载荷", "默认位宽 k = c - 68。按位图补齐标签。"),
], 22)
text(L, 355, "c 大于 76 时非法。位图中编号 ≥ B 的位必须为 0。按 i 从 0 到 B-1 的顺序检查位 i，")
text(L, 372, "若为 1 则读取一个标签字节，否则第 i 个标签字节取 17 × k。全部标签读完后才开始读载荷。")
title(402, "05", "每个半字节描述 8 个残差")
text(L, 423, "按标签字节顺序，先取低 4 位，再取高 4 位。每个半字节 t 对应 8 个无符号数 z，载荷按相同顺序紧排。")
table(436, [0, 80, 185], [
    ("t", "载荷长度", "从载荷得到 z[0] 至 z[7]"),
    ("0–8", "t 字节", "小端整数中从位 j × t 起取 t 位作为 z[j]。t = 0 时全为 0。"),
    ("9", "1 字节", "该字节重复 8 次。"),
    ("10–15", "t - 8 字节", "首字节为位置掩码，必须恰有 t - 9 个置位。"),
], 23)
text(L, 547, "位置掩码从位 0 扫至位 7。若位 j 为 1，读一个字节为 z[j]，否则 z[j] 为 0。行末也读完最后一对载荷，")
text(L, 564, "仅保留前 n 个残差。对每个 z 先取 d = floor(z / 2)，若 z 为奇数，再令 d = -d - 1。")
box(L, 577, R-L, 52, mint)
text(L+11, 598, "P = 0 时取 v = d。P = 1 时，v 是本分量行从第一个 d 到当前 d 的累加和，跨标签连续。", 10.5, "Bold", teal)
text(L+11, 616, "每列还原值 = (U + v) mod 256。U 为同分量正上方的值，块顶取 0。每条记录独立起算。", 10.5, "Bold", teal)
title(647, "06", "示例    两个青色 RGB 像素")
text(L, 668, "下列 26 字节组成一帧，宽 2、高 1，只有一个块。目录中的 1A 表示结束偏移为 26。")
box(L, 681, R-L, 49, ink)
text(L+12, 700, "71 6F 69 6E  02 00 00 00  02 00 00 00  01 00 00 00", 12, "Mono", "#FFFFFF")
text(L+12, 719, "1A 00 00 00  C3 01 01     42 01        00", 12, "Mono", "#92E6CF")
text(L, 751, "C3 表示 c = 67、P = 1。前两个 z 为 1 和 0，d 为 -1 和 0，累加得 -1 和 -1，故两个 G 都为 255。")
text(L, 768, "42 01 令 R-G 恒为 1，00 令 B-G 沿用零值。将 G 加回色差后，两个像素均为 (0, 255, 255)。")
pdf.showPage()
pdf.save()
