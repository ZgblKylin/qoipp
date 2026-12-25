// dict-opt exploratory sweep: compare cheap direct hashes and FIFO hash-index
// lookup strategies on the benchmark corpus by simulating the dictionary over
// the exact 4:2:0 full-block scan order.  This tool only produces statistics
// (hit / miss / collision counts); the real encoder/decoder are in
// qn_do_encode.hpp / qn_do_decode.hpp.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "qoypp_bench_image.hpp"

namespace {

inline uint64_t rd64le(const uint8_t* p) {
    return (uint64_t)p[0] | ((uint64_t)p[1] << 8) | ((uint64_t)p[2] << 16) | ((uint64_t)p[3] << 24) |
           ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) | ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56);
}
inline uint64_t rotl64(uint64_t x, unsigned r) { return (x << r) | (x >> (64u - r)); }

inline uint64_t fnv64(const uint8_t* b) {
    uint64_t h = 1469598103934665603ULL;
    for (int i = 0; i < 16; ++i) { h ^= (uint64_t)b[i]; h *= 1099511628211ULL; }
    return h ^ (h >> 32);
}

struct HashCand { const char* name; int kind; };
enum { HK_FNV = 0, HK_H1 = 1, HK_H0 = 2, HK_HHI = 3, HK_HROT = 4, HK_XXH = 5, HK_SPLIT = 6 };

inline uint64_t hash64(int kind, const uint8_t* b) {
    if (kind == HK_FNV) return fnv64(b);
    const uint64_t w0 = rd64le(b), w1 = rd64le(b + 8);
    const uint64_t C1 = 0x9E3779B97F4A7C15ULL;
    const uint64_t C2 = 0xC2B2AE3D27D4EB4FULL;
    const uint64_t C3 = 0x165667B19E3779F9ULL;
    if (kind == HK_H1) {
        uint64_t h = (w0 * C1) ^ rotl64(w1 * C2, 31);
        h ^= h >> 33; h *= C3; h ^= h >> 29;
        return h;
    }
    if (kind == HK_H0) {
        uint64_t h = (w0 * C1) ^ rotl64(w1 * C2, 31);
        h ^= h >> 32;
        return h;
    }
    if (kind == HK_HHI) {
        uint64_t h = (w0 * C1) ^ rotl64(w1 * C2, 31);
        return h;
    }
    if (kind == HK_HROT) {
        uint64_t h = rotl64(w0 * C1, 23) ^ (w1 * C2);
        h ^= h >> 30; h *= C3; h ^= h >> 27;
        return h;
    }
    if (kind == HK_XXH) {
        uint64_t h = rotl64(w1 * C2, 31) + w0 * C1;
        h ^= h >> 33; h *= C2; h ^= h >> 29; h *= C3; h ^= h >> 32;
        return h;
    }
    // splitmix64-style finalizer
    {
        uint64_t h = w0 * C1 + rotl64(w1 * C2, 31);
        h ^= h >> 30; h *= 0xBF58476D1CE4E5B9ULL;
        h ^= h >> 27; h *= 0x94D049BB133111EBULL;
        h ^= h >> 31;
        return h;
    }
}

inline uint32_t slot_of(int kind, uint64_t h) {
    if (kind == HK_FNV) return (uint32_t)(h & 63u);
    if (kind == HK_HHI) return (uint32_t)(h >> 58);
    return (uint32_t)(h & 63u);
}

struct Frame {
    std::string id;
    bool nv12 = true;
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> raw;
};

std::vector<uint8_t> gen420(const char* content, bool nv12, uint32_t dim) {
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    for (size_t i = 0; i < specs.size(); ++i) {
        if (specs[i].id != content) continue;
        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(specs[i], dim, dim);
        const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(
            p, nv12 ? qoypp_bench::layout_kind::nv12 : qoypp_bench::layout_kind::yuv420p);
        std::vector<uint8_t> raw;
        raw.reserve(li.y.size() + 2u * li.u.size());
        raw.insert(raw.end(), li.y.begin(), li.y.end());
        if (nv12) raw.insert(raw.end(), li.uv.begin(), li.uv.end());
        else { raw.insert(raw.end(), li.u.begin(), li.u.end()); raw.insert(raw.end(), li.v.begin(), li.v.end()); }
        return raw;
    }
    std::fprintf(stderr, "missing generator content %s\n", content);
    std::exit(1);
}

