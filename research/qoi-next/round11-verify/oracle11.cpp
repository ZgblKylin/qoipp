// verify11 independent oracle: RGBA/QOY/QNC2-ROW RUN cost re-computation.
// Written from REVIEW.md prose + FORMAT docs, without executing or copying rate.ps1.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

static inline int s8(int d) { d &= 255; if (d >= 128) d -= 256; return d; }
static inline int zig8(int d) { int v = s8(d); return v >= 0 ? 2 * v : -2 * v - 1; }
static inline int zigSigned(int d) { return d >= 0 ? 2 * d : -2 * d - 1; }
static inline int gammaBits(int n) { int k = 0; while (n > 1) { n >>= 1; k++; } return 2 * k + 1; }
static inline int widthForOr(int m) { if (m == 0) return 0; if (m < 4) return 2; if (m < 8) return 3; if (m < 16) return 4; if (m < 32) return 5; if (m < 64) return 6; if (m < 128) return 7; return 8; }
static inline long runBits(long n) { return (n / 256) * 13 + std::min<long>((n % 256) * 4, 13); }

// ---------------- QOY4 / QOY3 / alpha chunk byte estimator ----------------
struct QoyRes { long q4, q3, alpha; };
static QoyRes qoyEstimate(const uint8_t* p, int w, int h) {
    int cw = (w + 1) / 2, ch = (h + 1) / 2, wh = w * h, cc = cw * ch, off = wh + 2 * cc;
    int yl = 0, yr = 0, al = 255, ar = 255, uPrev = 0, vPrev = 0;
    int run3 = 0, run4 = 0;
    long t3 = 22, t4 = 22, at = 0;
    for (int by = 0; by < h; by += 2) {
        for (int bx = 0; bx < w; bx += 2) {
            int i = by * w + bx;
            int j = i + ((by + 1 < h) ? w : 0);
            int k = i + ((bx + 1 < w) ? 1 : 0);
            int l = j + k - i;
            int ci = wh + (by / 2) * cw + (bx / 2);
            int Y = std::max(std::max(zig8(p[i] - yl), zig8(p[j] - yr)), std::max(zig8(p[k] - p[i]), zig8(p[l] - p[j])));
            int U = zig8(p[ci] - uPrev), V = zig8(p[ci + cc] - vPrev);
            yl = p[k]; yr = p[l]; uPrev = p[ci]; vPrev = p[ci + cc];
            int a = p[off + i], b = p[off + j], c = p[off + k], d = p[off + l];
            int m = std::max(std::max(zig8(a - al), zig8(b - ar)), std::max(zig8(c - a), zig8(d - b)));
            int alpha = (a == b && b == c && c == d) ? (a == al ? 0 : 2) : (m < 4 ? 2 : (m < 16 ? 3 : 5));
            al = c; ar = d; t4 += alpha; at += alpha;
            if ((Y | U | V) == 0) {
                if (++run3 == 32770) run3 = 1;
                if (++run4 == 32770 || alpha != 0) run4 = 1;
                if (run3 <= 2 || run3 == 130) t3++;
                if (run4 <= 2 || run4 == 130) t4++;
            } else {
                run3 = run4 = 0;
                int len = (Y < 8 && U < 4 && V < 2) ? 2 : (Y < 16 && U < 8 && V < 8) ? 3 : (Y < 32 && U < 32 && V < 16) ? 4 : (Y < 64 && U < 64 && V < 64) ? 5 : (U < 64 && V < 32) ? 6 : 7;
                t3 += len; t4 += len;
            }
        }
    }
    return {t4, t3, at};
}

