// Round-8 holdout estimator: exact port of review-rate7/rgb.ps1 (maskUp family) and review-rate7/i420.ps1 (block-level UP family).
// Reads a TSV (id,category,group,layout,width,height,pixels,raw_path,...), reads local raw only, writes one CSV row per rgb24/i420 stream.
// No upstream baseline is read here; ref_est for rgb24 is this port's QOI byte count (cross-checked against holdout baseline QOI).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

static int W(int v) { return v == 0 ? 0 : v < 4 ? 2 : v < 8 ? 3 : v < 16 ? 4 : v < 32 ? 5 : v < 64 ? 6 : v < 128 ? 7 : 8; }
static int Z(int v) { v = (int8_t)v; return (v << 1) ^ (v >> 31); }
static long long B(long long bits) { return 32 + ((bits + 7) >> 3); }

struct RgbRes {
    long long px = 0, qoi = 0, gw = 0, eq = 0, vlong = 0, near = 0, sameUp = 0, idx = 0;
    long long run = 0, noidx = 0, mask = 0, c64 = 0, c2k = 0, mix = 0;
    long long flat = 0, flatbits = 0, sparse = 0, spbits = 0, dense = 0, debits = 0;
    long long mix64 = 0, mix256 = 0, mix512 = 0, noIdxCopy = 0, maskUp = 0, noRun = 0;
};

