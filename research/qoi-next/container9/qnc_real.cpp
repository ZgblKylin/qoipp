// Real-sample container trial: legacy encode -> QNC1 migration -> streaming decode.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "qnc_container.hpp"
#include "qnc_legacy.hpp"
#include "qnc_stream.hpp"
#include "../yuv8/src/yuv8_codec.hpp"
#include "../yuv9/src/yuv9_codec.hpp"

namespace {

bool rgb_sink_write(void* ctx, const uint8_t* d, size_t n) {
    auto* v = static_cast<std::vector<uint8_t>*>(ctx);
    v->insert(v->end(), d, d + n);
    return true;
}

struct I420Source8 : yuv8::RowSource {
    const uint8_t* raw;
    size_t pos = 0;
    explicit I420Source8(const uint8_t* p) : raw(p) {}
    void read(uint8_t* dst, size_t len) override {
        std::memcpy(dst, raw + pos, len);
        pos += len;
    }
};
struct I420Sink8 : yuv8::ByteSink {
    std::vector<uint8_t>* out;
    explicit I420Sink8(std::vector<uint8_t>* o) : out(o) {}
    void write(const uint8_t* d, size_t n) override { out->insert(out->end(), d, d + n); }
};
struct I420Source9 : yuv9::RowSource {
    const uint8_t* raw;
    size_t pos = 0;
    explicit I420Source9(const uint8_t* p) : raw(p) {}
    void read(uint8_t* dst, size_t len) override {
        std::memcpy(dst, raw + pos, len);
        pos += len;
    }
};
struct I420Sink9 : yuv9::ByteSink {
    std::vector<uint8_t>* out;
    explicit I420Sink9(std::vector<uint8_t>* o) : out(o) {}
    void write(const uint8_t* d, size_t n) override { out->insert(out->end(), d, d + n); }
};

bool read_file(const std::string& path, std::vector<uint8_t>* out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    const std::streamoff n = f.tellg();
    if (n < 0) return false;
    f.seekg(0, std::ios::beg);
    out->resize((size_t)n);
    if (n > 0) f.read(reinterpret_cast<char*>(out->data()), n);
    return (bool)f || f.eof();
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> v;
    size_t p = 0;
    while (true) {
        const size_t q = s.find(sep, p);
        if (q == std::string::npos) { v.push_back(s.substr(p)); break; }
        v.push_back(s.substr(p, q - p));
        p = q + 1;
    }
    return v;
}

struct ChunkResult {
    bool ok = false;
    size_t feed_calls = 0;
    std::string err;
};

ChunkResult decode_chunked(const std::vector<uint8_t>& stream, const std::vector<uint8_t>& raw,
                           size_t chunk_size, double* ms_out) {
    ChunkResult r;
    std::vector<uint8_t> out(raw.size(), 0xA5);
    qnc::StreamDecoder dec(out.data(), out.size());
    const auto t0 = std::chrono::steady_clock::now();
    qnc::Status st = qnc::NEED_MORE;
    for (size_t p = 0; p < stream.size(); p += chunk_size) {
        const size_t n = chunk_size < stream.size() - p ? chunk_size : stream.size() - p;
        st = dec.feed(stream.data() + p, n);
        ++r.feed_calls;
        if (st != qnc::NEED_MORE) break;
    }
    if (st == qnc::NEED_MORE) st = dec.finish();
    const auto t1 = std::chrono::steady_clock::now();
    if (ms_out) *ms_out = std::chrono::duration<double, std::milli>(t1 - t0).count();
    r.ok = (st == qnc::OK) && dec.committed() && (out.size() == raw.size()) &&
           (raw.empty() || std::memcmp(out.data(), raw.data(), raw.size()) == 0);
    if (!r.ok) {
        std::ostringstream os;
        os << "chunk=" << chunk_size << " status=" << qnc::status_name(st) << " phase=" << dec.phase()
           << " off=" << dec.failure_offset();
        r.err = os.str();
    }
    return r;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: %s <manifest.tsv> <out.csv> <rgb8|yuv8|yuv9> <chunk_ids_csv_or_-> [yuv9flags]\n", argv[0]);
        return 2;
    }
    const std::string manifest_path = argv[1], out_csv = argv[2], mode = argv[3];
    const std::string chunk_ids = argv[4];
    const int yuv9_flags = argc > 5 ? std::atoi(argv[5]) : 7;
    const std::vector<std::string> chunk_set = (chunk_ids == "-") ? std::vector<std::string>() : split(chunk_ids, ',');

