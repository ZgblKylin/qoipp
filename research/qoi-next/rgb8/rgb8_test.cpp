// QOI Next round 8: RGB24 four-mode codec tests (scalar reference).
#include "qn_rgb8.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace qnrgb8;

static int g_checks = 0;
static int g_fails = 0;
static const char* g_test = "";

static void check_impl(bool ok, const char* expr, int line, const std::string& msg = std::string()) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        std::printf("FAIL [%s] line %d: %s%s%s\n", g_test, line, expr, msg.empty() ? "" : " :: ", msg.c_str());
    }
}
#define CHECK(c) check_impl((bool)(c), #c, __LINE__)
#define CHECK_MSG(c, m) check_impl((bool)(c), #c, __LINE__, (m))

static void test_begin(const char* name) {
    g_test = name;
    std::printf("-- %s\n", name);
}

struct MemOut {
    std::vector<uint8_t> bytes;
    size_t cap;
    bool fail;
    MemOut() : cap((size_t)-1), fail(false) {}
};

static bool mem_sink(void* ctx, const uint8_t* data, size_t len) {
    MemOut* m = (MemOut*)ctx;
    if (m->fail) return false;
    if (len > m->cap - m->bytes.size()) return false;
    m->bytes.insert(m->bytes.end(), data, data + len);
    return true;
}

static Status encode_vector(const uint8_t* raw, uint32_t w, uint32_t h, std::vector<uint8_t>& out,
                            Stats* stats_out = nullptr) {
    MemOut m;
    Encoder enc;
    Sink sink;
    sink.ctx = &m;
    sink.write = mem_sink;
    Status st = enc.begin(sink, w, h);
    if (st != OK) return st;
    size_t rb = (size_t)w * 3u;
    for (uint32_t y = 0; y < h; ++y) {
        st = enc.push_row(raw + (size_t)y * rb, rb);
        if (st != OK) return st;
    }
    st = enc.finish();
    if (st != OK) return st;
    out = m.bytes;
    if (stats_out) *stats_out = enc.stats();
    return OK;
}

static std::vector<uint8_t> encode_ok(const std::vector<uint8_t>& raw, uint32_t w, uint32_t h,
                                      Stats* stats_out = nullptr) {
    std::vector<uint8_t> out;
    Status st = encode_vector(raw.data(), w, h, out, stats_out);
    CHECK_MSG(st == OK, status_name(st));
    return out;
}

static Status decode_vector(const std::vector<uint8_t>& stream, uint32_t w, uint32_t h,
                            std::vector<uint8_t>& out, Stats* stats_out = nullptr, size_t* raw_len_out = nullptr) {
    out.assign((size_t)w * h * 3u, 0xCD);
    size_t rl = 0;
    Stats st;
    Status s = decode(stream.data(), stream.size(), out.data(), out.size(), &rl, &st);
    if (raw_len_out) *raw_len_out = rl;
    if (s == OK && stats_out) *stats_out = st;
    return s;
}

// Independent transcription of the rgb.ps1 maskUp estimator (upOnly) bit count.
// It deliberately shares no codec bookkeeping with qn_rgb8.hpp except public types.
static int ref_W(int v) {
    if (v == 0) return 0;
    if (v < 4) return 2;
    if (v < 8) return 3;
    if (v < 16) return 4;
    if (v < 32) return 5;
    if (v < 64) return 6;
    if (v < 128) return 7;
    return 8;
}
static int ref_Z(int v) {
    int8_t s = (int8_t)(uint8_t)(v & 255);
    return (s >= 0) ? (2 * (int)s) : (2 * (-(int)s) - 1);
}
static uint64_t ref_maskup_bits(const std::vector<uint8_t>& raw, uint32_t w, uint32_t h) {
    int32_t color[64];
    for (int i = 0; i < 64; ++i) color[i] = -1;
    uint32_t prev = 0;
    uint64_t bits = 0;
    size_t pos = 0;
    for (uint32_t y = 0; y < h; ++y) {
        int leftR = 0, leftG = 0, leftB = 0;
        int reps = 0;
        for (uint32_t x = 0; x < w; x += 8) {
            int count = (int)((w - x < 8) ? (w - x) : 8);
            int a = 0, b = 0, c = 0;
            int changes = 0;
            int pxbits = 0;
            size_t start = pos;
            for (int k = 0; k < count; ++k) {
                int r = raw[pos], g = raw[pos + 1], bl = raw[pos + 2];
                uint32_t v = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
                pos += 3;
                a |= ref_Z(r - g - leftR);
                b |= ref_Z(g - leftG);
                c |= ref_Z(bl - g - leftB);
                leftR = r - g; leftG = g; leftB = bl - g;
                if (v == prev) continue;
                ++changes;
                int slot = (3 * r + 5 * g + 7 * bl + 11 * 255) & 63;
                int dr = (int)(int8_t)(uint8_t)(r - ((prev >> 16) & 255u));
                int dg = (int)(int8_t)(uint8_t)(g - ((prev >> 8) & 255u));
                int db = (int)(int8_t)(uint8_t)(bl - (prev & 255u));
                int bytes = (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) ? 1 : 4;
                int drdg = (int)(int8_t)(uint8_t)(dr - dg);
                int dbdg = (int)(int8_t)(uint8_t)(db - dg);
                if (!(bytes == 1) && dg >= -32 && dg < 32 && drdg >= -8 && drdg < 8 && dbdg >= -8 && dbdg < 8)
                    bytes = 2;
                if (color[slot] == (int32_t)v) bytes = 1;
                color[slot] = (int32_t)v;
                prev = v;
                pxbits += bytes * 8;
            }
            if (count < 8) {
                bits += (uint64_t)count * 24u;
                continue;
            }
            int val = 9 + 8 * (ref_W(a) + ref_W(b) + ref_W(c));
            if (changes == 0) {
                if (reps % 256 == 0) bits += 10;
                reps++;
            } else {
                reps = 0;
                int cost = val + 1;
                int m = (cost < 11 + pxbits) ? cost : (11 + pxbits);
                bool up = false;
                if (y > 0 && (uint64_t)w * 3u <= 49152u) {
                    up = std::memcmp(&raw[start], &raw[start - (size_t)3u * w], 24u) == 0;
                }
                bits += up ? 3u : (uint64_t)m;
            }
        }
    }
    return bits;
}