static RgbRes scan_rgb(const std::vector<uint8_t>& p, int w, int h) {
    if ((long long)p.size() != (long long)w * h * 3) { std::fprintf(stderr, "bad rgb size\n"); std::exit(1); }
    int color[64]; std::fill(color, color + 64, -1);
    int hist[16384], num[16384]; std::fill(hist, hist + 16384, -1); std::fill(num, num + 16384, -1);
    long long qoi = 22, repeats = 0, near = 0, veryLong = 0, sameUp = 0, hits = 0, gw = 0;
    long long rl = 0, mask = 0, c64 = 0, c2k = 0, both = 0, noidx = 0;
    int prev = 0, run = 0;
    long long pos = 0; int seq = 0;
    long long cat[9] = {0};
    long long lite = 0, mid = 0, med = 0, noIndexCopy = 0, upOnly = 0, large_no_run = 0;
    const size_t n = p.size();
    for (int y = 0; y < h; ++y) {
        int leftR = 0, leftG = 0, leftB = 0, reps = 0;
        for (int x = 0; x < w; x += 8) {
            int count = std::min(8, w - x), a = 0, b = 0, c = 0, changes = 0, pxbits = 0, plain = 0;
            long long start = pos;
            uint32_t hash = 2166136261u;
            for (int k = 0; k < count; ++k) {
                if (pos + 2 >= (long long)n) { std::fprintf(stderr, "rgb overrun\n"); std::exit(1); }
                int r = p[pos], g = p[pos + 1], bl = p[pos + 2], v = (r << 16) | (g << 8) | bl;
                int dr = r - (prev >> 16), dg = g - ((prev >> 8) & 255), db = bl - (prev & 255);
                if (y != 0 && p[pos - 3 * w] == r && p[pos + 1 - 3 * w] == g && p[pos + 2 - 3 * w] == bl) sameUp++;
                hash = (hash ^ (uint32_t)v) * 16777619u; pos += 3;
                a |= Z(r - g - leftR); b |= Z(g - leftG); c |= Z(bl - g - leftB);
                leftR = r - g; leftG = g; leftB = bl - g;
                if (v == prev) { run++; repeats++; continue; }
                if (std::abs(dr) <= 3 && std::abs(dg) <= 3 && std::abs(db) <= 3) near++;
                qoi += (run + 61) / 62; if (run > 62) veryLong += run; run = 0; changes++;
                int slot = (3 * r + 5 * g + 7 * bl + 11 * 255) & 63;
                int8_t dr8 = (int8_t)dr, dg8 = (int8_t)dg, db8 = (int8_t)db;
                int bytes = (dr8 >= -2 && dr8 <= 1 && dg8 >= -2 && dg8 <= 1 && db8 >= -2 && db8 <= 1) ? 1 :
                    (dg8 >= -32 && dg8 < 32 && (int8_t)((int)dr8 - (int)dg8) >= -8 && (int8_t)((int)dr8 - (int)dg8) < 8 &&
                     (int8_t)((int)db8 - (int)dg8) >= -8 && (int8_t)((int)db8 - (int)dg8) < 8) ? 2 : 4;
                plain += bytes * 8;
                if (color[slot] == v) { bytes = 1; hits++; } color[slot] = v; prev = v; pxbits += bytes * 8; qoi += bytes;
            }
            if (count < 8) {
                long long bits = count * 24;
                gw += bits; rl += bits; mask += bits; c64 += bits; c2k += bits; both += bits; noidx += bits;
                lite += bits; mid += bits; med += bits; noIndexCopy += bits; upOnly += bits; large_no_run += bits; continue;
            }
            int val = 9 + 8 * (W(a) + W(b) + W(c));
            gw += val;
            int ix = (int)((hash ^ (hash >> 16)) & 16383);
            int old = hist[ix], dist = seq - num[ix]; hist[ix] = (int)start; num[ix] = seq++;
            if (changes == 0) {
                if (reps % 256 == 0) { rl += 10; mask += 10; c64 += 10; c2k += 10; both += 10; noidx += 10; lite += 10; mid += 10; med += 10; noIndexCopy += 10; upOnly += 10; }
                reps++;
                large_no_run += std::min(val + 1, 11);
            } else {
                reps = 0;
                if (old < 0 || dist > 2048 || std::memcmp(&p[start], &p[old], 24) != 0) dist = 0x7fffffff;
                int cost = val + 1, m = std::min(cost, 11 + pxbits), small = dist <= 64 ? 9 : cost, large = dist <= 2048 ? 14 : cost;
                rl += cost; mask += m; noidx += std::min(cost, 11 + plain); c64 += std::min(cost, small); c2k += std::min(cost, large);
                both += std::min(m, large); lite += std::min(m, small); mid += std::min(m, dist <= 256 ? 11 : cost);
                med += std::min(m, dist <= 512 ? 12 : cost); noIndexCopy += std::min(std::min(cost, 11 + plain), large);
                upOnly += (y > 0 && w * 3 <= 49152 && std::memcmp(&p[start], &p[start - w * 3], 24) == 0) ? 3 : m;
                large_no_run += std::min(m, large);
            }
            int ci = changes == 0 ? 0 : changes <= 2 ? 3 : 6;
            cat[ci]++; cat[ci + 1] += val; cat[ci + 2] += pxbits;
        }
    }
    qoi += (run + 61) / 62; if (run > 62) veryLong += run;
    RgbRes r;
    r.px = (long long)w * h; r.qoi = qoi; r.gw = B(gw); r.eq = repeats; r.vlong = veryLong; r.near = near; r.sameUp = sameUp; r.idx = hits;
    r.run = B(rl); r.noidx = B(noidx); r.mask = B(mask); r.c64 = B(c64); r.c2k = B(c2k); r.mix = B(both);
    r.flat = cat[0]; r.flatbits = cat[1]; r.sparse = cat[3]; r.spbits = cat[4]; r.dense = cat[6]; r.debits = cat[7];
    r.mix64 = B(lite); r.mix256 = B(mid); r.mix512 = B(med); r.noIdxCopy = B(noIndexCopy); r.maskUp = B(upOnly); r.noRun = B(large_no_run);
    return r;
}

