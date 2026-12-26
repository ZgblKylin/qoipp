// Independent boundary, error-path and capacity tests against rate8-codec.
// Uses the codec public API from qn_rate8.hpp for the system under test and our
// own rate8_independent.hpp for expected bytes / cross-decoding.
#include "rate8_independent.hpp"
#include "research/qoi-next/rate8/qn_rate8.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

struct Rec {
  std::string kind, test, layout, transform, pattern, expected, actual, detail;
  uint32_t w=0, h=0; long long raw_bytes=0, stream_bytes=0; bool pass=false;
};
static std::vector<Rec> g_recs;
static long long g_boundary_total=0, g_boundary_pass=0, g_error_total=0, g_error_pass=0;

static void addRec(const Rec& r) { g_recs.push_back(r); }

static size_t needRaw(int layout, uint32_t w, uint32_t h) {
  uint64_t p=(uint64_t)w*h, cw=((uint64_t)w+1)/2, ch=((uint64_t)h+1)/2;
  return (size_t)(layout==0 ? p*3 : p + 2*cw*ch);
}

static std::vector<uint8_t> makeRaw(int layout, uint32_t w, uint32_t h, int pattern, uint64_t seed) {
  size_t n = needRaw(layout,w,h); std::vector<uint8_t> raw(n);
  uint64_t x = seed * 0x9E3779B97F4A7C15ULL + 0xD1B54A32D192ED03ULL;
  if (x == 0) x = 1;
  for (size_t i = 0; i < n; ++i) {
    uint32_t v = 0;
    if (pattern == 0) v = 0;
    else if (pattern == 1) v = (uint32_t)((i * 37u + (i >> 5) * 11u + seed * 13u) & 255u);
    else if (pattern == 2) v = ((i & 1u) ? 255u : 0u);
    else { x ^= x << 13; x ^= x >> 7; x ^= x << 17; v = (uint32_t)((x >> 24) & 255u); }
    raw[i] = (uint8_t)v;
  }
  return raw;
}

static const char* layoutName(int l) { return l==0?"rgb24":(l==1?"i420":"nv12"); }