static std::vector<uint8_t> wrap_stream(uint32_t w, uint32_t h, uint64_t payload_bits,
                                        const std::vector<uint8_t>& payload, bool good_crc = true) {
    std::vector<uint8_t> out(20, 0);
    put_header(out.data(), w, h);
    out.insert(out.end(), payload.begin(), payload.end());
    uint8_t tail[12];
    put64le(tail, payload_bits);
    uint32_t crc = crc32_ieee(payload.data(), payload.size());
    if (!good_crc) crc ^= 0x1u;
    put32le(tail + 8, crc);
    out.insert(out.end(), tail, tail + 12);
    return out;
}

struct Tb {
    std::vector<uint8_t> bytes;
    uint64_t bits = 0;
    void put(uint32_t v, int n) {
        for (int i = 0; i < n; ++i) {
            size_t byte = (size_t)(bits >> 3);
            if (byte >= bytes.size()) bytes.resize(byte + 1, 0);
            if ((v >> i) & 1u) bytes[byte] |= (uint8_t)(1u << (bits & 7u));
            ++bits;
        }
    }
    void finish() { bytes.resize((size_t)((bits + 7u) / 8u), 0); }
};

static uint32_t rng_state = 0x1234567u;
static uint32_t rnd() {
    rng_state += 0x9E3779B9u;
    uint32_t z = rng_state;
    z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
    z = (z ^ (z >> 13)) * 0xC2B2AE35u;
    return z ^ (z >> 16);
}

static void test_manual_streams() {
    test_begin("manual tiny streams and byte layout");
    // 3x1: all raw tail, 24 bits per pixel, payload equals raw bytes.
    {
        std::vector<uint8_t> raw = {100, 50, 10, 101, 50, 12, 102, 51, 12};
        std::vector<uint8_t> stream = encode_ok(raw, 3, 1);
        CHECK(stream.size() == 41);
        CHECK(std::memcmp(stream.data(), "QNRG", 4) == 0);
        CHECK(stream[4] == 1 && stream[5] == 0 && stream[6] == 1 && stream[7] == 20);
        CHECK(get32le(stream.data() + 8) == 3 && get32le(stream.data() + 12) == 1);
        CHECK(crc32_ieee(stream.data(), 16) == get32le(stream.data() + 16));
        CHECK(get64le(stream.data() + 20 + 9) == 72u);
        CHECK(crc32_ieee(stream.data() + 20, 9) == get32le(stream.data() + 20 + 9 + 8));
        CHECK(std::memcmp(stream.data() + 20, raw.data(), 9) == 0);
        std::vector<uint8_t> out;
        Stats dst;
        CHECK(decode_vector(stream, 3, 1, out, &dst) == OK);
        CHECK(out == raw);
        CHECK(dst.payload_bits == 72 && dst.raw_tail_pixels == 3 && dst.groups == 0);
        CHECK(ref_maskup_bits(raw, 3, 1) == 72);
    }
    // 8x1 all black: initial prev is black, so one RUN of one group = 10 bits.
    {
        std::vector<uint8_t> raw(24, 0);
        Stats encs;
        std::vector<uint8_t> stream = encode_ok(raw, 8, 1, &encs);
        CHECK(stream.size() == 34);
        CHECK(encs.payload_bits == 10 && encs.payload_bytes == 2);
        CHECK(encs.run_groups == 1 && encs.run_codes == 1 && encs.changed_pixels == 0);
        CHECK(stream[20] == 0x01 && stream[21] == 0x00);
        CHECK(get64le(stream.data() + 22) == 10u);
        std::vector<uint8_t> out;
        Stats dst;
        CHECK(decode_vector(stream, 8, 1, out, &dst) == OK);
        CHECK(out == raw);
        CHECK(stats_modes_equal(encs, dst));
        CHECK(dst.run_groups == 1 && dst.run_codes == 1);
    }
    // 8x1 constant non-black triggers a changed group, then roundtrip.
    {
        std::vector<uint8_t> raw(24, 0);
        for (size_t i = 0; i + 2 < raw.size(); i += 3) { raw[i] = 10; raw[i + 1] = 20; raw[i + 2] = 30; }
        Stats encs, dst;
        std::vector<uint8_t> stream = encode_ok(raw, 8, 1, &encs);
        CHECK(encs.payload_bits == ref_maskup_bits(raw, 8, 1));
        CHECK(stream.size() == 32 + (encs.payload_bits + 7) / 8);
        std::vector<uint8_t> out;
        CHECK(decode_vector(stream, 8, 1, out, &dst) == OK);
        CHECK(out == raw);
        CHECK(stats_modes_equal(encs, dst));
    }
}