void load_real(Frame& f, const std::string& dir) {
    std::string fn = f.id;
    for (size_t i = 0; i < fn.size(); ++i) if (fn[i] == '/') fn[i] = '_';
    fn += ".raw";
    std::ifstream in((dir + "/" + fn).c_str(), std::ios::binary);
    if (!in) { std::fprintf(stderr, "cannot open %s\n", f.id.c_str()); std::exit(1); }
    f.raw.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

struct BaseStats {
    uint64_t blocks = 0, runs = 0, lookups = 0, hits = 0;
    uint64_t slot_valid_mismatch = 0;  // direct: slot valid but holds another block
    uint64_t slots_examined = 0;       // FIFO linear: valid entries compared
    uint64_t entries_examined = 0;     // FIFO hash: recorded entries compared
    uint64_t stale_entries = 0;        // FIFO hash: entry pointed to a valid slot with different content
    uint64_t empty_buckets = 0;        // FIFO hash: probe found no valid entry
};

// ---------- direct mapped, parameterised hash ----------
struct DirectSim {
    int hk;
    uint8_t dict[64][16];
    uint8_t valid[64];
    BaseStats st;
    explicit DirectSim(int k) : hk(k) { std::memset(dict, 0, sizeof dict); std::memset(valid, 0, sizeof valid); }
    bool lookup(const uint8_t* v) {
        st.lookups++;
        const uint32_t s = slot_of(hk, hash64(hk, v));
        if (valid[s]) {
            if (std::memcmp(dict[s], v, 16) == 0) { st.hits++; return true; }
            st.slot_valid_mismatch++;
        }
        return false;
    }
    void write(const uint8_t* v) {
        const uint32_t s = slot_of(hk, hash64(hk, v));
        std::memcpy(dict[s], v, 16);
        valid[s] = 1;
    }
};

// ---------- FIFO, linear scan over 64 slots ----------
struct FifoLinearSim {
    uint8_t dict[64][16];
    uint8_t valid[64];
    uint8_t wptr = 0;
    BaseStats st;
    FifoLinearSim() { std::memset(dict, 0, sizeof dict); std::memset(valid, 0, sizeof valid); }
    bool lookup(const uint8_t* v) {
        st.lookups++;
        for (uint32_t s = 0; s < 64u; ++s) {
            if (!valid[s]) continue;
            st.slots_examined++;
            if (std::memcmp(dict[s], v, 16) == 0) { st.hits++; return true; }
        }
        return false;
    }
    void write(const uint8_t* v) {
        const uint32_t s = wptr;
        wptr = (uint8_t)((s + 1u) & 63u);
        std::memcpy(dict[s], v, 16);
        valid[s] = 1;
    }
};

// ---------- FIFO with set-associative bucket index (encoder-only) ----------
template <int B, int WAYS>
struct FifoBucketSim {
    int hk;
    uint8_t dict[64][16];
    uint8_t valid[64];
    uint8_t wptr = 0;
    uint8_t bucket[B][WAYS];
    BaseStats st;
    FifoBucketSim(int k) : hk(k) {
        std::memset(dict, 0, sizeof dict); std::memset(valid, 0, sizeof valid);
        std::memset(bucket, 0xFF, sizeof bucket);
    }
    bool lookup(const uint8_t* v) {
        st.lookups++;
        const uint64_t h = hash64(hk, v);
        const uint32_t b = (uint32_t)(h & (uint32_t)(B - 1));
        bool any = false;
        for (int w = 0; w < WAYS; ++w) {
            const uint32_t s = bucket[b][w];
            if (s >= 64u) break;
            st.entries_examined++;
            any = true;
            if (valid[s] && std::memcmp(dict[s], v, 16) == 0) { st.hits++; return true; }
            st.stale_entries++;
        }
        if (!any) st.empty_buckets++;
        return false;
    }
    void write(const uint8_t* v) {
        const uint32_t s = wptr;
        wptr = (uint8_t)((s + 1u) & 63u);
        std::memcpy(dict[s], v, 16);
        valid[s] = 1;
        const uint64_t h = hash64(hk, v);
        const uint32_t b = (uint32_t)(h & (uint32_t)(B - 1));
        for (int w = WAYS - 1; w > 0; --w) bucket[b][w] = bucket[b][w - 1];
        bucket[b][0] = (uint8_t)s;
    }
};

template <class Strategy>
BaseStats run_sim(const Frame& f, Strategy& st) {
    const uint32_t groups_x = f.w / 32u;
    const uint32_t group_rows = f.h / 2u;
    const uint8_t* yp = f.raw.data();
    const uint8_t* up = f.raw.data() + (size_t)f.w * f.h;
    const size_t cw = f.w / 2u;
    for (uint32_t gy = 0; gy < group_rows; ++gy) {
        uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
        const uint8_t* row0 = yp + (size_t)(gy * 2u) * f.w;
        const uint8_t* row1 = row0 + f.w;
        const uint8_t* urow = f.nv12 ? (up + (size_t)gy * cw * 2u) : (up + (size_t)gy * cw);
        const uint8_t* vrow = f.nv12 ? nullptr : (up + cw * (f.h / 2u) + (size_t)gy * cw);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u, cx = gx * 16u;
            auto proc = [&](const uint8_t* vals, uint8_t& left) {
                st.st.blocks++;
                const uint64_t b = 0x0101010101010101ULL * (uint64_t)left;
                uint64_t a, c;
                std::memcpy(&a, vals, 8); std::memcpy(&c, vals + 8, 8);
                const bool run = (a == b && c == b);
                if (run) { st.st.runs++; return; }
                if (!st.lookup(vals)) st.write(vals);
                left = vals[15];
            };
            proc(row0 + x0, lY0);
            proc(row0 + x0 + 16u, lY0);
            proc(row1 + x0, lY1);
            proc(row1 + x0 + 16u, lY1);
            if (f.nv12) {
                alignas(16) uint8_t ub[16], vb[16];
                const uint8_t* p = urow + (size_t)cx * 2u;
                for (int i = 0; i < 16; ++i) { ub[i] = p[2 * i]; vb[i] = p[2 * i + 1]; }
                proc(ub, lU); proc(vb, lV);
            } else {
                proc(urow + cx, lU); proc(vrow + cx, lV);
            }
        }
    }
    return st.st;
}

} // namespace