    std::ifstream mf(manifest_path);
    if (!mf) { std::fprintf(stderr, "cannot open manifest\n"); return 2; }
    std::ofstream of(out_csv);
    if (!of) { std::fprintf(stderr, "cannot open output\n"); return 2; }
    of << "mode,id,category,group,width,height,raw_bytes,legacy_bytes,qnc_bytes,payload_bits,payload_bytes,pad_bits,"
          "qnc_layout,qnc_flags,syntax,features,legacy_flags,header_crc32,tail_crc32,header_ok,parse_status,"
          "migrate_status,stream_total_eq,whole_status,whole_committed,whole_exact,chunk_sizes,chunk_tests,chunk_pass,"
          "encode_ms,migrate_ms,decode_ms,one_byte_ms\n";

    std::string line;
    std::getline(mf, line);  // header
    size_t rows = 0, pass = 0;
    while (std::getline(mf, line)) {
        if (line.empty()) continue;
        const std::vector<std::string> c = split(line, '\t');
        if (c.size() < 10) continue;
        const std::string id = c[0], category = c[1], group = c[2], layout = c[3];
        const uint32_t w = (uint32_t)std::stoul(c[4]), h = (uint32_t)std::stoul(c[5]);
        const std::string raw_path = c[7];
        if (mode == "rgb8" && layout != "rgb24") continue;
        if ((mode == "yuv8" || mode == "yuv9") && layout != "i420") continue;
        std::vector<uint8_t> raw;
        if (!read_file(raw_path, &raw)) {
            std::fprintf(stderr, "cannot read raw %s\n", raw_path.c_str());
            continue;
        }
        std::vector<uint8_t> old_stream, q;
        std::string enc_err;
        qnc::Status enc_st = qnc::OK;
        const auto te0 = std::chrono::steady_clock::now();
        uint64_t enc_bits = 0;
        uint8_t legacy_flags = 0;
        if (mode == "rgb8") {
            qnrgb8::Encoder enc;
            qnrgb8::Sink sink{&old_stream, rgb_sink_write};
            const size_t rb = (size_t)w * 3u;
            qnrgb8::Status st = enc.begin(sink, w, h);
            for (uint32_t y = 0; st == qnrgb8::OK && y < h; ++y)
                st = enc.push_row(raw.data() + (size_t)y * rb, rb);
            if (st == qnrgb8::OK) st = enc.finish();
            enc_st = (st == qnrgb8::OK) ? qnc::OK : qnc::ERR_IO;
            enc_bits = enc.payload_bits();
        } else if (mode == "yuv8") {
            try {
                I420Source8 src(raw.data());
                I420Sink8 sink(&old_stream);
                const yuv8::EncodeStats st = yuv8::encodeI420(w, h, src, sink);
                enc_bits = st.payloadBits;
            } catch (const std::exception& e) {
                enc_st = qnc::ERR_IO; enc_err = e.what();
            }
        } else {
            try {
                I420Source9 src(raw.data());
                I420Sink9 sink(&old_stream);
                legacy_flags = (uint8_t)(yuv9_flags & 7);
                const yuv9::EncodeStats st = yuv9::encodeI420(w, h, legacy_flags, src, sink);
                enc_bits = st.payloadBits;
            } catch (const std::exception& e) {
                enc_st = qnc::ERR_IO; enc_err = e.what();
            }
        }
        const auto te1 = std::chrono::steady_clock::now();
        const double encode_ms = std::chrono::duration<double, std::milli>(te1 - te0).count();

        qnc::Status ms = qnc::ERR_ARG;
        const auto tm0 = std::chrono::steady_clock::now();
        if (enc_st == qnc::OK) {
            if (mode == "rgb8") ms = qnc::migrate_qnrg_v1(old_stream.data(), old_stream.size(), &q);
            else if (mode == "yuv8") ms = qnc::migrate_qny8_v1(old_stream.data(), old_stream.size(), &q);
            else ms = qnc::migrate_qny9_v2(old_stream.data(), old_stream.size(), &q);
        }
        const auto tm1 = std::chrono::steady_clock::now();
        const double migrate_ms = std::chrono::duration<double, std::milli>(tm1 - tm0).count();

        qnc::Header hd;
        qnc::Status ps = q.data() ? qnc::parse_header(q.data(), &hd) : qnc::ERR_ARG;
        const bool header_ok = ps == qnc::OK;
        uint32_t hcrc = 0, tcrc = 0;
        uint64_t bits = 0;
        bool total_eq = false;
        if (q.size() >= qnc::kOverheadBytes) {
            hcrc = qnc::get32le(q.data() + 16);
            const qnc::Tail t = qnc::read_tail(q.data() + q.size() - qnc::kTailBytes);
            bits = t.payload_bits; tcrc = t.crc32;
            const uint64_t pb = (bits + 7u) / 8u;
            total_eq = (pb <= (uint64_t)(size_t)-1 - 32u) && ((uint64_t)q.size() == 32u + pb) &&
                       (q.size() == old_stream.size());
            total_eq = total_eq && (tcrc == qnc::crc32_ieee(q.data(), q.size() - 4));
        }
        // Streaming decode of the whole QNC1 stream in one feed call.
        const auto td0 = std::chrono::steady_clock::now();
        std::vector<uint8_t> out;
        if (header_ok) out.assign(raw.size(), 0xA5);
        qnc::StreamDecoder dec(out.empty() ? nullptr : out.data(), out.size());
        qnc::Status ws = qnc::ERR_ARG;
        if (q.size() >= 20) {
            ws = dec.feed(q.data(), q.size());
            if (ws == qnc::NEED_MORE) ws = dec.finish();
        }
        const bool whole_committed = dec.committed();
        const bool whole_exact = (ws == qnc::OK) && whole_committed && out.size() == raw.size() &&
                                 (raw.empty() || std::memcmp(out.data(), raw.data(), raw.size()) == 0);
        const auto td1 = std::chrono::steady_clock::now();
        const double decode_ms = std::chrono::duration<double, std::milli>(td1 - td0).count();

        std::string chunk_sizes = "all";
        int chunk_tests = 1, chunk_pass = whole_exact ? 1 : 0;
        double one_byte_ms = -1.0;
        bool in_subset = false;
        for (const std::string& s : chunk_set) if (s == id) in_subset = true;
        if (in_subset && header_ok && q.size() >= 32) {
            chunk_sizes = "";
            const size_t sizes[] = {1, 3, 7, 64, 257, 4096};
            chunk_tests = 0; chunk_pass = 0;
            for (size_t cs : sizes) {
                double ms = 0.0;
                ChunkResult cr = decode_chunked(q, raw, cs, &ms);
                ++chunk_tests;
                if (cr.ok) ++chunk_pass;
                if (cs == 1) one_byte_ms = ms;
                if (!chunk_sizes.empty()) chunk_sizes += ";";
                chunk_sizes += std::to_string(cs);
                if (!cr.ok) std::fprintf(stderr, "%s %s %s\n", id.c_str(), mode.c_str(), cr.err.c_str());
            }
            chunk_sizes += ";all";
            ++chunk_tests; ++chunk_pass;  // whole was tested above
        }

        const bool all_pass = enc_st == qnc::OK && ms == qnc::OK && header_ok && total_eq && whole_exact &&
                              chunk_pass == chunk_tests && chunk_tests > 0;
        if (all_pass) ++pass;
        ++rows;
        of << mode << ',' << id << ',' << category << ',' << group << ',' << w << ',' << h << ','
           << raw.size() << ',' << old_stream.size() << ',' << q.size() << ',' << bits << ','
           << ((bits + 7u) / 8u) << ',' << (((bits + 7u) / 8u) * 8u - bits) << ','
           << (int)hd.layout << ',' << hd.flags << ',' << (int)qnc::syntax_of(hd.flags) << ','
           << (int)(hd.flags & qnc::kFeatureMask) << ',' << (int)legacy_flags << ',' << hcrc << ',' << tcrc << ','
           << (header_ok ? 1 : 0) << ',' << qnc::status_name(ps) << ',' << qnc::status_name(ms) << ','
           << (total_eq ? 1 : 0) << ',' << qnc::status_name(ws) << ',' << (whole_committed ? 1 : 0) << ','
           << (whole_exact ? 1 : 0) << ',' << chunk_sizes << ',' << chunk_tests << ',' << chunk_pass << ','
           << encode_ms << ',' << migrate_ms << ',' << decode_ms << ',' << one_byte_ms << '\n';
        if (!all_pass) std::fprintf(stderr, "FAIL %s %s enc=%d(%s) mig=%s hdr=%s total=%d whole=%s committed=%d exact=%d chunk=%d/%d\n",
                                    id.c_str(), mode.c_str(), (int)enc_st, enc_err.c_str(), qnc::status_name(ms),
                                    qnc::status_name(ps), (int)total_eq, qnc::status_name(ws), (int)whole_committed,
                                    (int)whole_exact, chunk_pass, chunk_tests);
    }
    of.close();
    std::printf("mode=%s rows=%zu pass=%zu csv=%s\n", mode.c_str(), rows, pass, out_csv.c_str());
    return pass == rows ? 0 : 1;
}