static void test_run_limits() {
    test_begin("RUN max 256 groups, row breaks and continuation");
    {
        uint32_t w = 8u * 600u, h = 1;
        std::vector<uint8_t> raw((size_t)w * 3u, 0);
        Stats encs, dst;
        std::vector<uint8_t> stream = encode_ok(raw, w, h, &encs);
        CHECK(encs.groups == 600 && encs.run_groups == 600);
        CHECK(encs.run_codes == 3);  // 256 + 256 + 88 groups, one 10-bit RUN header each
        CHECK(encs.payload_bits == 30);
        CHECK(encs.payload_bits == ref_maskup_bits(raw, w, h));
        std::vector<uint8_t> out;
        CHECK(decode_vector(stream, w, h, out, &dst) == OK);
        CHECK(out == raw);
        CHECK(stats_modes_equal(encs, dst));
        CHECK(dst.run_codes == 3 && dst.run_groups == 600);
    }
    {
        uint32_t w = 8, h = 3;
        std::vector<uint8_t> raw((size_t)w * 3u * h, 0);
        Stats encs, dst;
        std::vector<uint8_t> stream = encode_ok(raw, w, h, &encs);
        CHECK(encs.groups == 3 && encs.run_groups == 3 && encs.run_codes == 3);
        CHECK(encs.payload_bits == 30);
        CHECK(encs.payload_bits == ref_maskup_bits(raw, w, h));
        std::vector<uint8_t> out;
        CHECK(decode_vector(stream, w, h, out, &dst) == OK);
        CHECK(out == raw);
    }
}

static void test_copyup_budget() {
    test_begin("COPY_UP enabled/disabled at 49152 B history budget");
    {
        uint32_t w = 32, h = 3;
        std::vector<uint8_t> raw((size_t)w * 3u * h);
        for (uint32_t x = 0; x < w; ++x) {
            size_t o = (size_t)x * 3u;
            raw[o] = (uint8_t)(x * 7 + 3); raw[o + 1] = (uint8_t)(x * 11 + 5); raw[o + 2] = (uint8_t)(x * 13 + 9);
        }
        std::memcpy(&raw[(size_t)w * 3u], raw.data(), (size_t)w * 3u);
        std::memcpy(&raw[(size_t)w * 6u], raw.data(), (size_t)w * 3u);
        Stats encs, dst;
        std::vector<uint8_t> stream = encode_ok(raw, w, h, &encs);
        CHECK(encs.copy_up_groups == 8);
        CHECK(encs.payload_bits == ref_maskup_bits(raw, w, h));
        std::vector<uint8_t> out;
        CHECK(decode_vector(stream, w, h, out, &dst) == OK);
        CHECK(out == raw);
        CHECK(stats_modes_equal(encs, dst));
    }
    auto make_rows = [](uint32_t w, std::vector<uint8_t>& raw) {
        raw.assign((size_t)w * 3u * 2u, 0);
        for (uint32_t x = 0; x < w; ++x) {
            size_t o = (size_t)x * 3u;
            raw[o] = (uint8_t)(x * 3u + 7u);
            raw[o + 1] = (uint8_t)(x * 5u + 11u);
            raw[o + 2] = (uint8_t)(x * 7u + 13u);
        }
        std::memcpy(&raw[(size_t)w * 3u], raw.data(), (size_t)w * 3u);
    };
    // width*3 == 49152 exactly: COPY_UP is allowed for all 2048 groups of row 1.
    {
        uint32_t w = 16384, h = 2;
        std::vector<uint8_t> raw;
        make_rows(w, raw);
        Stats encs, dst;
        std::vector<uint8_t> stream = encode_ok(raw, w, h, &encs);
        CHECK(encs.copy_up_groups == 2048);
        CHECK(encs.payload_bits == ref_maskup_bits(raw, w, h));
        std::vector<uint8_t> out;
        CHECK(decode_vector(stream, w, h, out, &dst) == OK);
        CHECK(out == raw);
        CHECK(stats_modes_equal(encs, dst));
    }
    // width*3 == 49155 > 49152: COPY_UP is disabled even when row 1 equals row 0.
    {
        uint32_t w = 16385, h = 2;
        std::vector<uint8_t> raw;
        make_rows(w, raw);
        Stats encs, dst;
        std::vector<uint8_t> stream = encode_ok(raw, w, h, &encs);
        CHECK(encs.copy_up_groups == 0);
        CHECK(encs.payload_bits == ref_maskup_bits(raw, w, h));
        std::vector<uint8_t> out;
        CHECK(decode_vector(stream, w, h, out, &dst) == OK);
        CHECK(out == raw);
        CHECK(stats_modes_equal(encs, dst));
    }
}

