// 第八轮独立复核：按 review-rate7/REVIEW.md 的文字口径独立重写
// RGB maskUp 与 I420 up 估算器（不调用、不复制 rgb.ps1 / i420.ps1）。
// 仅用于离线估算核对；实际码流验证见 round8-verify 下的独立解码器。
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
using namespace std;

static inline unsigned zig8(int d) {
    int s = (int)(int8_t)(uint8_t)d;
    return (unsigned)(s >= 0 ? (s << 1) : ((-s << 1) - 1));
}

static inline int widthOf(unsigned v) {
    if (v == 0) return 0;
    if (v < 4) return 2;
    if (v < 8) return 3;
    if (v < 16) return 4;
    if (v < 32) return 5;
    if (v < 64) return 6;
    if (v < 128) return 7;
    return 8;
}

struct RgbOut {
    long long bits = 0, ref = 0;
    long long nGroup = 0, nShortTail = 0, nGw = 0, nMask = 0, nUp = 0;
    long long nRunBlocks = 0, nRunSegments = 0;
    long long shortTailBits = 0, gwBits = 0, maskBits = 0, upBits = 0, runBits = 0;
};

// RGB24 行主序；8 个完整像素为一组。仅复核 maskUp 方案（GW8 / RUN / mask / COPY_UP）。
static RgbOut scanRgbMaskUp(const vector<uint8_t>& p, int w, int h) {
    RgbOut R;
    const size_t stride = (size_t)w * 3;
    if (p.size() != stride * (size_t)h) { fprintf(stderr, "rgb size mismatch\n"); exit(2); }
    int color[64];
    for (int i = 0; i < 64; ++i) color[i] = -1;
    unsigned prev = 0;
    long long qoi = 22; // 14 B 头 + 8 B 尾
    long long run = 0;  // 原版 QOI 的 RUN 长度（跨行延续）
    const bool upAllowed = (w * 3 <= 49152);
    for (int y = 0; y < h; ++y) {
        int leftR = 0, leftG = 0, leftB = 0;
        long long reps = 0; // 连续的全同前像素完整组数（行末断开）
        for (int x = 0; x < w; x += 8) {
            int count = min(8, w - x);
            unsigned gR = 0, gG = 0, gB = 0;
            int changes = 0;
            long long pxBits = 0;
            const uint8_t* base = &p[(size_t)y * stride + (size_t)x * 3];
            for (int k = 0; k < count; ++k) {
                const uint8_t* q = base + 3 * k;
                int r = q[0], g = q[1], b = q[2];
                unsigned v = (unsigned)((r << 16) | (g << 8) | b);
                int dr = r - (int)((prev >> 16) & 255);
                int dg = g - (int)((prev >> 8) & 255);
                int db = b - (int)(prev & 255);
                gR |= zig8((r - g) - leftR);
                gG |= zig8(g - leftG);
                gB |= zig8((b - g) - leftB);
                leftR = r - g; leftG = g; leftB = b - g;
                if (v == prev) { ++run; continue; }
                qoi += (run + 61) / 62; run = 0;
                ++changes;
                int slot = (3 * r + 5 * g + 7 * b + 11 * 255) & 63;
                int bytes;
                int rdr = (int8_t)(uint8_t)dr, rdg = (int8_t)(uint8_t)dg, rdb = (int8_t)(uint8_t)db;
                if (rdr >= -2 && rdr <= 1 && rdg >= -2 && rdg <= 1 && rdb >= -2 && rdb <= 1) bytes = 1;
                else {
                    int vgr = (int8_t)(uint8_t)(rdr - rdg);
                    int vgb = (int8_t)(uint8_t)(rdb - rdg);
                    if (rdg >= -32 && rdg <= 31 && vgr >= -8 && vgr <= 7 && vgb >= -8 && vgb <= 7) bytes = 2;
                    else bytes = 4;
                }
                if (color[slot] == (int)v) bytes = 1;
                color[slot] = (int)v;
                prev = v;
                pxBits += 8LL * bytes;
                qoi += bytes;
            }
            if (count < 8) {
                long long b = 24LL * count;
                R.bits += b; R.shortTailBits += b; ++R.nShortTail;
                continue;
            }
            ++R.nGroup;
            long long gw = 1 + 9 + 8LL * (widthOf(gR) + widthOf(gG) + widthOf(gB));
            if (changes == 0) {
                if (reps % 256 == 0) { R.bits += 10; R.runBits += 10; ++R.nRunSegments; }
                ++reps; ++R.nRunBlocks;
                continue;
            }
            reps = 0;
            if (y > 0 && upAllowed && memcmp(base, base - stride, 24) == 0) {
                R.bits += 3; R.upBits += 3; ++R.nUp;
            } else if (11 + pxBits < gw) {
                R.bits += 11 + pxBits; R.maskBits += 11 + pxBits; ++R.nMask;
            } else {
                R.bits += gw; R.gwBits += gw; ++R.nGw;
            }
        }
    }
    qoi += (run + 61) / 62;
    R.ref = qoi;
    return R;
}

static inline int H16(unsigned m, const unsigned s[7]) {
    int best = 16 * widthOf(m);
    for (int k = 0; k <= 6; ++k) {
        int r = 16 * (1 + k) + (int)s[k];
        if (r < best) best = r;
    }
    return 4 + best;
}
static inline long long runCost(long long n) { return (n / 256) * 13 + min((n % 256) * 4, 13LL); }
static inline long long spanCost(long long n) { return 17 * (n / 256) + min(17LL, 9LL * (n % 256)); }

struct YuvOut {
    long long bits[5] = {0, 0, 0, 0, 0}; // gh16 / run / up / copy / spanBits
    long long nLeft = 0, nUp = 0, nCopy = 0, nZeroBlocks = 0, nShortTail = 0, nSpanBlocks = 0;
};