// ---------------- YUVA QNC2 ROW RUN (profile 0x0D) baseline + gap candidates ----------------
static int ghBits(const int* u, int n) {
    int m = 0, t14 = 0; long sums[6] = {0,0,0,0,0,0};
    for (int i = 0; i < n; i++) {
        int x = u[i]; m |= x;
        for (int k = 0; k < 6; k++) sums[k] += (x >> k);
        t14 += (x < 4) ? (x + 1) : 12;
    }
    int body = n * widthForOr(m);
    for (int k = 0; k < 6; k++) { int c = n * (1 + k) + (int)sums[k]; if (c < body) body = c; }
    if (t14 < body) body = t14;
    return 4 + body;
}
static void extraBits(const int* u, int n, int z[3]) {
    int gap = 0, rl = 0, m = 0, nz = 0, sub = 0, mask = 0;
    for (int i = 0; i < n; i++) {
        int x = u[i];
        if (x) { m |= x - 1; nz++; rl += gammaBits(gap + 1); gap = 0; } else gap++;
        if (i % 4 == 0) mask = 0;
        mask |= x;
        if (i % 4 == 3 || i == n - 1) sub += (mask == 0) ? 1 : 4 + (i % 4 + 1) * widthForOr(mask);
    }
    if (gap > 0) rl += gammaBits(gap + 1);
    z[0] = rl + 8 * nz;
    z[1] = rl + 3 + nz * widthForOr(m);
    z[2] = 1 + std::min(z[0], sub);
}
static long planeBits(const uint8_t* p, int pw, int ph, long save[3]) {
    long total = 0; save[0] = save[1] = save[2] = 0;
    for (int y = 0; y < ph; y++) {
        const uint8_t* row = p + (size_t)y * pw;
        bool same = y > 0 && std::memcmp(row, row - pw, pw) == 0;
        int q = 1; while (q < pw && row[q] == row[0]) q++;
        if (q == pw || same) {
            int n = 1;
            while (y + n < ph && std::memcmp(row, row + (size_t)n * pw, pw) == 0) n++;
            total += (q == pw ? 10 : 2) + gammaBits(n);
            y += n - 1;
            continue;
        }
        total += 1;
        long run = 0;
        const uint8_t* above = y > 0 ? row - pw : nullptr;
        for (int x = 0; x < pw; x += 16) {
            int len = std::min(16, pw - x);
            int uL[16], uU[16];
            // (s - pred) mod 256 interpreted as int8 before zigzag
            for (int i = 0, pr = (x == 0 ? 0 : row[x - 1]); i < len; i++) { int d = (row[x + i] - pr) & 255; if (d >= 128) d -= 256; uL[i] = zigSigned(d); pr = row[x + i]; }
            int HL = ghBits(uL, len);
            bool zero = true; for (int i = 0; i < len; i++) if (uL[i] != 0) zero = false;
            if (len == 16 && zero) { run++; continue; }
            total += runBits(run); run = 0;
            int alt = HL;
            if (y > 0) {
                for (int i = 0; i < len; i++) { int d = (row[x + i] - above[x + i]) & 255; if (d >= 128) d -= 256; uU[i] = zigSigned(d); }
                int HU = ghBits(uU, len);
                if (5 + HU < alt) alt = 5 + HU;
            }
            total += alt;
            int z[3]; extraBits(uL, len, z);
            if (y > 0) {
                int zu[3]; extraBits(uU, len, zu);
                for (int j = 0; j < 3; j++) { long val = 10 + std::min(z[j], zu[j]); long sv = (long)alt - val; if (sv > 0) save[j] += sv; }
            } else {
                for (int j = 0; j < 3; j++) { long val = 10 + z[j]; long sv = (long)alt - val; if (sv > 0) save[j] += sv; }
            }
        }
        total += runBits(run);
    }
    return total;
}

