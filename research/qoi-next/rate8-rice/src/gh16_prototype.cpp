// Scalar GH16 / GH16+run round-trip prototype and round-7 validation harness.
// No SIMD/intrinsics. Format is a research-only container: 32-byte header + LSB-first bits.
#include <bits/stdc++.h>
#include <filesystem>
#include <chrono>
using namespace std;
namespace fs = std::filesystem;

struct Error : runtime_error { using runtime_error::runtime_error; };

struct BW {
  vector<uint8_t> out; uint64_t acc = 0; int nbits = 0; uint64_t written = 0;
  void put(uint32_t v, int n) {
    if (n == 0) return;
    uint64_t mask = (n >= 32) ? 0xFFFFFFFFULL : ((1ULL << n) - 1);
    acc |= (uint64_t)(v & mask) << nbits; nbits += n; written += n;
    while (nbits >= 8) { out.push_back((uint8_t)(acc & 0xff)); acc >>= 8; nbits -= 8; }
  }
  void putZero(int n) { while (n >= 32) { put(0, 32); n -= 32; } if (n > 0) put(0, n); }
  vector<uint8_t> finish() { if (nbits > 0) { out.push_back((uint8_t)(acc & 0xff)); acc = 0; nbits = 0; } return out; }
};

struct BR {
  const uint8_t* p = nullptr; size_t size = 0, pos = 0; uint64_t acc = 0; int nbits = 0;
  BR(const uint8_t* p_, size_t n) : p(p_), size(n), pos(32) {}
  uint32_t get(int n) {
    if (n == 0) return 0;
    while (nbits < n) { if (pos >= size) throw Error("truncated"); acc |= (uint64_t)p[pos++] << nbits; nbits += 8; }
    uint64_t mask = (1ULL << n) - 1; uint32_t v = (uint32_t)(acc & mask); acc >>= n; nbits -= n; return v;
  }
  void finish() { if (pos != size || nbits >= 8 || acc != 0) throw Error("padding_or_trailing"); }
};

static const int kWidth[8] = {0, 2, 3, 4, 5, 6, 7, 8};
static inline int widthOf(int v) { return v == 0 ? 0 : v < 4 ? 2 : v < 8 ? 3 : v < 16 ? 4 : v < 32 ? 5 : v < 64 ? 6 : v < 128 ? 7 : 8; }
static inline int tagOfWidth(int w) { for (int i = 0; i < 8; ++i) if (kWidth[i] == w) return i; throw Error("bad_width"); }
static inline int zig(int d) { return d >= 0 ? 2 * d : -2 * d - 1; }
static inline int unzig(int u) { return (u >> 1) ^ -(u & 1); }

static uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

struct Planar { vector<uint8_t> p[3]; int w[3] = {0, 0, 0}, h[3] = {0, 0, 0}; };
static Planar makePlanar(const vector<uint8_t>& raw, int w, int h, int layout, bool green) {
  Planar P; size_t pix = (size_t)w * h; int cw = (w + 1) / 2, ch = (h + 1) / 2; size_t cs = (size_t)cw * ch;
  if (layout == 2) {
    if (raw.size() != pix * 3) throw Error("rgb24 length");
    for (int c = 0; c < 3; ++c) { P.p[c].resize(pix); P.w[c] = w; P.h[c] = h; }
    if (green) for (size_t i = 0; i < pix; ++i) { int R = raw[3*i], G = raw[3*i+1], B = raw[3*i+2]; P.p[0][i] = (uint8_t)(R - G); P.p[1][i] = (uint8_t)G; P.p[2][i] = (uint8_t)(B - G); }
    else for (size_t i = 0; i < pix; ++i) { P.p[0][i] = raw[3*i]; P.p[1][i] = raw[3*i+1]; P.p[2][i] = raw[3*i+2]; }
  } else {
    if (raw.size() != pix + 2 * cs) throw Error(layout == 0 ? "i420 length" : "nv12 length");
    P.p[0].assign(raw.begin(), raw.begin() + pix); P.w[0] = w; P.h[0] = h;
    P.p[1].resize(cs); P.p[2].resize(cs); P.w[1] = P.w[2] = cw; P.h[1] = P.h[2] = ch;
    if (layout == 0) { memcpy(P.p[1].data(), raw.data() + pix, cs); memcpy(P.p[2].data(), raw.data() + pix + cs, cs); }
    else { for (size_t i = 0; i < cs; ++i) { P.p[1][i] = raw[pix + 2*i]; P.p[2][i] = raw[pix + 2*i + 1]; } }
  }
  return P;
}