// ---- i420 (review-rate7/i420.ps1 CheckY7) ----
static int H16(int m, int a, int b, int c, int d, int e, int f, int g) {
    return 4 + std::min(std::min(std::min(a + 16, b + 32), std::min(c + 48, d + 64)),
                        std::min(std::min(e + 80, f + 96), std::min(g + 112, 16 * W(m))));
}
static int RunCost(int n) { return (n / 256) * 13 + std::min((n % 256) * 4, 13); }
static int SpanCost(int n) { return 17 * (n / 256) + std::min(17, 9 * (n % 256)); }
static void plane(const std::vector<uint8_t>& data, long long pos0, int w, int h, long long res[5]) {
    long long pos = pos0;
    for (int y = 0; y < h; ++y) {
        int prev = 0, n = 0, above = 0;
        for (int x = 0; x < w; x += 16) {
            int rem = std::min(w - x, 16);
            int m = 0, a = 0, b = 0, c = 0, d = 0, e = 0, f = 0, g = 0;
            int M = 0, A = 0, Bv = 0, C = 0, D = 0, E = 0, F = 0, G = 0;
            for (int j = 0; j < rem; ++j) {
                int s = data[pos], v = Z(s - prev), u = y > 0 ? Z(s - data[pos - w]) : v;
                pos++; prev = s;
                m |= v; a += v; b += v >> 1; c += v >> 2; d += v >> 3; e += v >> 4; f += v >> 5; g += v >> 6;
                M |= u; A += u; Bv += u >> 1; C += u >> 2; D += u >> 3; E += u >> 4; F += u >> 5; G += u >> 6;
            }
            int l = rem == 16 ? H16(m, a, b, c, d, e, f, g) : 8 * rem;
            int up = rem == 16 ? H16(M, A, Bv, C, D, E, F, G) : 8 * rem;
            res[0] += l;
            if (rem == 16 && m == 0) { res[4] += SpanCost(above); above = 0; n++; continue; }
            int r = RunCost(n); n = 0; res[4] += r;
            if (rem == 16 && M == 0) above++;
            else { res[4] += SpanCost(above) + std::min(l, up + 5); above = 0; }
            res[1] += r + l;
            res[2] += r + std::min(l, up + 5);
            res[3] += r + std::min(l, rem == 16 && M == 0 ? 5 : l);
        }
        res[4] += SpanCost(above);
        for (int i = 1; i <= 4; ++i) res[i] += RunCost(n);
    }
}
struct YRes { long long gh16 = 0, run = 0, up = 0, copy = 0, spanBits = 0, span = 0; };
static YRes scan_i420(const std::vector<uint8_t>& p, int w, int h) {
    int cw = (w + 1) / 2, ch = (h + 1) / 2;
    if ((long long)p.size() != (long long)w * h + 2LL * cw * ch) { std::fprintf(stderr, "bad i420 size\n"); std::exit(1); }
    long long s[5] = {0, 0, 0, 0, 0};
    plane(p, 0, w, h, s); plane(p, (long long)w * h, cw, ch, s); plane(p, (long long)w * h + (long long)cw * ch, cw, ch, s);
    YRes r;
    // i420.csv mapping: gh16=B(res[0]) LEFT-only GH16, run=B(res[1]) run+LEFT, up=B(res[2]) run+per-block UP,
    // copy=B(res[3]) run+exact-copy-only, spanBits=res[4] raw bits, span=32+ceil(res[4]/8). w8 column is from rate8 results, not this port.
    r.gh16 = B(s[0]); r.run = B(s[1]); r.up = B(s[2]); r.copy = B(s[3]); r.spanBits = s[4]; r.span = 32 + (long long)((s[4] + 7) / 8);
    return r;
}

static std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) { std::fprintf(stderr, "cannot open %s\n", path.c_str()); std::exit(1); }
    in.seekg(0, std::ios::end); std::streamoff sz = in.tellg(); in.seekg(0);
    std::vector<uint8_t> v((size_t)sz);
    if (sz > 0) in.read((char*)v.data(), sz);
    return v;
}
static std::vector<std::string> split_tab(const std::string& s) {
    std::vector<std::string> out; std::string t; std::istringstream is(s);
    while (std::getline(is, t, '\t')) out.push_back(t);
    if (!s.empty() && s.back() == '\t') out.push_back("");
    return out;
}