// ---------------- RGBA10 baseline and second-table / rehash estimator ----------------
struct RgbaRes { long bits[7]; long colors; };
static RgbaRes rgbaEstimate(const uint8_t* p, int w, int h) {
    long bits[7] = {0,0,0,0,0,0,0};
    int slot[64] = {0}; int prev = 0x000000FF;
    int h2[64] = {0}, hint[64] = {0}, small[64] = {0};
    int linear[256] = {0}; int wide[256] = {0}; int large[1024] = {0};
    std::unordered_set<uint32_t> colors; colors.reserve(70000);
    for (int y = 0; y < h; y++) {
        int lr = 0, lg = 0, lb = 0, la = 0; long run = 0;
        for (int x = 0; x < w; x += 8) {
            int n = std::min(8, w - x);
            int mr = 0, mg = 0, mb = 0, ma = 0;
            long base = 0, s256 = 0, s1024 = 0, sRe = 0, s64 = 0, sLin = 0, sNo17 = 0;
            const uint8_t* q = p + 4 * ((size_t)y * w + x);
            for (int k = 0; k < n; k++) {
                int r = q[4*k], g = q[4*k+1], b = q[4*k+2], a = q[4*k+3];
                mr |= zig8(r - g - lr); mg |= zig8(g - lg); mb |= zig8(b - g - lb); ma |= zig8(a - la);
                lr = r - g; lg = g; lb = b - g; la = a;
                uint32_t v = ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)b << 8) | (uint32_t)a;
                if (colors.size() < 65536) colors.insert(v);
                if ((int)v == prev) continue;
                int kslot = (3*r + 5*g + 7*b + 11*a) & 63;
                int dr = s8(r - (prev >> 24));
                int dg = s8(g - ((prev >> 16) & 255));
                int db = s8(b - ((prev >> 8) & 255));
                int da = s8(a - (prev & 255));
                int literal;
                if (da != 0) literal = 5;
                else if (dr >= -2 && dr < 2 && dg >= -2 && dg < 2 && db >= -2 && db < 2) literal = 1;
                else if (dg >= -32 && dg < 32 && s8(dr - dg) >= -8 && s8(dr - dg) < 8 && s8(db - dg) >= -8 && s8(db - dg) < 8) literal = 2;
                else literal = 4;
                int bytes = (slot[kslot] == (int)v) ? 1 : literal;
                uint32_t key = ((uint32_t)v * 2654435761u) >> 22;
                int price = bytes * 8;
                int rgbKey = (3*r + 5*g + 7*b) & 63;
                if (bytes == 5 && (slot[hint[rgbKey]] >> 8) == ((int)v >> 8)) price = 17;
                base += price;
                if (wide[key >> 2] == (int)v) s256 += std::max(0, price - 12);
                if (large[key] == (int)v) s1024 += std::max(0, price - 14);
                int rehash = (small[key >> 4] == (int)v) ? 8 : ((literal == 5 && (small[h2[rgbKey]] >> 8) == ((int)v >> 8)) ? 17 : literal * 8);
                sRe += price - rehash;
                h2[rgbKey] = (int)(key >> 4);
                if (small[key >> 4] == (int)v) s64 += std::max(0, price - 10);
                int linearKey = (3*r + 5*g + 7*b + 11*a) & 255;
                if (linear[linearKey] == (int)v) sLin += std::max(0, price - 12);
                sNo17 += price - ((wide[key >> 2] == (int)v) ? std::min(12, bytes * 8) : bytes * 8);
                wide[key >> 2] = large[key] = small[key >> 4] = linear[linearKey] = (int)v;
                hint[rgbKey] = kslot; slot[kslot] = (int)v; prev = (int)v;
            }
            if (n < 8) {
                bits[0] += n + base; bits[1] += n + base - s256; bits[2] += n + base - s1024; bits[3] += n + base - sRe;
                bits[4] += n + base - s64; bits[5] += n + base - sLin; bits[6] += n + base - sNo17;
                continue;
            }
            if (base == 0) {
                if (run % 256 == 0) for (int j = 0; j < 7; j++) bits[j] += 10;
                run++;
                continue;
            }
            run = 0;
            long gw = 13 + 8 * (widthForOr(mr) + widthForOr(mg) + widthForOr(mb) + widthForOr(ma));
            if (y != 0 && w <= 12288 && std::memcmp(q, q - (size_t)4 * w, 32) == 0) gw = 3;
            bits[0] += std::min<long>(gw, 11 + base);
            bits[1] += std::min<long>(gw, 11 + base - s256);
            bits[2] += std::min<long>(gw, 11 + base - s1024);
            bits[3] += std::min<long>(gw, 11 + base - sRe);
            bits[4] += std::min<long>(gw, 11 + base - s64);
            bits[5] += std::min<long>(gw, 11 + base - sLin);
            bits[6] += std::min<long>(gw, 11 + base - sNo17);
        }
    }
    RgbaRes r; for (int j = 0; j < 7; j++) r.bits[j] = bits[j]; r.colors = (long)colors.size(); return r;
}