static void test_streaming_and_sink() {
    test_begin("streaming row overwrite, sink failure, capacity");
    uint32_t w = 32, h = 4;
    std::vector<uint8_t> raw((size_t)w * 3u * h);
    for (size_t i = 0; i < raw.size(); ++i) raw[i] = (uint8_t)(i * 13u + 7u);
    for (uint32_t y = 1; y < h; ++y) std::memcpy(&raw[(size_t)y * w * 3u], raw.data(), (size_t)w * 3u);
    std::vector<uint8_t> reference = encode_ok(raw, w, h);
    // Reuse one row buffer and poison it after each push_row; encoder must not retain it.
    {
        MemOut m;
        Encoder enc;
        Sink sink{&m, mem_sink};
        CHECK(enc.begin(sink, w, h) == OK);
        std::vector<uint8_t> row((size_t)w * 3u);
        for (uint32_t y = 0; y < h; ++y) {
            std::memcpy(row.data(), &raw[(size_t)y * w * 3u], row.size());
            CHECK(enc.push_row(row.data(), row.size()) == OK);
            std::fill(row.begin(), row.end(), 0xAAu);
        }
        CHECK(enc.finish() == OK);
        CHECK(m.bytes == reference);
    }
    // Sink rejects: ERR_IO propagates.
    {
        MemOut m;
        m.cap = 10;
        Encoder enc;
        Sink sink{&m, mem_sink};
        Status st = enc.begin(sink, w, h);
        for (uint32_t y = 0; st == OK && y < h; ++y)
            st = enc.push_row(&raw[(size_t)y * w * 3u], (size_t)w * 3u);
        if (st == OK) st = enc.finish();
        CHECK(st == ERR_IO);
    }
    // Capacity query and too-small output.
    {
        std::vector<uint8_t> out;
        size_t rl = 0;
        Stats st;
        CHECK(decode(reference.data(), reference.size(), nullptr, 0, &rl, &st) == ERR_CAPACITY);
        CHECK(rl == raw.size());
        std::vector<uint8_t> small(raw.size() - 1, 0);
        CHECK(decode(reference.data(), reference.size(), small.data(), small.size(), &rl, &st) == ERR_CAPACITY);
        CHECK(rl == raw.size());
    }
    // Encoder argument checks.
    {
        std::vector<uint8_t> out;
        std::vector<uint8_t> buf(24, 0);
        CHECK(encode_vector(buf.data(), 0, 1, out) == ERR_ARG);
        CHECK(encode_vector(buf.data(), 8, 0, out) == ERR_ARG);
        CHECK(encode_vector(buf.data(), (1u << 24) + 1u, 1, out) == ERR_ARG);
        MemOut m;
        Encoder enc;
        Sink sink{&m, mem_sink};
        CHECK(enc.push_row(buf.data(), 24) == ERR_ARG);
        CHECK(enc.begin(sink, 8, 1) == OK);
        CHECK(enc.push_row(buf.data(), 23) == ERR_RAW_SIZE);
        CHECK(enc.finish() == ERR_RAW_SIZE);  // sticky error from failed push_row
        MemOut m2;
        Encoder enc2;
        Sink sink2{&m2, mem_sink};
        CHECK(enc2.begin(sink2, 8, 1) == OK);
        CHECK(enc2.push_row(nullptr, 24) == ERR_ARG);
    }
}