static void scanPlane(const vector<uint8_t>& p, size_t& pos, int w, int h, YuvOut& R) {
    for (int y = 0; y < h; ++y) {
        int prev = 0;
        long long n = 0, above = 0;
        for (int x = 0; x < w; x += 16) {
            int rem = min(w - x, 16);
            unsigned lv = 0, uv = 0;
            unsigned ls[7] = {0, 0, 0, 0, 0, 0, 0};
            unsigned us[7] = {0, 0, 0, 0, 0, 0, 0};
            for (int j = 0; j < rem; ++j) {
                int s = p[pos];
                unsigned v = zig8(s - prev);
                unsigned u = (y > 0) ? zig8(s - p[pos - (size_t)w]) : v;
                prev = s; ++pos;
                lv |= v; uv |= u;
                for (int k = 0; k <= 6; ++k) { ls[k] += v >> k; us[k] += u >> k; }
            }
            long long l = (rem == 16) ? H16(lv, ls) : 8LL * rem;
            long long up = (rem == 16) ? H16(uv, us) : 8LL * rem;
            R.bits[0] += l;
            if (rem < 16) ++R.nShortTail;
            if (rem == 16 && lv == 0) {
                R.bits[4] += spanCost(above); above = 0; ++n; ++R.nZeroBlocks;
                continue;
            }
            long long r = runCost(n); n = 0;
            R.bits[4] += r;
            if (rem == 16 && uv == 0) { ++above; ++R.nSpanBlocks; }
            else { R.bits[4] += spanCost(above) + min(l, up + 5); above = 0; }
            R.bits[1] += r + l;
            if (rem == 16 && l > up + 5) { R.bits[2] += r + up + 5; ++R.nUp; }
            else { R.bits[2] += r + l; ++R.nLeft; }
            if (rem == 16 && uv == 0) { R.bits[3] += r + 5; ++R.nCopy; }
            else { R.bits[3] += r + l; }
        }
        R.bits[4] += spanCost(above);
        for (int i = 1; i <= 4; ++i) R.bits[i] += runCost(n);
    }
}

static YuvOut scanI420Up(const vector<uint8_t>& p, int w, int h) {
    YuvOut R;
    int cw = (w + 1) / 2, ch = (h + 1) / 2;
    if (p.size() != (size_t)w * h + 2ULL * cw * ch) { fprintf(stderr, "i420 size mismatch\n"); exit(2); }
    size_t pos = 0;
    scanPlane(p, pos, w, h, R);
    scanPlane(p, pos, cw, ch, R);
    scanPlane(p, pos, cw, ch, R);
    return R;
}

static inline long long toBytes(long long bits) { return 32 + (bits + 7) / 8; }

static vector<uint8_t> readFile(const string& path) {
    ifstream f(path, ios::binary);
    if (!f) { fprintf(stderr, "cannot open %s\n", path.c_str()); exit(2); }
    f.seekg(0, ios::end); long long n = f.tellg(); f.seekg(0, ios::beg);
    vector<uint8_t> d((size_t)n);
    if (n > 0 && !f.read((char*)d.data(), n)) { fprintf(stderr, "read fail %s\n", path.c_str()); exit(2); }
    return d;
}

int main(int argc, char** argv) {
    if (argc != 2) { fprintf(stderr, "usage: %s manifest.tsv\n", argv[0]); return 2; }
    ifstream mf(argv[1]);
    if (!mf) { fprintf(stderr, "cannot open manifest\n"); return 2; }
    string line;
    while (getline(mf, line)) {
        if (line.empty()) continue;
        vector<string> cols; size_t s = 0;
        while (true) { size_t t = line.find('\t', s); if (t == string::npos) { cols.push_back(line.substr(s)); break; } cols.push_back(line.substr(s, t - s)); s = t + 1; }
        if (cols.size() != 5) { fprintf(stderr, "bad manifest line\n"); return 2; }
        const string& kind = cols[0]; const string& id = cols[1];
        int w = stoi(cols[2]), h = stoi(cols[3]); const string& path = cols[4];
        vector<uint8_t> p = readFile(path);
        if (kind == "rgb") {
            RgbOut R = scanRgbMaskUp(p, w, h);
            long long bytes = toBytes(R.bits);
            printf("%s,%s,%d,%d,%lld,%lld,%lld,%lld,%d,%.9f,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld\n",
                   kind.c_str(), id.c_str(), w, h, R.ref, bytes, R.bits, bytes - R.ref, bytes < R.ref ? 1 : 0,
                   (double)bytes / (double)R.ref, R.nGroup, R.nGw, R.nMask, R.nUp, R.nRunBlocks, R.nRunSegments,
                   R.nShortTail, R.shortTailBits, R.gwBits, R.maskBits, R.upBits, R.runBits);
        } else if (kind == "i420") {
            YuvOut R = scanI420Up(p, w, h);
            long long gh16 = toBytes(R.bits[0]), run = toBytes(R.bits[1]), up = toBytes(R.bits[2]);
            long long copy = toBytes(R.bits[3]), sb = toBytes(R.bits[4]);
            printf("%s,%s,%d,%d,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld\n",
                   kind.c_str(), id.c_str(), w, h, gh16, run, up, copy, sb, sb,
                   R.bits[0], R.bits[1], R.bits[2], R.bits[3], R.bits[4],
                   R.nLeft, R.nUp, R.nCopy, R.nZeroBlocks, R.nShortTail, R.nSpanBlocks);
        } else { fprintf(stderr, "unknown kind %s\n", kind.c_str()); return 2; }
    }
    return 0;
}