static vector<uint8_t> headerOf(int variant, int layout, int w, int h) {
  vector<uint8_t> hd(32, 0); hd[0] = 'Q'; hd[1] = 'N'; hd[2] = 'X'; hd[3] = '7'; hd[4] = 1; hd[5] = (uint8_t)variant; hd[6] = (uint8_t)layout; wr32(&hd[8], (uint32_t)w); wr32(&hd[12], (uint32_t)h); return hd;
}

struct Encoder {
  BW bw; int variant, layout, W, H; Planar P; long long runLen = 0, zeroBlocks = 0;
  Encoder(int v, int l, int w, int h, const vector<uint8_t>& raw) : variant(v), layout(l), W(w), H(h) { P = makePlanar(raw, w, h, l, l == 2 && v != 0); }
  bool runAware() const { return variant == 3; }
  void flushRun() { if (!runAware()) return; if (runLen >= 4) { bw.put(15, 4); bw.put((uint32_t)(runLen - 4), 8); } else for (long long i = 0; i < runLen; ++i) bw.put(0, 4); runLen = 0; }
  void chunkW8(int c, int row, int x) {
    int w = P.w[c]; const uint8_t* rowp = P.p[c].data() + (size_t)row * w; int len = min(16, w - x);
    int prev = x == 0 ? 0 : rowp[x - 1];
    int j = 0;
    for (; j + 8 <= len; j += 8) {
      int u[8]; int m = 0;
      for (int i = 0; i < 8; ++i) { int val = rowp[x + j + i]; int d = (int8_t)(val - prev); prev = val; u[i] = zig(d); m |= u[i]; }
      int ww = widthOf(m); bw.put((uint32_t)tagOfWidth(ww), 3); if (ww) for (int i = 0; i < 8; ++i) bw.put((uint32_t)u[i], ww);
    }
    for (; j < len; ++j) { int val = rowp[x + j]; bw.put((uint32_t)val, 8); prev = val; }
  }
  void putH16(const uint8_t* p, int prev) {
    int u[16]; long long s[7] = {}; int m = 0;
    for (int i = 0; i < 16; ++i) { int val = p[i]; int d = (int8_t)(val - prev); prev = val; u[i] = zig(d); m |= u[i]; for (int k = 0; k < 7; ++k) s[k] += (u[i] >> k); }
    int ww = widthOf(m); long long fixed = 16LL * ww; long long best = fixed; int bk = -1;
    for (int k = 0; k < 7; ++k) { long long cost = 16LL * (1 + k) + s[k]; if (cost < best) { best = cost; bk = k; } }
    if (bk < 0) { bw.put((uint32_t)tagOfWidth(ww), 4); if (ww) for (int i = 0; i < 16; ++i) bw.put((uint32_t)u[i], ww); }
    else { bw.put((uint32_t)(8 + bk), 4); for (int i = 0; i < 16; ++i) { int q = u[i] >> bk; bw.putZero(q); bw.put(1, 1); if (bk) bw.put((uint32_t)(u[i] & ((1 << bk) - 1)), bk); } }
  }
  void chunkH(int c, int row, int x) {
    int w = P.w[c]; if (x >= w) return;
    const uint8_t* rowp = P.p[c].data() + (size_t)row * w; int len = min(16, w - x);
    if (runAware() && len == 16) {
      int prevAt = x == 0 ? 0 : rowp[x - 1]; bool zero = true; for (int i = 0; i < 16; ++i) if (rowp[x + i] != prevAt) { zero = false; break; }
      if (zero) { ++zeroBlocks; if (++runLen == 259) flushRun(); return; }
      flushRun();
    }
    if (len < 16) { if (runAware()) flushRun(); for (int i = 0; i < len; ++i) bw.put((uint32_t)rowp[x + i], 8); return; }
    putH16(rowp + x, x == 0 ? 0 : rowp[x - 1]);
  }
  vector<uint8_t> run() {
    if (layout == 2) {
      for (int y = 0; y < H; ++y) { for (int x = 0; x < W; x += 16) for (int c = 0; c < 3; ++c) { if (variant <= 1) chunkW8(c, y, x); else chunkH(c, y, x); } flushRun(); }
    } else {
      int cw = P.w[1];
      for (int y = 0; y < H; y += 2) { for (int x = 0; x < W; x += 32) { for (int r = y; r < min(y + 2, H); ++r) { if (variant <= 1) { chunkW8(0, r, x); if (x + 16 < W) chunkW8(0, r, x + 16); } else { chunkH(0, r, x); chunkH(0, r, x + 16); } } if (variant <= 1) { if (x / 2 < cw) { chunkW8(1, y / 2, x / 2); chunkW8(2, y / 2, x / 2); } } else { chunkH(1, y / 2, x / 2); chunkH(2, y / 2, x / 2); } } flushRun(); }
    }
    vector<uint8_t> payload = bw.finish(); vector<uint8_t> out = headerOf(variant, layout, W, H); out.insert(out.end(), payload.begin(), payload.end()); return out;
  }
};