static void test_errors() {
    test_begin("decoder validation errors");
    std::vector<uint8_t> raw(8u * 2u * 3u);
    for (size_t i = 0; i < raw.size(); ++i) raw[i] = (uint8_t)(i * 29u + 5u);
    std::vector<uint8_t> valid = encode_ok(raw, 8, 2);
    std::vector<uint8_t> out(raw.size(), 0);
    size_t rl = 0;
    Stats st;
    CHECK(decode(nullptr, 0, out.data(), out.size(), &rl, &st) == ERR_ARG);
    CHECK(decode(valid.data(), 0, out.data(), out.size(), &rl, &st) == ERR_TRUNCATED);
    CHECK(decode(valid.data(), 3, out.data(), out.size(), &rl, &st) == ERR_TRUNCATED);
    {
        std::vector<uint8_t> s(valid);
        s[0] = 'X';
        CHECK(decode(s.data(), s.size(), out.data(), out.size(), &rl, &st) == ERR_MAGIC);
        s = valid;
        s.resize(15);
        CHECK(decode(s.data(), s.size(), out.data(), out.size(), &rl, &st) == ERR_TRUNCATED);
    }
    // Header corruption: CRC first, then fields with repaired header CRC.
    {
        std::vector<uint8_t> s = valid;
        s[4] ^= 1u;
        CHECK(decode(s.data(), s.size(), out.data(), out.size(), &rl, &st) == ERR_HEADER_CRC);
        put32le(s.data() + 16, crc32_ieee(s.data(), 16));
        CHECK(decode(s.data(), s.size(), out.data(), out.size(), &rl, &st) == ERR_VERSION);
        auto field = [&](size_t off, uint8_t v) {
            std::vector<uint8_t> t = valid;
            t[off] = v;
            put32le(t.data() + 16, crc32_ieee(t.data(), 16));
            return decode(t.data(), t.size(), out.data(), out.size(), &rl, &st);
        };
        CHECK(field(7, 21) == ERR_HEADER_BYTES);
        CHECK(field(5, 1) == ERR_LAYOUT);
        CHECK(field(6, 0) == ERR_FLAGS);
        CHECK(field(6, 2) == ERR_FLAGS);
        auto dims = [&](uint32_t w, uint32_t h) {
            std::vector<uint8_t> t = valid;
            put32le(t.data() + 8, w);
            put32le(t.data() + 12, h);
            put32le(t.data() + 16, crc32_ieee(t.data(), 16));
            return decode(t.data(), t.size(), out.data(), out.size(), &rl, &st);
        };
        CHECK(dims(0, 2) == ERR_DIMENSIONS);
        CHECK(dims(8, 0) == ERR_DIMENSIONS);
        CHECK(dims((1u << 24) + 1u, 2) == ERR_DIMENSIONS);
        CHECK(dims(8, (1u << 24) + 1u) == ERR_DIMENSIONS);
    }
    // Truncation at every cut and trailing bytes.
    for (size_t n = 0; n < valid.size(); ++n) {
        Status s = decode(valid.data(), n, out.data(), out.size(), &rl, &st);
        CHECK_MSG(s != OK, "cut=" + std::to_string(n) + " status=" + status_name(s));
    }
    CHECK(decode(valid.data(), valid.size() - 1, out.data(), out.size(), &rl, &st) == ERR_TRUNCATED);
    CHECK(decode(valid.data(), valid.size() - 12, out.data(), out.size(), &rl, &st) == ERR_TRUNCATED);
    for (size_t add = 1; add <= 5; ++add) {
        std::vector<uint8_t> s = valid;
        for (size_t i = 0; i < add; ++i) s.push_back((uint8_t)(0x5A + i));
        Status d = decode(s.data(), s.size(), out.data(), out.size(), &rl, &st);
        CHECK_MSG(d == ERR_TRAILING, "add=" + std::to_string(add) + " status=" + status_name(d));
    }
    // Payload / tail CRC corruption.
    {
        std::vector<uint8_t> s = valid;
        s[20] ^= 0x01u;
        CHECK(decode(s.data(), s.size(), out.data(), out.size(), &rl, &st) == ERR_PAYLOAD_CRC);
        s = valid;
        s[s.size() - 1] ^= 0x01u;
        CHECK(decode(s.data(), s.size(), out.data(), out.size(), &rl, &st) == ERR_PAYLOAD_CRC);
    }
    // Padding must be zero after CRC is repaired.
    {
        std::vector<uint8_t> zero(24, 0);
        std::vector<uint8_t> s = encode_ok(zero, 8, 1);
        uint64_t bits = get64le(s.data() + 22) + 0;  // 8x1 all black: 10 bits
        CHECK(bits == 10);
        size_t payload_bytes = (size_t)((bits + 7) / 8);
        s[20 + payload_bytes - 1] |= 0x80u;  // high padding bit
        uint32_t crc = crc32_ieee(s.data() + 20, payload_bytes);
        put32le(s.data() + 20 + payload_bytes + 8, crc);
        CHECK(decode(s.data(), s.size(), zero.data(), zero.size(), &rl, &st) == ERR_PADDING);
    }
    // ERR_BITS: declared payload too short (needs widths after GW8 prefix), and extra bits.
    {
        Tb b;
        b.put(0, 1);
        b.finish();
        std::vector<uint8_t> s = wrap_stream(8, 1, 1, b.bytes);
        std::vector<uint8_t> o(24, 0);
        CHECK(decode(s.data(), s.size(), o.data(), o.size(), &rl, &st) == ERR_BITS);
    }
    {
        std::vector<uint8_t> s = encode_ok(std::vector<uint8_t>(24, 0), 8, 1);
        // Existing payload is 10 bits in 2 bytes. Append one zero byte and declare 18 bits.
        s.insert(s.begin() + 20 + 2, 0u);
        uint8_t tail[12];
        put64le(tail, 18u);
        put32le(tail + 8, crc32_ieee(s.data() + 20, 3));
        std::memcpy(s.data() + 20 + 3, tail, 12);
        CHECK(decode(s.data(), s.size(), out.data(), out.size(), &rl, &st) == ERR_BITS);
    }
    // ERR_RUN: count overruns remaining full groups of the row.
    {
        Tb b;
        b.put(0x1u, 2);  // prefix 10, value 1 -> bits 1,0
        b.put(1u, 8);    // two groups
        b.finish();
        std::vector<uint8_t> s = wrap_stream(8, 1, b.bits, b.bytes);
        std::vector<uint8_t> o(24, 0);
        CHECK(decode(s.data(), s.size(), o.data(), o.size(), &rl, &st) == ERR_RUN);
        // Same count on width 16 (2 full groups) is valid and yields zeros.
        std::vector<uint8_t> o2(48, 0xCD);
        std::vector<uint8_t> s2 = wrap_stream(16, 1, b.bits, b.bytes);
        CHECK(decode(s2.data(), s2.size(), o2.data(), o2.size(), &rl, &st) == OK);
        CHECK(o2 == std::vector<uint8_t>(48, 0));
        CHECK(st.run_codes == 1 && st.run_groups == 2);
    }
    // ERR_PREFIX: COPY_UP on first row, and beyond the 49152-byte row budget.
    {
        Tb b;
        b.put(7u, 3);  // 111
        b.finish();
        std::vector<uint8_t> s = wrap_stream(8, 1, b.bits, b.bytes);
        std::vector<uint8_t> o(24, 0);
        CHECK(decode(s.data(), s.size(), o.data(), o.size(), &rl, &st) == ERR_PREFIX);
    }
    {
        // width=16389 -> 2048 full groups + 5 tail pixels, row bytes 49167 > 49152.
        Tb b;
        for (int i = 0; i < 8; ++i) { b.put(1u, 2); b.put(255u, 8); }  // 8 x 256 black RUN groups
        for (int i = 0; i < 5; ++i) { b.put(0u, 8); b.put(0u, 8); b.put(0u, 8); }
        b.put(7u, 3);  // COPY_UP at start of row 1 must be rejected
        b.finish();
        std::vector<uint8_t> s = wrap_stream(16389, 2, b.bits, b.bytes);
        std::vector<uint8_t> o((size_t)16389 * 2u * 3u, 0);
        Status d = decode(s.data(), s.size(), o.data(), o.size(), &rl, &st);
        CHECK_MSG(d == ERR_PREFIX, std::string("status=") + status_name(d));
    }
    {
        // width=16384 -> row bytes exactly 49152: the same COPY_UP is legal.
        Tb b;
        for (int i = 0; i < 8; ++i) { b.put(1u, 2); b.put(255u, 8); }
        for (int i = 0; i < 2048; ++i) b.put(7u, 3);  // 2048 COPY_UP groups cover row 1
        b.finish();
        std::vector<uint8_t> s = wrap_stream(16384, 2, b.bits, b.bytes);
        std::vector<uint8_t> o((size_t)16384 * 2u * 3u, 0xCD);
        Status d = decode(s.data(), s.size(), o.data(), o.size(), &rl, &st);
        CHECK_MSG(d == OK, std::string("status=") + status_name(d));
        CHECK(o == std::vector<uint8_t>((size_t)16384 * 2u * 3u, 0));
    }
    // ERR_QOI_CODE: RGBA/reserved bytes, and INDEX on an empty slot.
    {
        auto craft = [&](uint32_t codebyte, uint32_t mask) {
            Tb b;
            b.put(0x3u, 3);  // 110
            b.put(mask, 8);
            b.put(codebyte, 8);
            b.finish();
            return wrap_stream(8, 1, b.bits, b.bytes);
        };
        std::vector<uint8_t> o(24, 0);
        std::vector<uint8_t> s = craft(0xFFu, 1u);  // QOI_OP_RGBA unsupported
        CHECK(decode(s.data(), s.size(), o.data(), o.size(), &rl, &st) == ERR_QOI_CODE);
        s = craft(0xC0u, 1u);  // reserved top bits 11
        CHECK(decode(s.data(), s.size(), o.data(), o.size(), &rl, &st) == ERR_QOI_CODE);
        s = craft(0x00u, 1u);  // INDEX slot 0 is empty at start
        CHECK(decode(s.data(), s.size(), o.data(), o.size(), &rl, &st) == ERR_QOI_CODE);
    }
    // Overflow declaration in tail.
    {
        std::vector<uint8_t> s = valid;
        put64le(s.data() + s.size() - 12, (uint64_t)-1);
        CHECK(decode(s.data(), s.size(), out.data(), out.size(), &rl, &st) == ERR_OVERFLOW);
    }
}