static bool sweepOne(int layout, uint32_t w, uint32_t h, bool green, int pattern, uint64_t seed) {
  using namespace qnrate8;
  Rec r; r.kind="boundary"; r.test="sweep"; r.layout=layoutName(layout); r.w=w; r.h=h; r.transform=green?"1":"0";
  r.pattern=std::to_string(pattern);
  auto raw = makeRaw(layout,w,h,pattern,seed);
  r.raw_bytes=(long long)raw.size();
  rate8indep::Stats ist; auto exp = rate8indep::encode((uint8_t)layout,w,h,green,raw,ist);
  r.stream_bytes=(long long)exp.size();
  bool ok = true; std::string why;
  size_t need=0; Status s0=encode((uint8_t)layout,w,h,green,raw.data(),raw.size(),nullptr,0,&need,nullptr);
  if (!(s0==ERR_CAPACITY && need==exp.size())) { ok=false; why+="query;"; }
  std::vector<uint8_t> small(need>0?need-1:0); size_t smallLen=0;
  if (need>0) { Status ss=encode((uint8_t)layout,w,h,green,raw.data(),raw.size(),small.data(),small.size(),&smallLen,nullptr);
    if (!(ss==ERR_CAPACITY && smallLen==need)) { ok=false; why+="enc_short_cap;"; } }
  std::vector<uint8_t> enc(need?need:1); size_t outLen=0; Stats cst;
  Status es=encode((uint8_t)layout,w,h,green,raw.data(),raw.size(),enc.data(),need,&outLen,&cst);
  enc.resize(outLen);
  if (!(es==OK && outLen==need)) { ok=false; why+="enc;"; }
  if (enc != exp) { ok=false; why+="byte_exact;"; }
  if (!(cst.payload_bits==ist.payload_bits && cst.blocks==ist.blocks && cst.raw_tail_samples==ist.raw_tail)) { ok=false; why+="enc_stats;"; }
  for (int tag=0; tag<8; ++tag) { int width = tag==0?0:tag+1; if (cst.tag_count[tag]!=ist.hist[width]) { ok=false; why+="tag_count;"; } }
  // Codec decode into exact buffer.
  std::vector<uint8_t> back(raw.size()); size_t rl=0; Stats dst; Header dh;
  Status ds=decode(enc.data(),enc.size(),back.data(),back.size(),&rl,&dst,&dh);
  if (!(ds==OK && rl==raw.size() && back==raw)) { ok=false; why+="codec_decode;"; }
  // Independent decode of the codec stream.
  std::vector<uint8_t> ib; rate8indep::Info info; std::string err;
  if (!rate8indep::decode(enc,ib,info,err) || ib!=raw) { ok=false; why+="indep_decode;"; }
  // Capacity query and short output buffer.
  size_t qrl=0; Status qs=decode(enc.data(),enc.size(),nullptr,0,&qrl,nullptr,nullptr);
  if (!(qs==ERR_CAPACITY && qrl==raw.size())) { ok=false; why+="dec_query;"; }
  if (!raw.empty()) {
    std::vector<uint8_t> tiny(raw.size()-1); size_t tl=0;
    Status ts=decode(enc.data(),enc.size(),tiny.data(),tiny.size(),&tl,nullptr,nullptr);
    if (!(ts==ERR_CAPACITY && tl==raw.size())) { ok=false; why+="dec_short_cap;"; }
  }
  std::vector<uint8_t> big(raw.size()+9); size_t bl=0;
  Status bs=decode(enc.data(),enc.size(),big.data(),big.size(),&bl,nullptr,nullptr);
  if (!(bs==OK && bl==raw.size() && std::memcmp(big.data(),raw.data(),raw.size())==0)) { ok=false; why+="dec_extra_cap;"; }
  r.pass=ok; r.detail=why;
  addRec(r); g_boundary_total++; if (ok) g_boundary_pass++;
  if (!ok) std::fprintf(stderr, "BOUNDARY FAIL %s %dx%d green=%d pattern=%d: %s\n", r.layout.c_str(), w,h,(int)green,pattern,why.c_str());
  return ok;
}

static void expectStatus(const std::string& kind, const std::string& name, const std::vector<uint8_t>& s, const char* expected) {
  using namespace qnrate8;
  std::vector<uint8_t> out(4u << 20, 0); size_t rl=0; Stats st; Header hd;
  uint8_t dummy = 0;
  Status ss = decode(s.empty() ? &dummy : s.data(), s.size(), out.data(), out.size(), &rl, &st, &hd);
  const char* actual = status_name(ss);
  Rec r; r.kind=kind; r.test=name; r.expected=expected; r.actual=actual;
  r.pass = std::strcmp(expected, actual) == 0;
  if (!r.pass) r.detail = "stream_len=" + std::to_string(s.size());
  addRec(r); g_error_total++; if (r.pass) g_error_pass++;
  if (!r.pass) std::fprintf(stderr, "ERROR-TEST FAIL %s: expected %s actual %s (len=%zu)\n", name.c_str(), expected, actual, s.size());
}

static void expectEncodeStatus(const std::string& name, qnrate8::Status actual, const char* expected) {
  using namespace qnrate8;
  Rec r; r.kind="encode_api"; r.test=name; r.expected=expected; r.actual=status_name(actual); r.pass=std::strcmp(expected,r.actual.c_str())==0;
  addRec(r); g_error_total++; if (r.pass) g_error_pass++;
  if (!r.pass) std::fprintf(stderr, "ENCODE-API FAIL %s: expected %s actual %s\n", name.c_str(), expected, r.actual.c_str());
}