struct Decoder {
  BR br; int variant, layout, W, H; Planar P; long long pending = 0; long long zeroBlocks = 0;
  Decoder(int v, int l, int w, int h, const vector<uint8_t>& stream) : br(stream.data(), stream.size()), variant(v), layout(l), W(w), H(h) {
    if (stream.size() < 32 || stream[0] != 'Q' || stream[1] != 'N' || stream[2] != 'X' || stream[3] != '7' || stream[4] != 1 || stream[7] != 0) throw Error("bad_header");
    if (stream[5] != v || stream[6] != l) throw Error("header_mismatch");
    if (rd32(&stream[8]) != (uint32_t)w || rd32(&stream[12]) != (uint32_t)h) throw Error("header_dims");
    for (int i = 16; i < 32; ++i) if (stream[i] != 0) throw Error("header_reserved");
    P = makePlanar(vector<uint8_t>(layout == 2 ? (size_t)w*h*3 : (size_t)w*h + 2*(size_t)((w+1)/2)*((h+1)/2)), w, h, l, false);
  }
  bool runAware() const { return variant == 3; }
  void chunkW8(int c, int row, int x) {
    int w = P.w[c]; uint8_t* rowp = P.p[c].data() + (size_t)row * w; int len = min(16, w - x); int prev = x == 0 ? 0 : rowp[x - 1];
    int j = 0;
    for (; j + 8 <= len; j += 8) {
      int tag = br.get(3); int ww = kWidth[tag];
      for (int i = 0; i < 8; ++i) { int u = ww ? br.get(ww) : 0; int d = unzig(u); int val = (uint8_t)(prev + d); rowp[x + j + i] = (uint8_t)val; prev = val; }
    }
    for (; j < len; ++j) { int val = br.get(8); rowp[x + j] = (uint8_t)val; prev = val; }
  }
  void emitZeroBlock(uint8_t* rowp, int x) { int prev = x == 0 ? 0 : rowp[x - 1]; for (int i = 0; i < 16; ++i) rowp[x + i] = (uint8_t)prev; }
  void chunkH(int c, int row, int x) {
    int w = P.w[c]; if (x >= w) return;
    uint8_t* rowp = P.p[c].data() + (size_t)row * w; int len = min(16, w - x);
    if (len < 16) { if (runAware() && pending) throw Error("run_before_tail"); for (int i = 0; i < len; ++i) rowp[x + i] = (uint8_t)br.get(8); return; }
    if (runAware() && pending > 0) { emitZeroBlock(rowp, x); --pending; ++zeroBlocks; return; }
    int tag = br.get(4);
    if (tag == 15) { if (!runAware()) throw Error("invalid_tag_15"); int cnt = (int)br.get(8) + 4; pending = cnt - 1; emitZeroBlock(rowp, x); ++zeroBlocks; return; }
    int prev = x == 0 ? 0 : rowp[x - 1];
    if (tag < 8) {
      int ww = kWidth[tag];
      for (int i = 0; i < 16; ++i) { int u = ww ? br.get(ww) : 0; int d = unzig(u); int val = (uint8_t)(prev + d); rowp[x + i] = (uint8_t)val; prev = val; }
    } else {
      int k = tag - 8;
      for (int i = 0; i < 16; ++i) { int q = 0; while (br.get(1) == 0) { if (++q > 255) throw Error("overlong_unary"); } int rem = k ? br.get(k) : 0; int u = (q << k) | rem; if (u > 255) throw Error("u_gt_255"); int d = unzig(u); int val = (uint8_t)(prev + d); rowp[x + i] = (uint8_t)val; prev = val; }
    }
  }
  vector<uint8_t> run() {
    if (layout == 2) {
      for (int y = 0; y < H; ++y) { for (int x = 0; x < W; x += 16) for (int c = 0; c < 3; ++c) { if (variant <= 1) chunkW8(c, y, x); else chunkH(c, y, x); } if (runAware() && pending) throw Error("run_crosses_row"); }
    } else {
      int cw = P.w[1];
      for (int y = 0; y < H; y += 2) { for (int x = 0; x < W; x += 32) { for (int r = y; r < min(y + 2, H); ++r) { if (variant <= 1) { chunkW8(0, r, x); if (x + 16 < W) chunkW8(0, r, x + 16); } else { chunkH(0, r, x); chunkH(0, r, x + 16); } } if (variant <= 1) { if (x / 2 < cw) { chunkW8(1, y / 2, x / 2); chunkW8(2, y / 2, x / 2); } } else { chunkH(1, y / 2, x / 2); chunkH(2, y / 2, x / 2); } } if (runAware() && pending) throw Error("run_crosses_group"); }
    }
    if (pending) throw Error("pending_run_at_end"); br.finish();
    vector<uint8_t> raw(layout == 2 ? (size_t)W * H * 3 : (size_t)W * H + 2 * (size_t)P.w[1] * P.h[1]);
    if (layout == 2) {
      bool green = variant != 0; size_t pix = (size_t)W * H;
      for (size_t i = 0; i < pix; ++i) { int G = P.p[1][i]; raw[3*i] = green ? (uint8_t)(P.p[0][i] + G) : P.p[0][i]; raw[3*i+1] = (uint8_t)G; raw[3*i+2] = green ? (uint8_t)(P.p[2][i] + G) : P.p[2][i]; }
    } else {
      size_t pix = (size_t)W * H, cs = (size_t)P.w[1] * P.h[1];
      memcpy(raw.data(), P.p[0].data(), pix);
      if (layout == 0) { memcpy(raw.data() + pix, P.p[1].data(), cs); memcpy(raw.data() + pix + cs, P.p[2].data(), cs); }
      else for (size_t i = 0; i < cs; ++i) { raw[pix + 2*i] = P.p[1][i]; raw[pix + 2*i + 1] = P.p[2][i]; }
    }
    return raw;
  }
};

