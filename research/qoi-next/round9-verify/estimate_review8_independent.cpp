// 第九轮阶段 1：按 review-rate8/REVIEW.md 文字规则独立重写 I420 码长估算器。
// 同时计算 8 个 (短尾 / 标签14 / 行COPY) 开关组合的位数与字节数；不调用、不复制 i420.ps1。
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
using u8 = uint8_t; using u32 = uint32_t; using u64 = uint64_t; using i64 = int64_t;

static inline int widthOf(u32 m) {
    if (m == 0u) return 0; if (m < 4u) return 2; if (m < 8u) return 3; if (m < 16u) return 4;
    if (m < 32u) return 5; if (m < 64u) return 6; if (m < 128u) return 7; return 8;
}
static inline u64 runBits(u64 n) { return (n / 256u) * 13u + min<u64>((n % 256u) * 4u, 13u); }

struct CostRes { u64 cost = 0; u64 alt = 0; bool zero = false; };

// 对 n=1..16 个样本的 LEFT（stride==0）或 UP（stride==w）残差计算两位长：
//   cost: 原 k=6（7n + sum(u>>6)）参与最小化；alt: 用标签 14 的补充码替换 k=6。
static CostRes blockCost(const vector<u8>& p, size_t pos, int n, int stride, int left) {
    u32 m = 0; u64 a = 0, b = 0, c = 0, d = 0, e = 0, f = 0, g = 0, lim = 0;
    for (int i = 0; i < n; ++i) {
        int sample = p[pos + (size_t)i];
        int pred = (stride == 0) ? left : (int)p[pos + (size_t)i - (size_t)stride];
        int v = (int)(int8_t)(u8)(sample - pred);
        u32 u = (u32)(v >= 0 ? (2 * v) : (-2 * v - 1));
        left = sample;
        m |= u; a += u; b += u >> 1; c += u >> 2; d += u >> 3; e += u >> 4; f += u >> 5; g += u >> 6;
        lim += (u < 4u) ? (u + 1u) : 12u;
    }
    u64 N = (u64)n;
    u64 best = N * (u64)widthOf(m);
    best = min(best, N + a);
    best = min(best, 2 * N + b);
    best = min(best, 3 * N + c);
    best = min(best, 4 * N + d);
    best = min(best, 5 * N + e);
    best = min(best, 6 * N + f);
    CostRes r; r.zero = (m == 0u);
    r.cost = 4 + min(best, 7 * N + g);
    r.alt = 4 + min(best, lim);
    return r;
}

struct Out {
    // 掩码位：1=短尾 GH, 2=标签14, 4=行COPY；bits[mask] 对应 8 种组合
    u64 bits[8] = {0,0,0,0,0,0,0,0};
    u64 rawTailBytes = 0, tailCodeBits = 0, sameRows = 0, totalRows = 0, shortTailBlocks = 0;
};

static void scanPlane(const vector<u8>& p, size_t start, u32 w, u32 h, Out& o) {
    for (u32 y = 0; y < h; ++y) {
        size_t row = start + (size_t)y * w;
        bool same = (y > 0u) && memcmp(p.data() + row, p.data() + row - w, w) == 0;
        u64 cost[4] = {0, 0, 0, 0}; // 无行COPY时 (短尾,标签14) 的 4 种组合
        u64 n = 0;
        for (u32 x = 0; x < w; x += 16u) {
            int len = (int)min<u32>(16u, w - x);
            size_t pos = row + x;
            int left = (x == 0u) ? 0 : (int)p[pos - 1];
            CostRes c = blockCost(p, pos, len, 0, left);
            if (len == 16 && c.zero) { ++n; continue; }
            u64 run = runBits(n); n = 0;
            cost[0] += run; cost[1] += run; cost[2] += run; cost[3] += run;
            u64 orig = c.cost, alt = c.alt;
            if (y > 0u) {
                CostRes up = blockCost(p, pos, len, (int)w, 0);
                orig = min(orig, (u64)5 + up.cost);
                alt = min(alt, (u64)5 + up.alt);
            }
            if (len == 16) {
                cost[0] += orig; cost[1] += orig; cost[2] += alt; cost[3] += alt;
            } else {
                u64 raw = (u64)8 * (u64)len;
                cost[0] += raw; cost[2] += raw;
                cost[1] += orig; cost[3] += alt;
                o.rawTailBytes += (u64)len; o.tailCodeBits += orig; ++o.shortTailBlocks;
            }
        }
        u64 run = runBits(n);
        cost[0] += run; cost[1] += run; cost[2] += run; cost[3] += run;
        for (int f = 0; f < 4; ++f) {
            o.bits[f] += cost[f];
            if (y == 0u) o.bits[4 | f] += cost[f];
            else o.bits[4 | f] += 1u + (same ? 0u : cost[f]);
        }
        if (same) ++o.sameRows;
        ++o.totalRows;
    }
}