static bool runErrorTests() {
  using namespace qnrate8;
  // Base stream 1: RGB24 8x1 W8, from FORMAT.md sample 1 raw.
  std::vector<uint8_t> raw1;
  for (int i = 1; i <= 8; ++i) { raw1.push_back((uint8_t)i); raw1.push_back(10); raw1.push_back(0); }
  rate8indep::Stats ist; auto base = rate8indep::encode(0, 8, 1, false, raw1, ist);
  auto rawI = makeRaw(1, 3, 3, 3, 77);
  rate8indep::Stats ist2; auto baseI = rate8indep::encode(1, 3, 3, false, rawI, ist2);
  auto put32 = [](std::vector<uint8_t>& v, size_t o, uint32_t x) { for (int i=0;i<4;++i) v[o+i]=(uint8_t)(x>>(8*i)); };
  auto put64 = [](std::vector<uint8_t>& v, size_t o, uint64_t x) { for (int i=0;i<8;++i) v[o+i]=(uint8_t)(x>>(8*i)); };
  auto get64 = [](const std::vector<uint8_t>& v, size_t o) { uint64_t x=0; for (int i=0;i<8;++i) x |= (uint64_t)v[o+i]<<(8*i); return x; };
  auto fixHeader = [&](std::vector<uint8_t>& v) { put32(v, 28, qnrate8::crc32_ieee(v.data(), 28)); };
  auto fixPayloadCrc = [&](std::vector<uint8_t>& v) { size_t pb=(size_t)((get64(v,16)+7)/8); put32(v,24,qnrate8::crc32_ieee(v.data()+32,pb)); };
  expectStatus("error", "valid_baseline", base, "OK");
  for (size_t k : {0u, 1u, 3u, 4u, 20u, 31u, 40u}) {
    std::vector<uint8_t> t(base.begin(), base.begin() + k);
    expectStatus("error", "truncated_len_" + std::to_string(k), t, "ERR_TRUNCATED");
  }
  { auto t=base; t[0]^=1; expectStatus("error", "bad_magic", t, "ERR_MAGIC"); }
  { std::vector<uint8_t> t(base.begin(), base.begin()+4); t[0]^=1; expectStatus("error", "bad_magic_len4", t, "ERR_MAGIC"); }
  { auto t=base; t[8]^=1; expectStatus("error", "width_without_header_crc_fix", t, "ERR_HEADER_CRC"); }
  { auto t=base; t[28]^=1; expectStatus("error", "stored_header_crc_flip", t, "ERR_HEADER_CRC"); }
  { auto t=base; t[4]=2; expectStatus("error", "version_without_header_crc_fix", t, "ERR_HEADER_CRC"); }
  { auto t=base; t[4]=2; fixHeader(t); expectStatus("error", "bad_version", t, "ERR_VERSION"); }
  { auto t=base; t[7]=31; fixHeader(t); expectStatus("error", "bad_header_bytes", t, "ERR_HEADER_BYTES"); }
  { auto t=base; t[5]=3; fixHeader(t); expectStatus("error", "bad_layout", t, "ERR_LAYOUT"); }
  { auto t=base; t[6]=0; fixHeader(t); expectStatus("error", "flags_block8_cleared", t, "ERR_FLAGS"); }
  { auto t=base; t[6]=0x05; fixHeader(t); expectStatus("error", "flags_unknown_bit2", t, "ERR_FLAGS"); }
  { auto t=base; t[6]=0x81; fixHeader(t); expectStatus("error", "flags_unknown_bit7", t, "ERR_FLAGS"); }
  { auto t=baseI; t[6]=0x03; fixHeader(t); expectStatus("error", "green_transform_on_i420", t, "ERR_FLAGS"); }
  { auto t=base; put32(t,8,0); fixHeader(t); expectStatus("error", "width_zero", t, "ERR_DIMENSIONS"); }
  { auto t=base; put32(t,12,0); fixHeader(t); expectStatus("error", "height_zero", t, "ERR_DIMENSIONS"); }
  { auto t=base; put32(t,8,(1u<<24)+1); fixHeader(t); expectStatus("error", "width_gt_2pow24", t, "ERR_DIMENSIONS"); }
  { auto t=base; put32(t,12,(1u<<24)+1); fixHeader(t); expectStatus("error", "height_gt_2pow24", t, "ERR_DIMENSIONS"); }
  { auto t=base; put64(t,16,UINT64_MAX); fixHeader(t); expectStatus("error", "payload_bits_u64max_overflow", t, "ERR_OVERFLOW"); }
  { auto t=base; t.push_back(0); expectStatus("error", "trailing_zero_byte", t, "ERR_TRAILING"); }
  { auto t=base; t.push_back(0x5A); expectStatus("error", "trailing_nonzero_byte", t, "ERR_TRAILING"); }
  { auto t=base; t.back()^=1; expectStatus("error", "payload_byte_flip", t, "ERR_PAYLOAD_CRC"); }
  { auto t=base; t[24]^=1; fixHeader(t); expectStatus("error", "payload_crc_field_flip", t, "ERR_PAYLOAD_CRC"); }
  { auto t=base; t.back()^=0x80; fixPayloadCrc(t); fixHeader(t); expectStatus("error", "nonzero_padding_bit", t, "ERR_PADDING"); }
  { auto t=base; put64(t,16,66); fixHeader(t); expectStatus("error", "payload_bits_plus1", t, "ERR_BITS"); }
  { auto t=base; put64(t,16,72); fixHeader(t); expectStatus("error", "payload_bits_plus7", t, "ERR_BITS"); }
  { std::vector<uint8_t> t(base.begin(), base.begin()+32); put64(t,16,0); put32(t,24,0); fixHeader(t); expectStatus("error", "payload_bits_zero_no_payload", t, "ERR_BITS"); }
  { std::vector<uint8_t> t(base.begin(), base.begin()+40); put64(t,16,64); put32(t,24,qnrate8::crc32_ieee(t.data()+32,8)); fixHeader(t); expectStatus("error", "payload_bits_minus1_truncated_payload", t, "ERR_BITS"); }
  // Encode API boundary/error checks.
  auto raw = raw1; size_t need=0;
  (void)encode(0,8,1,false,raw.data(),raw.size(),nullptr,0,&need,nullptr);
  expectEncodeStatus("encode_layout_3", encode(3,8,1,false,raw.data(),raw.size(),nullptr,0,nullptr,nullptr), "ERR_LAYOUT");
  expectEncodeStatus("encode_width_zero", encode(0,0,1,false,raw.data(),raw.size(),nullptr,0,nullptr,nullptr), "ERR_DIMENSIONS");
  expectEncodeStatus("encode_height_zero", encode(0,8,0,false,raw.data(),raw.size(),nullptr,0,nullptr,nullptr), "ERR_DIMENSIONS");
  expectEncodeStatus("encode_width_gt_max", encode(0,(1u<<24)+1,1,false,raw.data(),raw.size(),nullptr,0,nullptr,nullptr), "ERR_DIMENSIONS");
  expectEncodeStatus("encode_height_gt_max", encode(0,8,(1u<<24)+1,false,raw.data(),raw.size(),nullptr,0,nullptr,nullptr), "ERR_DIMENSIONS");
  expectEncodeStatus("encode_green_on_i420", encode(1,3,3,true,rawI.data(),rawI.size(),nullptr,0,nullptr,nullptr), "ERR_FLAGS");
  expectEncodeStatus("encode_raw_size_minus1", encode(0,8,1,false,raw.data(),raw.size()-1,nullptr,0,nullptr,nullptr), "ERR_RAW_SIZE");
  expectEncodeStatus("encode_raw_size_plus1", encode(0,8,1,false,raw.data(),raw.size()+1,nullptr,0,nullptr,nullptr), "ERR_RAW_SIZE");
  expectEncodeStatus("encode_raw_null", encode(0,8,1,false,nullptr,0,nullptr,0,nullptr,nullptr), "ERR_ARG");
  expectEncodeStatus("encode_out_null_cap_enough", encode(0,8,1,false,raw.data(),raw.size(),nullptr,need,nullptr,nullptr), "ERR_ARG");
  { std::vector<uint8_t> shortOut(need-1); size_t ol=0; Status st=encode(0,8,1,false,raw.data(),raw.size(),shortOut.data(),shortOut.size(),&ol,nullptr);
    expectEncodeStatus("encode_out_short_returns_capacity", st, "ERR_CAPACITY"); if (ol != need) { g_error_total++; g_error_pass -= 0; std::fprintf(stderr,"encode short out_len mismatch %zu vs %zu\n",ol,need); } }
  // Decode null output pointers are handled by sweep capacity checks; add direct cases.
  { size_t rl=123; Status st=decode(base.data(),base.size(),nullptr,0,&rl,nullptr,nullptr);
    expectEncodeStatus("decode_null_raw_query_capacity", st, "ERR_CAPACITY"); }
  { size_t rl=0; Status st=decode(nullptr,base.size(),nullptr,0,&rl,nullptr,nullptr); expectEncodeStatus("decode_null_stream", st, "ERR_ARG"); }
  return true;
}