static vector<uint8_t> encodeStream(int variant, int layout, int w, int h, const vector<uint8_t>& raw, uint64_t* payloadBits = nullptr) { Encoder e(variant, layout, w, h, raw); auto out = e.run(); if (payloadBits) *payloadBits = e.bw.written; return out; }
static vector<uint8_t> decodeStream(int variant, int layout, int w, int h, const vector<uint8_t>& stream) { Decoder d(variant, layout, w, h, stream); return d.run(); }

struct Table { vector<string> head; vector<vector<string>> rows; };
static vector<string> splitLine(const string& line) { vector<string> out; string cur; bool q = false; for (size_t i = 0; i < line.size(); ++i) { char c = line[i]; if (q) { if (c == '"') { if (i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; ++i; } else q = false; } else cur += c; } else if (c == '"') q = true; else if (c == ',') { out.push_back(cur); cur.clear(); } else if ((unsigned char)c != 13) cur += c; } out.push_back(cur); return out; }
static Table readCSV(const fs::path& p) { ifstream f(p); if (!f) throw runtime_error("cannot open " + p.string()); Table t; string line; bool first = true; while (getline(f, line)) { if (line.empty()) continue; auto v = splitLine(line); if (first) { t.head = v; first = false; } else t.rows.push_back(v); } return t; }
static int col(const Table& t, const string& name) { for (size_t i = 0; i < t.head.size(); ++i) if (t.head[i] == name) return (int)i; throw runtime_error("missing column " + name); }
static int layoutId(const string& s) { return s == "i420" ? 0 : s == "nv12" ? 1 : 2; }
static const char* variantName(int v) { return v == 0 ? "W8" : v == 1 ? "GW8" : v == 2 ? "GH16" : "GH16run"; }
static int variantId(const string& s) { return s == "W8" ? 0 : s == "GW8" ? 1 : s == "GH16" ? 2 : 3; }