// ---------------- standard QOI RGBA encoder (length cross-check column) ----------------
static long qoiBytes(const uint8_t* p, int w, int h) {
    long out = 14;
    uint8_t index[64][4]; std::memset(index, 0, sizeof(index));
    uint8_t pr = 0, pg = 0, pb = 0, pa = 255; int run = 0; size_t wh = (size_t)w * h;
    for (size_t i = 0; i < wh; i++) {
        uint8_t r = p[4*i], g = p[4*i+1], b = p[4*i+2], a = p[4*i+3];
        if (r == pr && g == pg && b == pb && a == pa) {
            run++;
            if (run == 62 || i == wh - 1) { out += 1; run = 0; }
        } else {
            if (run > 0) { out += 1; run = 0; }
            int hash = (r * 3 + g * 5 + b * 7 + a * 11) & 63;
            if (index[hash][0] == r && index[hash][1] == g && index[hash][2] == b && index[hash][3] == a) out += 1;
            else {
                index[hash][0] = r; index[hash][1] = g; index[hash][2] = b; index[hash][3] = a;
                if (a == pa) {
                    int dr = s8(r - pr), dg = s8(g - pg), db = s8(b - pb);
                    if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) out += 1;
                    else if (dg >= -32 && dg <= 31 && s8(dr - dg) >= -8 && s8(dr - dg) <= 7 && s8(db - dg) >= -8 && s8(db - dg) <= 7) out += 2;
                    else out += 4;
                } else out += 5;
            }
            pr = r; pg = g; pb = b; pa = a;
        }
    }
    out += 8; return out;
}

static uint8_t* readFile(const char* path, size_t* len) {
    FILE* f = std::fopen(path, "rb"); if (!f) { std::fprintf(stderr, "cannot open %s\n", path); std::exit(2); }
    std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
    uint8_t* b = (uint8_t*)std::malloc((size_t)n); if (n && std::fread(b, 1, (size_t)n, f) != (size_t)n) { std::fprintf(stderr, "read fail %s\n", path); std::exit(2); }
    std::fclose(f); *len = (size_t)n; return b;
}
static int ulebCost(int v) { return v < 128 ? 1 : v < 16384 ? 2 : 3; }