static void writeCsv(const std::string& path) {
  std::ofstream f(path);
  f << "kind,test,layout,width,height,transform,pattern,raw_bytes,stream_bytes,expected,actual,pass,detail\n";
  for (const Rec& r : g_recs) {
    f << r.kind << ',' << r.test << ',' << r.layout << ',' << r.w << ',' << r.h << ',' << r.transform << ',' << r.pattern << ','
      << r.raw_bytes << ',' << r.stream_bytes << ',' << r.expected << ',' << r.actual << ',' << (r.pass?1:0) << ',' << r.detail << '\n';
  }
}

int main(int argc, char** argv) {
  std::string outPath = argc > 1 ? argv[1] : "api_tests.csv";
  static const uint32_t dims[][2] = {
    {1,1},{1,2},{1,7},{1,8},{1,9},{2,1},{2,2},{3,1},{3,3},{4,4},{5,3},{7,1},{7,5},
    {8,1},{8,2},{8,3},{9,1},{9,2},{9,9},{14,3},{15,1},{15,4},{16,1},{16,2},{17,1},{17,5},
    {31,2},{32,2},{33,1},{33,7},{47,3},{63,1},{64,1},{65,3},{127,2},{128,1},{129,1},{129,3},
    {255,2},{257,1},{257,5},{511,2},{513,1},{3841,17},{17,3841},{4097,3},{3,4097}
  };
  for (const auto& d : dims) {
    for (int layout = 0; layout < 3; ++layout) {
      for (int gi = 0; gi < (layout == 0 ? 2 : 1); ++gi) {
        bool green = gi == 1;
        for (int pattern = 0; pattern < 4; ++pattern) {
          uint64_t seed = (uint64_t)d[1] * 1000003ull + layout * 17ull + gi * 7ull + pattern;
          sweepOne(layout, d[0], d[1], green, pattern, seed);
        }
      }
    }
  }
  runErrorTests();
  writeCsv(outPath);
  std::printf("BOUNDARY total=%lld pass=%lld | ERROR/API total=%lld pass=%lld | all_records=%zu\n",
              g_boundary_total, g_boundary_pass, g_error_total, g_error_pass, g_recs.size());
  std::printf("SUMMARY_JSON {\"boundary_total\":%lld,\"boundary_pass\":%lld,\"error_total\":%lld,\"error_pass\":%lld}\n",
              g_boundary_total, g_boundary_pass, g_error_total, g_error_pass);
  return (g_boundary_total == g_boundary_pass && g_error_total == g_error_pass) ? 0 : 6;
}