int main(int argc, char** argv) {
    std::string tsv, out;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--tsv" && i + 1 < argc) tsv = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else { std::fprintf(stderr, "usage: %s --tsv streams.tsv --out estimates.csv\n", argv[0]); return 2; }
    }
    if (tsv.empty() || out.empty()) { std::fprintf(stderr, "missing --tsv/--out\n"); return 2; }
    std::ifstream in(tsv.c_str()); if (!in) { std::fprintf(stderr, "cannot open tsv\n"); return 1; }
    FILE* fo = std::fopen(out.c_str(), "w"); if (!fo) { std::fprintf(stderr, "cannot create out\n"); return 1; }
    std::fprintf(fo, "id,category,group,layout,width,height,pixels,ref_est,rgb_gw,rgb_eq,rgb_long,rgb_near,rgb_sameUp,rgb_idx,rgb_run,rgb_noidx,rgb_mask,rgb_c64,rgb_c2k,rgb_mix,rgb_flat,rgb_flatbits,rgb_sparse,rgb_spbits,rgb_dense,rgb_debits,rgb_mix64,rgb_mix256,rgb_mix512,rgb_noIdxCopy,rgb_maskUp,rgb_noRun,i420_w8,i420_gh16,i420_run,i420_up,i420_copy,i420_spanBits,i420_span\n");
    std::string line; bool header = true; long long nrgb = 0, ni420 = 0, skipped = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        auto f = split_tab(line);
        if (header) { header = false; if (!f.empty() && f[0] == "id") continue; }
        if (f.size() < 8) { std::fprintf(stderr, "bad tsv\n"); return 1; }
        std::string id = f[0], category = f[1], group = f[2], layout = f[3];
        int w = std::atoi(f[4].c_str()), h = std::atoi(f[5].c_str());
        long long px = std::atoll(f[6].c_str());
        std::string path = f[7];
        if (layout == "nv12") { skipped++; continue; }
        std::vector<uint8_t> raw = read_file(path);
        std::vector<std::string> fld(39);
        fld[0] = id; fld[1] = category; fld[2] = group; fld[3] = layout;
        fld[4] = std::to_string(w); fld[5] = std::to_string(h); fld[6] = std::to_string(px);
        if (layout == "rgb24") {
            RgbRes r = scan_rgb(raw, w, h);
            if (r.px != px) { std::fprintf(stderr, "pixel mismatch %s\n", id.c_str()); return 1; }
            long long rv[24] = {r.qoi, r.gw, r.eq, r.vlong, r.near, r.sameUp, r.idx, r.run, r.noidx, r.mask, r.c64, r.c2k, r.mix,
                r.flat, r.flatbits, r.sparse, r.spbits, r.dense, r.debits, r.mix64, r.mix256, r.mix512, r.noIdxCopy, r.maskUp};
            for (int j = 0; j < 24; ++j) fld[7 + j] = std::to_string(rv[j]);
            fld[31] = std::to_string(r.noRun);
            nrgb++;
        } else if (layout == "i420") {
            YRes r = scan_i420(raw, w, h);
            fld[33] = std::to_string(r.gh16); fld[34] = std::to_string(r.run); fld[35] = std::to_string(r.up);
            fld[36] = std::to_string(r.copy); fld[37] = std::to_string(r.spanBits); fld[38] = std::to_string(r.span);
            ni420++;
        } else { std::fprintf(stderr, "unknown layout %s\n", layout.c_str()); return 1; }
        for (int j = 0; j < 39; ++j) std::fprintf(fo, "%s%s", j ? "," : "", fld[j].c_str());
        std::fprintf(fo, "\n");
    }
    std::fclose(fo);
    std::printf("[estimator] rgb24=%lld i420=%lld nv12_skipped=%lld -> %s\n", nrgb, ni420, skipped, out.c_str());
    return 0;
}