struct Row { string item, category, bucket, layout; int w = 0, h = 0, layoutId = 0; long long pixels = 0, ref = 0; long long expected[4] = {}; long long gh16bits = 0, gh16runbits = 0; vector<uint8_t> raw; };
static vector<Row> loadRows(const fs::path& sizesPath, const fs::path& rawRoot) {
  auto T = readCSV(sizesPath); unordered_map<string, fs::path> rawMap; for (auto& e : fs::recursive_directory_iterator(rawRoot)) if (e.is_regular_file() && e.path().extension() == ".raw") rawMap[e.path().stem().string()] = e.path();
  vector<Row> out; for (auto& r : T.rows) { Row x; x.item = r[col(T,"item")]; x.category = r[col(T,"category")]; x.bucket = r[col(T,"bucket")]; x.layout = r[col(T,"layout")]; x.layoutId = layoutId(x.layout); x.w = stoi(r[col(T,"width")]); x.h = stoi(r[col(T,"height")]); x.pixels = stoll(r[col(T,"pixels")]); x.ref = stoll(r[col(T,"ref")]); x.expected[0] = stoll(r[col(T,"W8")]); x.expected[1] = stoll(r[col(T,"GW8")]); x.expected[2] = stoll(r[col(T,"GH16")]); x.expected[3] = stoll(r[col(T,"GH16run_bytes")]); x.gh16bits = stoll(r[col(T,"GH16_payload_bits")]); x.gh16runbits = stoll(r[col(T,"GH16run_bits")]); string stem = (x.item.rfind("auto_", 0) == 0 ? x.item.substr(5) : x.item) + "_" + x.layout; if (!rawMap.count(stem)) throw runtime_error("no raw " + stem); ifstream f(rawMap[stem], ios::binary); f.seekg(0, ios::end); x.raw.resize((size_t)f.tellg()); f.seekg(0); f.read((char*)x.raw.data(), x.raw.size()); out.push_back(move(x)); } return out;
}

static int cmdVerify(const fs::path& sizesPath, const fs::path& rawRoot, const fs::path& outCsv) {
  auto rows = loadRows(sizesPath, rawRoot); ofstream o(outCsv); o << "item,layout,variant,expected_bytes,encoded_bytes,payload_bits,expected_bits_match,byte_parity,roundtrip,decoded_len\n";
  long long cases = 0, parityOk = 0, rtOk = 0, bitsOk = 0;
  for (auto& r : rows) for (int v = 0; v < 4; ++v) {
    uint64_t bits = 0; auto stream = encodeStream(v, r.layoutId, r.w, r.h, r.raw, &bits);
    bool parity = stream.size() == (size_t)r.expected[v]; bool bitsMatch = (v < 2) ? true : (bits == (uint64_t)(v == 2 ? r.gh16bits : r.gh16runbits)); bool rt = false; size_t dlen = 0; string errtxt;
    try { auto dec = decodeStream(v, r.layoutId, r.w, r.h, stream); dlen = dec.size(); rt = (dec == r.raw); } catch (const exception& e) { errtxt = e.what(); }
    cases++; if (parity) parityOk++; if (rt) rtOk++; if (bitsMatch) bitsOk++;
    o << r.item << ',' << r.layout << ',' << variantName(v) << ',' << r.expected[v] << ',' << stream.size() << ',' << bits << ',' << bitsMatch << ',' << parity << ',' << rt << ',' << dlen << '\n';
    if (!parity || !rt || !bitsMatch) cerr << "FAIL " << r.item << '/' << r.layout << ' ' << variantName(v) << " parity=" << parity << " bits=" << bitsMatch << " rt=" << rt << " " << errtxt << "\n";
  }
  cout << "verify cases=" << cases << " byte_parity=" << parityOk << " bits_match=" << bitsOk << " roundtrip=" << rtOk << "\n"; return (parityOk == cases && rtOk == cases && bitsOk == cases) ? 0 : 1;
}