static void test_fuzz_roundtrip() {
    test_begin("deterministic fuzz: roundtrip, exact maskUp bits, stats parity");
    Stats cov;
    cov.reset();
    int cases = 0;
    for (int c = 0; c < 320; ++c) {
        uint32_t w = 1u + (rnd() % 40u);
        if (c % 11 == 0) w = 8u * (1u + (rnd() % 20u));
        uint32_t h = 1u + (rnd() % 7u);
        std::vector<uint8_t> raw((size_t)w * h * 3u);
        int pat = c % 9;
        if (pat == 0) {
            for (size_t i = 0; i < raw.size(); ++i) raw[i] = (uint8_t)rnd();
        } else if (pat == 1) {
            uint8_t r = 50, g = 100, b = 150;
            for (size_t i = 0; i + 2 < raw.size(); i += 3) {
                r = (uint8_t)(r + (int)(rnd() % 5u) - 2);
                g = (uint8_t)(g + (int)(rnd() % 5u) - 2);
                b = (uint8_t)(b + (int)(rnd() % 5u) - 2);
                raw[i] = r; raw[i + 1] = g; raw[i + 2] = b;
            }
        } else if (pat == 2) {
            // Solid row runs.
            for (uint32_t y = 0; y < h; ++y) {
                uint8_t r = (uint8_t)(rnd() & 255u), g = (uint8_t)(rnd() & 255u), b = (uint8_t)(rnd() & 255u);
                size_t base = (size_t)y * w * 3u;
                for (uint32_t x = 0; x < w; ++x) {
                    raw[base + x * 3u] = r; raw[base + x * 3u + 1] = g; raw[base + x * 3u + 2] = b;
                }
            }
        } else if (pat == 3) {
            // Repeated rows for COPY_UP.
            for (size_t i = 0; i < (size_t)w * 3u; ++i) raw[i] = (uint8_t)(rnd() & 255u);
            for (uint32_t y = 1; y < h; ++y)
                if ((rnd() & 3u) != 0u) std::memcpy(&raw[(size_t)y * w * 3u], raw.data(), (size_t)w * 3u);
                else for (size_t i = 0; i < (size_t)w * 3u; ++i) raw[(size_t)y * w * 3u + i] = (uint8_t)rnd();
        } else if (pat == 4) {
            // Sparse single-channel changes.
            uint8_t r = 20, g = 40, b = 60;
            for (size_t i = 0; i + 2 < raw.size(); i += 3) {
                uint32_t q = rnd() % 16u;
                if (q == 0) r = (uint8_t)(r + (int)(rnd() % 21u) - 10);
                else if (q == 1) g = (uint8_t)(g + (int)(rnd() % 21u) - 10);
                else if (q == 2) b = (uint8_t)(b + (int)(rnd() % 21u) - 10);
                raw[i] = r; raw[i + 1] = g; raw[i + 2] = b;
            }
        } else if (pat == 5) {
            // Small palette to exercise QOI INDEX hits.
            static const uint8_t pal[6][3] = {{0, 0, 0}, {10, 20, 30}, {200, 10, 90},
                                              {45, 180, 20}, {255, 255, 255}, {17, 99, 201}};
            for (size_t i = 0; i + 2 < raw.size(); i += 3) {
                int k = (int)(rnd() % 6u);
                raw[i] = pal[k][0]; raw[i + 1] = pal[k][1]; raw[i + 2] = pal[k][2];
            }
        } else if (pat == 6) {
            // Strong gradients with wrap.
            for (size_t i = 0; i + 2 < raw.size(); i += 3) {
                size_t x = (i / 3) % w;
                raw[i] = (uint8_t)(x * 13u + 3u);
                raw[i + 1] = (uint8_t)(x * 29u + c);
                raw[i + 2] = (uint8_t)(x * 47u + 100u);
            }
        } else if (pat == 7) {
            // Delta runs suitable for DIFF/LUMA.
            uint8_t r = 100, g = 100, b = 100;
            for (size_t i = 0; i + 2 < raw.size(); i += 3) {
                r = (uint8_t)(r + (int)(rnd() % 19u) - 9);
                g = (uint8_t)(g + (int)(rnd() % 55u) - 27);
                b = (uint8_t)(b + (int)(rnd() % 19u) - 9);
                raw[i] = r; raw[i + 1] = g; raw[i + 2] = b;
            }
        } else {
            // Mixed small blocks and occasional full random pixels.
            uint8_t r = 1, g = 2, b = 3;
            for (size_t i = 0; i + 2 < raw.size(); i += 3) {
                uint32_t q = rnd() % 10u;
                if (q == 0) { r = (uint8_t)rnd(); g = (uint8_t)rnd(); b = (uint8_t)rnd(); }
                else if (q < 4) { r = (uint8_t)(r + 1); g = (uint8_t)(g - 1); b = (uint8_t)(b + 2); }
                raw[i] = r; raw[i + 1] = g; raw[i + 2] = b;
            }
        }
        Stats encs, dst;
        std::vector<uint8_t> stream;
        Status es = encode_vector(raw.data(), w, h, stream, &encs);
        CHECK_MSG(es == OK, "case=" + std::to_string(c) + " " + status_name(es));
        if (es != OK) continue;
        uint64_t refbits = ref_maskup_bits(raw, w, h);
        CHECK_MSG(encs.payload_bits == refbits,
                  "case=" + std::to_string(c) + " actual=" + std::to_string(encs.payload_bits) +
                      " ref=" + std::to_string(refbits));
        CHECK(stream.size() == 32u + (encs.payload_bits + 7u) / 8u);
        CHECK(get64le(stream.data() + stream.size() - 12) == encs.payload_bits);
        CHECK(crc32_ieee(stream.data() + 20, (size_t)encs.payload_bytes) == get32le(stream.data() + stream.size() - 4));
        std::vector<uint8_t> out;
        Status ds = decode_vector(stream, w, h, out, &dst);
        CHECK_MSG(ds == OK, "case=" + std::to_string(c) + " decode " + status_name(ds));
        if (ds == OK) {
            CHECK(out == raw);
            CHECK(stats_modes_equal(encs, dst));
            CHECK(dst.payload_bits == encs.payload_bits && dst.total_bytes == stream.size());
        }
        // Determinism: a second encode must be byte-identical.
        if (c % 17 == 0) {
            std::vector<uint8_t> again;
            CHECK(encode_vector(raw.data(), w, h, again) == OK && again == stream);
        }
        cov.groups += encs.groups;
        cov.gw8_groups += encs.gw8_groups;
        cov.run_groups += encs.run_groups;
        cov.mask_groups += encs.mask_groups;
        cov.copy_up_groups += encs.copy_up_groups;
        cov.qoi_index += encs.qoi_index;
        cov.qoi_diff += encs.qoi_diff;
        cov.qoi_luma += encs.qoi_luma;
        cov.qoi_rgb += encs.qoi_rgb;
        cov.raw_tail_pixels += encs.raw_tail_pixels;
        cov.changed_pixels += encs.changed_pixels;
        ++cases;
    }
    std::printf("   fuzz cases=%d groups=%llu gw8=%llu run=%llu mask=%llu copyUp=%llu "
                "qoi(index=%llu diff=%llu luma=%llu rgb=%llu) tail=%llu changed=%llu\n",
                cases, (unsigned long long)cov.groups, (unsigned long long)cov.gw8_groups,
                (unsigned long long)cov.run_groups, (unsigned long long)cov.mask_groups,
                (unsigned long long)cov.copy_up_groups, (unsigned long long)cov.qoi_index,
                (unsigned long long)cov.qoi_diff, (unsigned long long)cov.qoi_luma,
                (unsigned long long)cov.qoi_rgb, (unsigned long long)cov.raw_tail_pixels,
                (unsigned long long)cov.changed_pixels);
    CHECK(cases == 320);
    CHECK(cov.gw8_groups > 0 && cov.run_groups > 0 && cov.mask_groups > 0 && cov.copy_up_groups > 0);
    CHECK(cov.qoi_index > 0 && cov.qoi_diff > 0 && cov.qoi_luma > 0 && cov.qoi_rgb > 0);
    CHECK(cov.raw_tail_pixels > 0 && cov.changed_pixels > 0);
    static_assert(sizeof(Encoder) <= kCopyUpBudget + 16384u, "encoder state should stay bounded");
}

int main() {
    std::printf("QNRG v1 RGB8 scalar tests\n");
    test_manual_streams();
    test_run_limits();
    test_copyup_budget();
    test_streaming_and_sink();
    test_errors();
    test_fuzz_roundtrip();
    std::printf("checks=%d failures=%d sizeof(Encoder)=%zu\n", g_checks, g_fails, sizeof(Encoder));
    if (g_fails != 0) {
        std::printf("RESULT: FAIL\n");
        return 1;
    }
    std::printf("RESULT: PASS\n");
    return 0;
}