int main(int argc, char** argv) {
    if (argc != 3) { std::fprintf(stderr, "usage: oracle11 items.tsv out.csv\n"); return 2; }
    FILE* in = std::fopen(argv[1], "rb"); if (!in) { std::perror("items"); return 2; }
    FILE* out = std::fopen(argv[2], "wb"); if (!out) { std::perror("out"); return 2; }
    std::fprintf(out, "item,group,w,h,qoy4,qoy3,qoyAbytes,Ybits,Ubits,Vbits,Abits,yuva,qoi4,rgba,cache256,cache1024,rehash64,colorsCapped,A_gap8,A_packed,A_hybrid,all_gap8,all_packed,all_hybrid,cache64,cache256linear,cache256_no17,rgba_bits,cache64_bits,cache256_bits,cache1024_bits,rehash64_bits,cache256linear_bits,cache256_no17_bits,A_gap8_bits,A_packed_bits,A_hybrid_bits,all_gap8_bits,all_packed_bits,all_hybrid_bits,yuva_bits\n");
    char line[4096];
    if (!std::fgets(line, sizeof(line), in)) return 2; // header
    while (std::fgets(line, sizeof(line), in)) {
        char* cols[6]; char* s = line; for (int i = 0; i < 6; i++) { cols[i] = s; char* t = std::strchr(s, '\t'); if (i < 5) { if (!t) { std::fprintf(stderr, "bad manifest line\n"); return 2; } *t = 0; s = t + 1; } }
        char* nl = std::strpbrk(cols[5], "\r\n"); if (nl) *nl = 0;
        const char* id = cols[0], *group = cols[1]; int w = std::atoi(cols[2]), h = std::atoi(cols[3]);
        size_t rn = 0, yn = 0; uint8_t* rgba = readFile(cols[4], &rn); uint8_t* yuva = readFile(cols[5], &yn);
        int cw = (w + 1) / 2, ch = (h + 1) / 2; long wh = (long)w * h, cc = (long)cw * ch;
        if ((long)rn != 4 * wh || (long)yn != 2 * wh + 2 * cc) { std::fprintf(stderr, "raw size mismatch %s\n", id); return 2; }
        QoyRes q = qoyEstimate(yuva, w, h);
        long zy[3], zu[3], zv[3], za[3];
        long Yb = planeBits(yuva, w, h, zy);
        long Ub = planeBits(yuva + wh, cw, ch, zu);
        long Vb = planeBits(yuva + wh + cc, cw, ch, zv);
        long Ab = planeBits(yuva + wh + 2 * cc, w, h, za);
        long total = Yb + Ub + Vb + Ab;
        int hdr = 7 + (w >= 128) + (h >= 128);
        auto bytesOf = [hdr](long bits) { return hdr + (bits + 7) / 8 + 4; };
        RgbaRes rr = rgbaEstimate(rgba, w, h);
        long qoi = qoiBytes(rgba, w, h);
        if (std::getenv("ORACLE_DEBUG") && std::strcmp(id, "real_icon_answer") == 0) {
            std::fprintf(stderr, "DEBUG %s: Yb=%ld saveY=%ld,%ld,%ld Ub=%ld saveU=%ld,%ld,%ld Vb=%ld saveV=%ld,%ld,%ld Ab=%ld saveA=%ld,%ld,%ld total=%ld\n", id, Yb, zy[0],zy[1],zy[2], Ub, zu[0],zu[1],zu[2], Vb, zv[0],zv[1],zv[2], Ab, za[0],za[1],za[2], total);
        }
        std::fprintf(out, "%s,%s,%d,%d,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,", id, group, w, h, q.q4, q.q3, q.alpha, Yb, Ub, Vb, Ab, bytesOf(total), qoi, bytesOf(rr.bits[0]), bytesOf(rr.bits[1]), bytesOf(rr.bits[2]), bytesOf(rr.bits[3]), rr.colors, bytesOf(total - za[0]), bytesOf(total - za[1]), bytesOf(total - za[2]), bytesOf(total - za[0] - zy[0] - zu[0] - zv[0]), bytesOf(total - za[1] - zy[1] - zu[1] - zv[1]), bytesOf(total - za[2] - zy[2] - zu[2] - zv[2]), bytesOf(rr.bits[4]), bytesOf(rr.bits[5]), bytesOf(rr.bits[6]));
        std::fprintf(out, "%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld\n", rr.bits[0], rr.bits[4], rr.bits[1], rr.bits[2], rr.bits[3], rr.bits[5], rr.bits[6], total - za[0], total - za[1], total - za[2], total - za[0] - zy[0] - zu[0] - zv[0], total - za[1] - zy[1] - zu[1] - zv[1], total - za[2] - zy[2] - zu[2] - zv[2], total);
        std::free(rgba); std::free(yuva);
    }
    std::fclose(in); std::fclose(out); return 0;
}