static int cmdBench(const fs::path& sizesPath, const fs::path& rawRoot, const fs::path& outCsv, int reps) {
  auto rows = loadRows(sizesPath, rawRoot); ofstream o(outCsv); o << "item,category,bucket,layout,variant,raw_bytes,pixels,stream_bytes,encode_ns_min,decode_ns_min,reps,roundtrip\n";
  using clk = chrono::steady_clock;
  for (auto& r : rows) {
    if (r.layout == "nv12") continue;
    for (int v = 0; v < 4; ++v) {
      auto warm = encodeStream(v, r.layoutId, r.w, r.h, r.raw); auto decw = decodeStream(v, r.layoutId, r.w, r.h, warm); if (decw != r.raw) { cerr << "warm roundtrip failed\n"; return 2; }
      double bestE = 1e300, bestD = 1e300;
      for (int rep = 0; rep < reps; ++rep) {
        auto t0 = clk::now(); auto stream = encodeStream(v, r.layoutId, r.w, r.h, r.raw); auto t1 = clk::now(); auto dec = decodeStream(v, r.layoutId, r.w, r.h, stream); auto t2 = clk::now();
        double e = chrono::duration<double, nano>(t1 - t0).count(); double d = chrono::duration<double, nano>(t2 - t1).count(); if (e < bestE) bestE = e; if (d < bestD) bestD = d;
        if (dec != r.raw) { cerr << "timed roundtrip failed\n"; return 2; }
      }
      o << r.item << ',' << r.category << ',' << r.bucket << ',' << r.layout << ',' << variantName(v) << ',' << r.raw.size() << ',' << r.pixels << ',' << warm.size() << ',' << (long long)bestE << ',' << (long long)bestD << ',' << reps << ",1\n";
    }
  }
  cout << "bench done reps=" << reps << "\n"; return 0;
}

static int cmdErrors(const fs::path& sizesPath, const fs::path& rawRoot, const fs::path& outCsv) {
  auto rows = loadRows(sizesPath, rawRoot); ofstream o(outCsv); o << "item,layout,variant,test,param,outcome,message\n";
  map<string, long long> tally;
  auto runCase = [&](Row& r, int v, const vector<uint8_t>& stream, const string& test, const string& param) {
    string outcome = "ok_equal", msg;
    try { auto dec = decodeStream(v, r.layoutId, r.w, r.h, stream); if (dec != r.raw) outcome = "ok_wrong"; } catch (const exception& e) { outcome = "error"; msg = e.what(); if (msg.find('\n') != string::npos) msg = "error"; }
    tally[test + ":" + outcome]++; o << r.item << ',' << r.layout << ',' << variantName(v) << ',' << test << ',' << param << ',' << outcome << ',' << msg << '\n';
  };
  for (size_t ri = 0; ri < rows.size(); ++ri) {
    auto& r = rows[ri];
    for (int v = 0; v < 4; ++v) {
      auto full = encodeStream(v, r.layoutId, r.w, r.h, r.raw);
      for (int cut : {1, 8, (int)(full.size() / 2)}) {
        if ((size_t)cut >= full.size()) continue; vector<uint8_t> t(full.begin(), full.end() - cut); runCase(r, v, t, "truncate", to_string(cut));
      }
    }
  }
  // Bit flips and appended garbage on a deterministic ~10% subset (every 10th row).
  for (size_t ri = 0; ri < rows.size(); ri += 10) {
    auto& r = rows[ri];
    for (int v = 0; v < 4; ++v) {
      auto full = encodeStream(v, r.layoutId, r.w, r.h, r.raw);
      for (double frac : {0.10, 0.50, 0.90}) { size_t pos = 32 + (size_t)((full.size() - 32) * frac); if (pos >= full.size()) continue; auto t = full; t[pos] ^= (uint8_t)(1u << (ri % 8)); runCase(r, v, t, "flip_byte", to_string((int)(frac * 100)) + "%@" + to_string(pos)); }
      auto t = full; t.push_back(0); runCase(r, v, t, "append_1byte", "1");
    }
  }
  for (auto& kv : tally) cout << kv.first << '=' << kv.second << '\n';
  return 0;
}

int main(int argc, char** argv) {
  try {
    if (argc < 2) { cerr << "usage: verify|bench|errors sizes.csv raw-root out.csv [reps]\n"; return 2; }
    string cmd = argv[1]; if (argc < 5) { cerr << "missing args\n"; return 2; }
    fs::path sizes = argv[2], rawRoot = argv[3], out = argv[4];
    if (cmd == "verify") return cmdVerify(sizes, rawRoot, out);
    if (cmd == "bench") return cmdBench(sizes, rawRoot, out, argc >= 6 ? stoi(argv[5]) : 2);
    if (cmd == "errors") return cmdErrors(sizes, rawRoot, out);
    cerr << "unknown command\n"; return 2;
  } catch (const exception& e) { cerr << "fatal: " << e.what() << "\n"; return 2; }
}
