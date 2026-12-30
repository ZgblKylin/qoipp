from pathlib import Path
import re, subprocess, sys
E = Path("research/qoi-next/exp23_yuv444")
B = Path("bin/qoi-next-research/build-exp23-yuv444")
src = (E / "qoi_yuv444_exp.h").read_text()
def cut_block(text, start, end):
    a = text.index(start)
    b = text.index(end, a)
    return text[:a] + text[b:]
# 32x1-only variant: drop alpha1 helpers and the whole 16x1 encoder/decoder + 16x1 container bits
t = src
t = cut_block(t, "/* Single-block alpha subheader for the 16x1 geometry", "QN_INLINE int qn_fill_run444")
t = cut_block(t, "/* 16x1 three-block geometry", "static size_t qn_encode_420")
t = t.replace(", QOI_NEXT_I444_16 = 8, QOI_NEXT_YUVA444P_16 = 9", "")
t = t.replace("0x81, 0x95, 0x89, 0x9D", "0x81, 0x95")
t = t.replace(" || fmt == QOI_NEXT_YUVA444P_16", "")
t = t.replace("fmt > QOI_NEXT_YUVA444P_16", "fmt > QOI_NEXT_YUVA444P")
t = t.replace(" : stream[4] == 0x89u ? QOI_NEXT_I444_16 : stream[4] == 0x9Du ? QOI_NEXT_YUVA444P_16", "")
t = t.replace("        if (flags & 0x08u) return qn_encode_444_16(raw, w, h, flags, out);\n", "")
t = t.replace("        if (flags & 0x08u) return qn_decode_444_16(in, in_len, w, h, flags, pix);\n", "")
t = t.replace("    ngx = (fl & 0x80u) ? ((fl & 0x08u) ? (d->width + 15u) / 16u : (d->width + 31u) / 32u)\n        : (d->width + 31u) / 32u;", "    ngx = (fl & 0x80u) ? (d->width + 31u) / 32u : (d->width + 31u) / 32u;")
(B / "tmp_32only.h").write_text(t)
# 16x1-only variant: drop 32x1 encoder/decoder, keep alpha1 helpers/fill_run444
u = src
u = cut_block(u, "/* 32x1 six-block geometry", "/* 16x1 three-block geometry")
u = u.replace(", QOI_NEXT_I444 = 6, QOI_NEXT_YUVA444P = 7,", "")
u = u.replace("QOI_NEXT_I422 = 4, QOI_NEXT_YUVA422P = 5", "QOI_NEXT_I422 = 4, QOI_NEXT_YUVA422P = 5, QOI_NEXT_I444_16 = 6, QOI_NEXT_YUVA444P_16 = 7")
u = u.replace("0x81, 0x95, 0x89, 0x9D", "0x89, 0x9D")
u = u.replace(" || fmt == QOI_NEXT_YUVA444P\n", "\n")
u = u.replace("stream[4] == 0x81u ? QOI_NEXT_I444 : stream[4] == 0x95u ? QOI_NEXT_YUVA444P\n        : ", "")
u = u.replace("        if (flags & 0x08u) return qn_encode_444_16(raw, w, h, flags, out);\n        return qn_encode_444_32(raw, w, h, flags, out);", "        return qn_encode_444_16(raw, w, h, flags, out);")
u = u.replace("        if (flags & 0x08u) return qn_decode_444_16(in, in_len, w, h, flags, pix);\n        return qn_decode_444_32(in, in_len, w, h, flags, pix);", "        return qn_decode_444_16(in, in_len, w, h, flags, pix);")
u = u.replace("    ngx = (fl & 0x80u) ? ((fl & 0x08u) ? (d->width + 15u) / 16u : (d->width + 31u) / 32u)\n        : (d->width + 31u) / 32u;", "    ngx = (fl & 0x80u) ? (d->width + 15u) / 16u : (d->width + 31u) / 32u;")
(B / "tmp_16only.h").write_text(u)
for name in ("tmp_32only.h", "tmp_16only.h"):
    r = subprocess.run(["python3", "-B", "research/qoi-next/tools18/count_lines18.py", str(B / name)], capture_output=True, text=True)
    line = [l for l in r.stdout.splitlines() if "counted lines" in l][0]
    print(name, line.strip())