int main(int argc, char** argv) {
    const char* real_dir = (argc > 1) ? argv[1] : "bin/qoi-next-research/data/real";
    std::vector<Frame> frames;
    {
        Frame f; f.id = "photo/nv12"; f.w = f.h = 1024; f.nv12 = true; f.raw = gen420("photo", true, 1024); frames.push_back(f);
        Frame g; g.id = "photo/i420"; g.w = g.h = 1024; g.nv12 = false; g.raw = gen420("photo", false, 1024); frames.push_back(g);
        Frame h; h.id = "ui/nv12"; h.w = h.h = 1024; h.nv12 = true; h.raw = gen420("ui", true, 1024); frames.push_back(h);
        Frame i; i.id = "noise/nv12"; i.w = i.h = 1024; i.nv12 = true; i.raw = gen420("noise", true, 1024); frames.push_back(i);
    }
    {
        Frame f; f.id = "win_img28/nv12"; f.w = 3840; f.h = 2400; f.nv12 = true; load_real(f, real_dir); frames.push_back(f);
        Frame g; g.id = "win_img28/i420"; g.w = 3840; g.h = 2400; g.nv12 = false; load_real(g, real_dir); frames.push_back(g);
        Frame h; h.id = "win_img0/nv12"; h.w = 3840; h.h = 2400; h.nv12 = true; load_real(h, real_dir); frames.push_back(h);
    }
    const HashCand cands[] = {
        {"fnv", HK_FNV}, {"mulxor_av", HK_H1}, {"mulxor_fold", HK_H0}, {"mulxor_hi", HK_HHI},
        {"rot_fold", HK_HROT}, {"xxh_av", HK_XXH}, {"splitmix", HK_SPLIT},
    };
    std::printf("scenario,hash,blocks,runs,lookups,hits,hit_of_lookups,slot_valid_mismatch\n");
    for (size_t fi = 0; fi < frames.size(); ++fi) {
        const Frame& f = frames[fi];
        for (size_t ci = 0; ci < sizeof(cands) / sizeof(cands[0]); ++ci) {
            DirectSim d(cands[ci].kind);
            BaseStats st = run_sim(f, d);
            std::printf("%s,%s,%llu,%llu,%llu,%llu,%.6f,%llu\n", f.id.c_str(), cands[ci].name,
                (unsigned long long)st.blocks, (unsigned long long)st.runs, (unsigned long long)st.lookups,
                (unsigned long long)st.hits, st.lookups ? (double)st.hits / (double)st.lookups : 0.0,
                (unsigned long long)st.slot_valid_mismatch);
        }
    }
    std::printf("\n-- FIFO linear and bucket-index strategies (hit/loss vs linear) --\n");
    std::printf("scenario,strategy,hash,lookups,hits,loss_vs_linear,loss_frac,entries_examined,probe_mean,stale_entries,empty_buckets\n");
    for (size_t fi = 0; fi < frames.size(); ++fi) {
        const Frame& f = frames[fi];
        FifoLinearSim lin;
        BaseStats ls = run_sim(f, lin);
        std::printf("%s,linear,%s,%llu,%llu,0,0,%llu,%.3f,0,0\n", f.id.c_str(), "-",
            (unsigned long long)ls.lookups, (unsigned long long)ls.hits, (unsigned long long)ls.slots_examined,
            ls.lookups ? (double)ls.slots_examined / (double)ls.lookups : 0.0);
        for (size_t ci = 0; ci < sizeof(cands) / sizeof(cands[0]); ++ci) {
            if (cands[ci].kind == HK_FNV) continue;
            {
                FifoBucketSim<128, 1> s(cands[ci].kind);
                BaseStats r = run_sim(f, s);
                std::printf("%s,b128w1,%s,%llu,%llu,%lld,%.6f,%llu,%.3f,%llu,%llu\n", f.id.c_str(), cands[ci].name,
                    (unsigned long long)r.lookups, (unsigned long long)r.hits, (long long)(ls.hits - r.hits),
                    ls.hits ? (double)(ls.hits - r.hits) / (double)ls.hits : 0.0,
                    (unsigned long long)r.entries_examined, r.lookups ? (double)r.entries_examined / (double)r.lookups : 0.0,
                    (unsigned long long)r.stale_entries, (unsigned long long)r.empty_buckets);
            }
            {
                FifoBucketSim<256, 1> s(cands[ci].kind);
                BaseStats r = run_sim(f, s);
                std::printf("%s,b256w1,%s,%llu,%llu,%lld,%.6f,%llu,%.3f,%llu,%llu\n", f.id.c_str(), cands[ci].name,
                    (unsigned long long)r.lookups, (unsigned long long)r.hits, (long long)(ls.hits - r.hits),
                    ls.hits ? (double)(ls.hits - r.hits) / (double)ls.hits : 0.0,
                    (unsigned long long)r.entries_examined, r.lookups ? (double)r.entries_examined / (double)r.lookups : 0.0,
                    (unsigned long long)r.stale_entries, (unsigned long long)r.empty_buckets);
            }
            {
                FifoBucketSim<256, 2> s(cands[ci].kind);
                BaseStats r = run_sim(f, s);
                std::printf("%s,b256w2,%s,%llu,%llu,%lld,%.6f,%llu,%.3f,%llu,%llu\n", f.id.c_str(), cands[ci].name,
                    (unsigned long long)r.lookups, (unsigned long long)r.hits, (long long)(ls.hits - r.hits),
                    ls.hits ? (double)(ls.hits - r.hits) / (double)ls.hits : 0.0,
                    (unsigned long long)r.entries_examined, r.lookups ? (double)r.entries_examined / (double)r.lookups : 0.0,
                    (unsigned long long)r.stale_entries, (unsigned long long)r.empty_buckets);
            }
            {
                FifoBucketSim<512, 1> s(cands[ci].kind);
                BaseStats r = run_sim(f, s);
                std::printf("%s,b512w1,%s,%llu,%llu,%lld,%.6f,%llu,%.3f,%llu,%llu\n", f.id.c_str(), cands[ci].name,
                    (unsigned long long)r.lookups, (unsigned long long)r.hits, (long long)(ls.hits - r.hits),
                    ls.hits ? (double)(ls.hits - r.hits) / (double)ls.hits : 0.0,
                    (unsigned long long)r.entries_examined, r.lookups ? (double)r.entries_examined / (double)r.lookups : 0.0,
                    (unsigned long long)r.stale_entries, (unsigned long long)r.empty_buckets);
            }
        }
    }
    return 0;
}