static vector<u8> readFile(const string& path) {
    ifstream f(path, ios::binary); if (!f) { fprintf(stderr, "cannot open %s\n", path.c_str()); exit(2); }
    f.seekg(0, ios::end); i64 n = f.tellg(); f.seekg(0, ios::beg);
    vector<u8> d((size_t)n); if (n > 0 && !f.read((char*)d.data(), n)) { fprintf(stderr, "read fail %s\n", path.c_str()); exit(2); }
    return d;
}
static inline u64 toBytes(u64 bits) { return 32u + (bits + 7u) / 8u; }

int main(int argc, char** argv) {
    if (argc != 2) { fprintf(stderr, "usage: %s manifest.tsv\n", argv[0]); return 2; }
    ifstream mf(argv[1]); if (!mf) { fprintf(stderr, "cannot open manifest\n"); return 2; }
    // 列名：bits0..bits7 对应掩码 0..7（1=短尾,2=标签14,4=行COPY）
    cout << "source,id,width,height";
    const char* names[8] = {"base", "tail", "tagOnly", "tailTag", "rowOnly", "tailRow", "tagRow", "tailTagRow"};
    for (int i = 0; i < 8; ++i) cout << ',' << names[i] << "Bits";
    for (int i = 0; i < 8; ++i) cout << ',' << names[i];
    cout << ",rawTailBytes,tailCodeBits,sameRows,totalRows,shortTailBlocks,rawBytes\n";
    string line;
    while (getline(mf, line)) {
        if (line.empty()) continue;
        vector<string> c; size_t st = 0;
        while (true) { size_t t = line.find('\t', st); if (t == string::npos) { c.push_back(line.substr(st)); break; } c.push_back(line.substr(st, t - st)); st = t + 1; }
        if (c.size() != 5) { fprintf(stderr, "bad manifest line\n"); return 2; }
        const string& src = c[0]; const string& id = c[1]; u32 w = (u32)stoul(c[2]), h = (u32)stoul(c[3]);
        vector<u8> p = readFile(c[4]);
        u32 cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
        u64 expectLen = (u64)w * h + 2ull * cw * ch;
        if (p.size() != expectLen) { fprintf(stderr, "raw size mismatch %s: %zu != %llu\n", id.c_str(), p.size(), (unsigned long long)expectLen); return 2; }
        Out o;
        scanPlane(p, 0, w, h, o);
        scanPlane(p, (size_t)w * h, cw, ch, o);
        scanPlane(p, (size_t)w * h + (size_t)cw * ch, cw, ch, o);
        cout << src << ',' << id << ',' << w << ',' << h;
        for (int i = 0; i < 8; ++i) cout << ',' << o.bits[i];
        for (int i = 0; i < 8; ++i) cout << ',' << toBytes(o.bits[i]);
        cout << ',' << o.rawTailBytes << ',' << o.tailCodeBits << ',' << o.sameRows << ',' << o.totalRows << ',' << o.shortTailBlocks << ',' << p.size() << '\n';
        cout.flush();
    }
    return 0;
}
