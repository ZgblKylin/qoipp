"""Build ignored instrumented copy of the 798 header with branch counters.
The tracked header is not modified; the instrumented copy is only compiled in
build/instr for dynamic coverage evidence of the differential corpus.
"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "../../.."))
B = os.path.join(ROOT, "bin/qoi-next-research/round12-verify/build")
src = open(os.path.join(B, "new/qoi_next.h"), encoding="utf-8").read()

def rep(old, new, count=1):
    global src
    c = src.count(old)
    if c != count:
        raise SystemExit("replace count %d != %d for:\n%s" % (c, count, old[:200]))
    src = src.replace(old, new)

rep("typedef struct { const uint8_t *d; uint64_t bits, pos; int code; } QnBR;",
    "typedef struct { const uint8_t *d; uint64_t bits, pos; int code; } QnBR;\nstatic unsigned long long qn_cov[96];")

# qn_put
rep("    if (n <= 0 || w->err) return;\n    if (v) w->acc |= (v & ((1ull << n) - 1)) << w->have;",
    "    if (n <= 0 || w->err) return;\n    if (v) qn_cov[0]++; else qn_cov[1]++;\n    if (n > 64) qn_cov[2]++;\n    if (v) w->acc |= (v & ((1ull << n) - 1)) << w->have;")
# qn_code choices
rep("    if (s->color[k] == v) code = k;\n    else {",
    "    if (s->color[k] == v) { qn_cov[3]++; code = k; }\n    else {")
rep("        } else if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {\n            code = 0x40u",
    "        } else if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {\n            qn_cov[4]++; code = 0x40u")
rep("        } else if (dg >= -32 && dg < 32 && rd >= -8 && rd < 8 && bd >= -8 && bd < 8) {\n            code = (0x80u",
    "        } else if (dg >= -32 && dg < 32 && rd >= -8 && rd < 8 && bd >= -8 && bd < 8) {\n            qn_cov[5]++; code = (0x80u")
rep("                code = (0xC0u | (slot & 31u)) | ((uint64_t)(slot >> 5) << 8) | ((uint64_t)a << 9);\n                bits = 17;",
    "                qn_cov[6]++; code = (0xC0u | (slot & 31u)) | ((uint64_t)(slot >> 5) << 8) | ((uint64_t)a << 9);\n                bits = 17;")
rep("                code = 0xFFu | ((uint64_t)r << 8) | ((uint64_t)g << 16) | ((uint64_t)b << 24) | ((uint64_t)a << 32);\n                bits = 40;",
    "                qn_cov[7]++; code = 0xFFu | ((uint64_t)r << 8) | ((uint64_t)g << 16) | ((uint64_t)b << 24) | ((uint64_t)a << 32);\n                bits = 40;")
rep("            code = 0xFEu | ((uint64_t)r << 8) | ((uint64_t)g << 16) | ((uint64_t)b << 24);\n            bits = 32;",
    "            qn_cov[8]++; code = 0xFEu | ((uint64_t)r << 8) | ((uint64_t)g << 16) | ((uint64_t)b << 24);\n            bits = 32;")
rep("            code = (0xE0u | (i2 & 15u)) | ((uint64_t)(i2 >> 4) << 8);\n            bits = 12;",
    "            qn_cov[9]++; code = (0xE0u | (i2 & 15u)) | ((uint64_t)(i2 >> 4) << 8);\n            bits = 12;")
# qn_gpix
rep("            if (ch == 3 && v == 0xFFFFFFFFu) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n            if (ch == 4) { r = v >> 24;",
    "            if (ch == 3 && v == 0xFFFFFFFFu) { qn_cov[17]++; br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n            qn_cov[10]++;\n            if (ch == 4) { r = v >> 24;")
rep("        case 1:\n            r = (uint8_t)((int)pr + (int)((b >> 4) & 3u) - 2);",
    "        case 1:\n            qn_cov[11]++;\n            r = (uint8_t)((int)pr + (int)((b >> 4) & 3u) - 2);")
rep("            if (!qn_get(br, 8, &t)) return 0;\n            dg = (int)(b & 63u) - 32;",
    "            if (!qn_get(br, 8, &t)) return 0;\n            qn_cov[12]++;\n            dg = (int)(b & 63u) - 32;")
rep("                if (!qn_get(br, 24, &t)) return 0;\n                r = t & 255u;",
    "                if (!qn_get(br, 24, &t)) return 0;\n                qn_cov[b == 0xFFu ? 14 : 13]++;\n                r = t & 255u;")
rep("                if (!qn_get(br, 8, &da)) return 0;\n                v = s->color[(b & 31u) | (hi << 5)];",
    "                if (!qn_get(br, 8, &da)) return 0;\n                qn_cov[15]++;\n                v = s->color[(b & 31u) | (hi << 5)];")
rep("                if (idx != ((v * 2654435761u) >> 24)) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n                r = v >> 24;",
    "                if (idx != ((v * 2654435761u) >> 24)) { qn_cov[17]++; br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n                qn_cov[16]++;\n                r = v >> 24;")
rep("            } else { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n    }\n    /* QOI codewords assign",
    "            } else { qn_cov[17]++; br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n    }\n    /* QOI codewords assign")
# qn_run_put / rgb_put
rep("    if (*run) { qn_put(w, 1, 2); qn_put(w, (uint32_t)(*run - 1), 8); *run = 0; }",
    "    if (*run) { qn_cov[21]++; qn_put(w, 1, 2); qn_put(w, (uint32_t)(*run - 1), 8); *run = 0; }")
rep("            if (changes == 0) { if (run == 256) qn_run_put(w, &run); run++; continue; }",
    "            if (changes == 0) { qn_cov[22]++; if (run == 256) qn_run_put(w, &run); run++; continue; }")
rep("                if (up) qn_put(w, 7, 3);\n                else if (cg <= 11u + pxbits) {\n                    qn_put(w, 0, 1);",
    "                if (up) { qn_cov[20]++; qn_put(w, 7, 3); }\n                else if (cg <= 11u + pxbits) {\n                    qn_cov[18]++;\n                    qn_put(w, 0, 1);")
rep("                } else {\n                    qn_put(w, 3, 3); qn_put(w, mask, 8);",
    "                } else {\n                    qn_cov[19]++;\n                    qn_put(w, 3, 3); qn_put(w, mask, 8);")
rep("            if (ch == 3) { qn_put(w, p[0], 8); qn_put(w, p[1], 8); qn_put(w, p[2], 8); qn_note(&st, 3, v); }",
    "            if (ch == 3) { qn_cov[23]++; qn_put(w, p[0], 8); qn_put(w, p[1], 8); qn_put(w, p[2], 8); qn_note(&st, 3, v); }")
rep("                if (v == st.prev) { qn_put(w, 1, 1); continue; }\n                qn_put(w, 0, 1);\n                code = qn_code(&st, 4, v, &nb);",
    "                if (v == st.prev) { qn_cov[24]++; qn_put(w, 1, 1); continue; }\n                qn_cov[25]++;\n                qn_put(w, 0, 1);\n                code = qn_code(&st, 4, v, &nb);")
# rgb_get
rep("            if (mode == GW) {\n                for (int j = 0; j < ch; j++) {",
    "            if (mode == GW) {\n                qn_cov[26]++;\n                for (int j = 0; j < ch; j++) {")
rep("            } else if (mode == RUN) {\n                if (!qn_get(br, 8, &bits)) return 0;",
    "            } else if (mode == RUN) {\n                qn_cov[27]++;\n                if (!qn_get(br, 8, &bits)) return 0;")
rep("            } else if (mode == MASK) {\n                if (!qn_get(br, 8, &mask)) return 0;",
    "            } else if (mode == MASK) {\n                qn_cov[28]++;\n                if (!qn_get(br, 8, &mask)) return 0;")
rep("            } else if (mode == COPY) {\n                if (!y || row > 49152u)",
    "            } else if (mode == COPY) {\n                qn_cov[29]++;\n                if (!y || row > 49152u)")
rep("            } else {\n                if (!qn_get(br, 24, &bits)) return 0;\n                for (int j = 0; j < ch; j++) p[j] = (uint8_t)(bits >> (8 * j));",
    "            } else {\n                qn_cov[30]++;\n                if (!qn_get(br, 24, &bits)) return 0;\n                for (int j = 0; j < ch; j++) p[j] = (uint8_t)(bits >> (8 * j));")
rep("                } else if (mode == RUN || mode == MASK || (mode == TAIL && ch == 4)) {\n                    if ((mask & 1u) && !qn_gpix(br, ch, &st)) return 0;",
    "                } else if (mode == RUN || mode == MASK || (mode == TAIL && ch == 4)) {\n                    if (mode == TAIL) { if (mask & 1u) qn_cov[32]++; else qn_cov[31]++; }\n                    if ((mask & 1u) && !qn_gpix(br, ch, &st)) return 0;")
# gh put/get
rep("    if (tag < 8) {\n        int wv = qn_wtab[tag];\n        if (wv) for (int i = 0; i < n; i++) qn_put(w, u[i], wv);",
    "    if (tag < 8) {\n        qn_cov[34]++;\n        int wv = qn_wtab[tag];\n        if (wv) for (int i = 0; i < n; i++) qn_put(w, u[i], wv);")
rep("    } else if (tag < 14) {\n        int k = tag - 8;\n        for (int i = 0; i < n; i++) {\n            unsigned v = u[i];\n            qn_put(w, 0, (int)(v >> k));",
    "    } else if (tag < 14) {\n        qn_cov[35]++;\n        int k = tag - 8;\n        for (int i = 0; i < n; i++) {\n            unsigned v = u[i];\n            qn_put(w, 0, (int)(v >> k));")
rep("    } else {\n        for (int i = 0; i < n; i++) {\n            unsigned v = u[i];\n            if (v < 4) { qn_put(w, 0, (int)v); qn_put(w, 1, 1); }",
    "    } else {\n        qn_cov[36]++;\n        for (int i = 0; i < n; i++) {\n            unsigned v = u[i];\n            if (v < 4) { qn_put(w, 0, (int)v); qn_put(w, 1, 1); }")
rep("    if (tag < 0 || tag > 14) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n    prev = up || x == 0 ? 0 : cur[x - 1];",
    "    if (tag < 0 || tag > 14) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n    if (tag < 8) qn_cov[37]++; else if (tag < 14) qn_cov[38]++; else qn_cov[39]++;\n    if (up) qn_cov[55]++; else qn_cov[56]++;\n    prev = up || x == 0 ? 0 : cur[x - 1];")
# qn_block
rep("    if (gap8 && 10u + (pred_up ? gu : gl) < (unsigned)(useup ? pu.bits + 5 : lp.bits)) {\n        qn_put(w, 15, 4);",
    "    if (gap8 && 10u + (pred_up ? gu : gl) < (unsigned)(useup ? pu.bits + 5 : lp.bits)) {\n        qn_cov[41]++; if (pred_up) qn_cov[42]++; else qn_cov[43]++;\n        qn_put(w, 15, 4);")
rep("    if (useup) {\n        qn_put(w, 15, 4); qn_put(w, 1, 1);\n        qn_gh_put(w, uu, n, pu);\n        return;\n    }\n    qn_gh_put(w, ul, n, lp);",
    "    if (useup) {\n        qn_cov[44]++;\n        qn_put(w, 15, 4); qn_put(w, 1, 1);\n        qn_gh_put(w, uu, n, pu);\n        return;\n    }\n    qn_cov[45]++;\n    qn_gh_put(w, ul, n, lp);")
# gap get
rep("    int i = 0;\n    unsigned pv = pred_up ? 0u : (x ? cur[x - 1u] : 0u);",
    "    int i = 0;\n    qn_cov[46]++; if (pred_up) qn_cov[47]++;\n    unsigned pv = pred_up ? 0u : (x ? cur[x - 1u] : 0u);")
rep("        if (u == 0u) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n        {\n            unsigned p = pred_up ? up[x + (uint32_t)i] : pv;",
    "        if (u == 0u) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n        qn_cov[48]++;\n        {\n            unsigned p = pred_up ? up[x + (uint32_t)i] : pv;")
# zero run
rep("        if (p >= 256u) { qn_put(w, 15, 4); qn_put(w, 0, 1); qn_put(w, 255, 8); p -= 256u; }\n        else if (p >= 4u) { qn_put(w, 15, 4); qn_put(w, 0, 1); qn_put(w, p - 1u, 8); p = 0; }\n        else { while (p) { qn_put(w, 0, 4); p--; } }",
    "        if (p >= 256u) { qn_cov[50]++; qn_put(w, 15, 4); qn_put(w, 0, 1); qn_put(w, 255, 8); p -= 256u; }\n        else if (p >= 4u) { qn_cov[49]++; qn_put(w, 15, 4); qn_put(w, 0, 1); qn_put(w, p - 1u, 8); p = 0; }\n        else { qn_cov[51]++; while (p) { qn_put(w, 0, 4); p--; } }")
rep("        if (n == 16u && ml == 0) { pending++; x += 16u; continue; }",
    "        if (n == 16u && ml == 0) { qn_cov[52]++; pending++; x += 16u; continue; }")
# row get
rep("            if (ext == 0u) {\n                uint32_t cm1, cnt, pv;",
    "            if (ext == 0u) {\n                qn_cov[53]++;\n                uint32_t cm1, cnt, pv;")
rep("                if (bt == 15u) {\n                    if (!gap8) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }",
    "                if (bt == 15u) {\n                    qn_cov[54]++;\n                    if (!gap8) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }")
# gamma
rep("static void qn_gamma_put(QnBW *w, uint32_t n) {\n    int k = qn_gamma_k(n);",
    "static void qn_gamma_put(QnBW *w, uint32_t n) {\n    int k = qn_gamma_k(n);\n    if (k >= 16) qn_cov[64]++;")
rep("    *out = (1u << k) | r;\n    return 1;\n}",
    "    if (k >= 16) qn_cov[65]++;\n    *out = (1u << k) | r;\n    return 1;\n}")
# qn_gap
rep("static unsigned qn_gap(QnBW *w, const uint8_t *u, int n) {\n    unsigned bits = 0;",
    "static unsigned qn_gap(QnBW *w, const uint8_t *u, int n) {\n    unsigned bits = 0;\n    if (w) qn_cov[66]++; else qn_cov[67]++;")
# yuv put
rep("                if (same) continue;",
    "                if (same) { qn_cov[60]++; continue; }")
rep("                if (i == pw) { kind = 2; v = cur[0]; }\n                else if (up && memcmp(cur, up, pw) == 0) kind = 1;",
    "                if (i == pw) { kind = 2; v = cur[0]; qn_cov[58]++; }\n                else if (up && memcmp(cur, up, pw) == 0) { kind = 1; qn_cov[57]++; }")
rep("                qn_put(w, 0, 1);\n            }\n            qn_row_put(w, cur, up, pw, rowrun);",
    "                qn_cov[59]++;\n                qn_put(w, 0, 1);\n            }\n            qn_row_put(w, cur, up, pw, rowrun);")
# yuv get
rep("                    if (p) { memcpy(cur, up, pw); y++; continue; }",
    "                    if (p) { qn_cov[63]++; memcpy(cur, up, pw); y++; continue; }")
rep("                if (p == 0) {\n                    if (!qn_row_get(br, cur, up, pw, rowrun)) return 0;\n                    y++; continue;\n                }",
    "                if (p == 0) {\n                    qn_cov[68]++;\n                    if (!qn_row_get(br, cur, up, pw, rowrun)) return 0;\n                    y++; continue;\n                }")
rep("                if (p == 0) {\n                    if (y == 0) { br->code = QOI_NEXT_ERR_PREFIX; return 0; }\n                    if (!qn_gamma_get(br, &n)) return 0;",
    "                if (p == 0) {\n                    qn_cov[61]++;\n                    if (y == 0) { br->code = QOI_NEXT_ERR_PREFIX; return 0; }\n                    if (!qn_gamma_get(br, &n)) return 0;")
rep("                if (!qn_get(br, 8, &v) || !qn_gamma_get(br, &n)) return 0;\n                if (n > ph - y) { br->code = QOI_NEXT_ERR_RUN; return 0; }",
    "                if (!qn_get(br, 8, &v) || !qn_gamma_get(br, &n)) return 0;\n                qn_cov[62]++;\n                if (n > ph - y) { br->code = QOI_NEXT_ERR_RUN; return 0; }")

rep("#endif /* QOI_NEXT_IMPLEMENTATION */",
    "void qn_cov_get(unsigned long long *out) { int i; for (i = 0; i < 96; i++) out[i] = qn_cov[i]; }\nvoid qn_cov_reset(void) { int i; for (i = 0; i < 96; i++) qn_cov[i] = 0; }\n#endif /* QOI_NEXT_IMPLEMENTATION */")

out = os.path.join(B, "instr")
os.makedirs(out, exist_ok=True)
with open(os.path.join(out, "qoi_next.h"), "w", encoding="utf-8", newline="\n") as f:
    f.write(src)
print("wrote", os.path.join(out, "qoi_next.h"), "bytes", len(src))
