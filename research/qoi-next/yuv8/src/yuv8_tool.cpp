// YUV8 research harness: corpus verification, boundary tests, negative tests, scalar benchmark.
#include "yuv8_codec.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <numeric>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace std;
namespace fs = std::filesystem;
using namespace yuv8;

// ---------------------------------------------------------------------------
// CSV and command-line helpers
// ---------------------------------------------------------------------------
struct CsvTable {
  vector<string> head;
  vector<vector<string>> rows;
};

static vector<string> splitCsv(const string& line) {
  vector<string> out;
  string cur;
  bool quoted = false;
  for (size_t i = 0; i < line.size(); ++i) {
    const char ch = line[i];
    if (quoted) {
      if (ch == '"') {
        if (i + 1 < line.size() && line[i + 1] == '"') { cur.push_back('"'); ++i; }
        else quoted = false;
      } else cur.push_back(ch);
    } else if (ch == '"') {
      quoted = true;
    } else if (ch == ',') {
      out.push_back(cur);
      cur.clear();
    } else if (ch != '\r') {
      cur.push_back(ch);
    }
  }
  out.push_back(cur);
  return out;
}

static CsvTable readCsv(const fs::path& p) {
  ifstream f(p, ios::binary);
  if (!f) throw runtime_error("cannot open CSV: " + p.string());
  CsvTable t;
  string line;
  bool first = true;
  while (getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    vector<string> v = splitCsv(line);
    if (first) { t.head = move(v); first = false; }
    else t.rows.push_back(move(v));
  }
  return t;
}

static int colOf(const CsvTable& t, const string& name) {
  for (size_t i = 0; i < t.head.size(); ++i) if (t.head[i] == name) return (int)i;
  throw runtime_error("missing CSV column: " + name);
}

static const string& cell(const vector<string>& row, int col) {
  if (col < 0 || (size_t)col >= row.size()) throw runtime_error("short CSV row");
  return row[(size_t)col];
}

static string csvQuote(const string& s) {
  if (s.find_first_of(",\"\r\n") == string::npos) return s;
  string q = "\"";
  for (char ch : s) {
    if (ch == '"') q += "\"\"";
    else q.push_back(ch);
  }
  q.push_back('"');
  return q;
}

static void ensureParent(const fs::path& p) {
  const fs::path parent = p.parent_path();
  if (!parent.empty()) fs::create_directories(parent);
}

static vector<uint8_t> readFileBytes(const fs::path& p) {
  ifstream f(p, ios::binary);
  if (!f) throw runtime_error("cannot open: " + p.string());
  f.seekg(0, ios::end);
  const streamoff n = f.tellg();
  if (n < 0) throw runtime_error("cannot size: " + p.string());
  f.seekg(0, ios::beg);
  vector<uint8_t> b((size_t)n);
  if (!b.empty()) {
    f.read((char*)b.data(), (streamsize)b.size());
    if (!f) throw runtime_error("short read: " + p.string());
  }
  return b;
}

struct Args {
  unordered_map<string, vector<string>> opt;
  vector<string> pos;
};
static Args parseArgs(int argc, char** argv, int start) {
  Args a;
  for (int i = start; i < argc; ++i) {
    string s = argv[i];
    if (s.rfind("--", 0) == 0) {
      if (i + 1 >= argc) throw runtime_error("missing value for " + s);
      a.opt[s.substr(2)].push_back(argv[++i]);
    } else a.pos.push_back(s);
  }
  return a;
}
static string oneOpt(const Args& a, const string& k, const string& def = {}) {
  auto it = a.opt.find(k);
  if (it == a.opt.end() || it->second.empty()) {
    if (def.empty() && k != "trace-item" && k != "trace-events") throw runtime_error("missing --" + k);
    return def;
  }
  return it->second[0];
}
static vector<string> manyOpt(const Args& a, const string& k) {
  auto it = a.opt.find(k);
  return it == a.opt.end() ? vector<string>{} : it->second;
}

// ---------------------------------------------------------------------------
// Manifest: review-rate7/i420.csv + round6 streams.csv + round7 holdout_actual.csv
// ---------------------------------------------------------------------------
struct UpRec {
  uint64_t ref = 0, w8 = 0, gh16 = 0, run = 0, up = 0, copy = 0, spanBits = 0, span = 0;
};

struct Meta {
  string id, source, round, category, bucket, group;
  uint32_t width = 0, height = 0, cw = 0, ch = 0;
  uint64_t rawBytes = 0, refQoy = 0;
  uint64_t expW8 = 0, expGh16 = 0, expRun = 0, expUp = 0, expCopy = 0, expSpanBits = 0, expSpan = 0;
  fs::path rawPath;
};

static string reviewGroupOf(const string& id) {
  if (id.rfind("auto_", 0) == 0) return "auto";
  for (const char* p : {"hscreen", "hgame", "hphoto", "hwin"})
    if (id.rfind(p, 0) == 0) return p;
  for (const char* p : {"win", "game", "photo"})
    if (id.rfind(p, 0) == 0) return p;
  return "other";
}

static vector<Meta> loadManifest(const fs::path& upCsv, const fs::path& streamsCsv,
                                 const fs::path& holdoutCsv, const vector<fs::path>& rawRoots) {
  const CsvTable upT = readCsv(upCsv);
  const int ucId = colOf(upT, "id"), ucRef = colOf(upT, "ref"), ucW8 = colOf(upT, "w8");
  const int ucGh = colOf(upT, "gh16"), ucRun = colOf(upT, "run"), ucUp = colOf(upT, "up");
  const int ucCopy = colOf(upT, "copy"), ucSb = colOf(upT, "spanBits"), ucSpan = colOf(upT, "span");
  unordered_map<string, UpRec> up;
  vector<string> order;
  for (const auto& r : upT.rows) {
    const string id = cell(r, ucId);
    if (up.count(id)) throw runtime_error("duplicate i420.csv id: " + id);
    UpRec u;
    u.ref = stoull(cell(r, ucRef)); u.w8 = stoull(cell(r, ucW8)); u.gh16 = stoull(cell(r, ucGh));
    u.run = stoull(cell(r, ucRun)); u.up = stoull(cell(r, ucUp)); u.copy = stoull(cell(r, ucCopy));
    u.spanBits = stoull(cell(r, ucSb)); u.span = stoull(cell(r, ucSpan));
    up[id] = u;
    order.push_back(id);
  }

  unordered_map<string, Meta> byId;
  auto addFrom = [&](const fs::path& p, bool holdout) {
    const CsvTable t = readCsv(p);
    const int cLayout = colOf(t, "layout");
    const int cId = colOf(t, holdout ? "id" : "item");
    const int cW = colOf(t, "width"), cH = colOf(t, "height");
    const int cRef = colOf(t, holdout ? "upstream_bytes" : "ref");
    const int cBucket = colOf(t, holdout ? "group" : "bucket");
    const int cCodec = colOf(t, holdout ? "upstream" : "alt_codec");
    const int cCat = holdout ? colOf(t, "category") : -1;
    for (const auto& r : t.rows) {
      if (cell(r, cLayout) != "i420") continue;
      const string id = cell(r, cId);
      auto it = up.find(id);
      if (it == up.end()) throw runtime_error("metadata id not in i420.csv: " + id);
      if (byId.count(id)) throw runtime_error("duplicate I420 metadata id: " + id);
      if (cell(r, cCodec) != "qoy") throw runtime_error("unexpected reference codec for " + id + ": " + cell(r, cCodec));
      Meta m;
      m.id = id;
      m.source = holdout ? "round7" : "round6";
      m.round = holdout ? "round7" : "round6";
      m.width = (uint32_t)stoul(cell(r, cW));
      m.height = (uint32_t)stoul(cell(r, cH));
      m.cw = (m.width + 1) / 2; m.ch = (m.height + 1) / 2;
      m.rawBytes = (uint64_t)m.width * m.height + 2ull * m.cw * m.ch;
      m.refQoy = stoull(cell(r, cRef));
      if (m.refQoy != it->second.ref)
        throw runtime_error("ref mismatch vs i420.csv for " + id);
      m.expW8 = it->second.w8; m.expGh16 = it->second.gh16; m.expRun = it->second.run;
      m.expUp = it->second.up; m.expCopy = it->second.copy;
      m.expSpanBits = it->second.spanBits; m.expSpan = it->second.span;
      m.category = holdout ? cell(r, cCat) : "round6";
      m.bucket = cell(r, cBucket);
      m.group = reviewGroupOf(id);
      byId[id] = m;
    }
  };
  addFrom(streamsCsv, false);
  addFrom(holdoutCsv, true);
  if (byId.size() != up.size()) throw runtime_error("i420.csv ids not fully covered by metadata");

  unordered_map<string, fs::path> rawByStem;
  for (const auto& root : rawRoots) {
    if (!fs::exists(root)) throw runtime_error("missing raw root: " + root.string());
    for (const auto& e : fs::recursive_directory_iterator(root)) {
      if (!e.is_regular_file() || e.path().extension() != ".raw") continue;
      const string stem = e.path().stem().string();
      if (rawByStem.count(stem)) throw runtime_error("duplicate raw stem: " + stem);
      rawByStem[stem] = e.path();
    }
  }
  vector<Meta> out;
  out.reserve(order.size());
  for (const string& id : order) {
    Meta m = byId.at(id);
    const string stem = (id.rfind("auto_", 0) == 0 ? id.substr(5) : id) + "_i420";
    auto it = rawByStem.find(stem);
    if (it == rawByStem.end()) throw runtime_error("missing raw file for " + id + " stem=" + stem);
    m.rawPath = it->second;
    const auto fsize = fs::file_size(m.rawPath);
    if ((uint64_t)fsize != m.rawBytes)
      throw runtime_error("raw size mismatch for " + id + ": file=" + to_string((uint64_t)fsize) + " expected=" + to_string(m.rawBytes));
    out.push_back(move(m));
  }
  return out;
}

// ---------------------------------------------------------------------------
// Round-8 holdout manifest (dataset_items.csv + upstream_baseline.csv)
// ---------------------------------------------------------------------------
struct R8Item {
  string id, category, group, rawSha;
  uint32_t width = 0, height = 0, cw = 0, ch = 0;
  uint64_t rawBytes = 0, qoyRef = 0;
  fs::path rawPath;
};

static vector<R8Item> loadRound8(const fs::path& itemsCsv, const fs::path& baselineCsv,
                                 const fs::path& rawRoot) {
  const CsvTable items = readCsv(itemsCsv);
  const int icId = colOf(items, "id"), icCat = colOf(items, "category"), icGroup = colOf(items, "group");
  const int icW = colOf(items, "width"), icH = colOf(items, "height"), icBytes = colOf(items, "i420_bytes");
  const int icSha = colOf(items, "i420_sha256");
  const CsvTable base = readCsv(baselineCsv);
  const int bcId = colOf(base, "id"), bcLayout = colOf(base, "layout"), bcUp = colOf(base, "upstream");
  const int bcBytes = colOf(base, "bytes"), bcW = colOf(base, "width"), bcH = colOf(base, "height");
  unordered_map<string, const vector<string>*> qoy;
  for (const auto& r : base.rows) {
    if (cell(r, bcLayout) != "i420") continue;
    const string id = cell(r, bcId);
    if (qoy.count(id)) throw runtime_error("duplicate round8 i420 baseline id: " + id);
    if (cell(r, bcUp) != "qoy") throw runtime_error("unexpected round8 i420 baseline codec for " + id);
    qoy[id] = &r;
  }
  if (qoy.size() != items.rows.size())
    throw runtime_error("round8 baseline i420 rows (" + to_string(qoy.size()) + ") != dataset items (" + to_string(items.rows.size()) + ")");
  unordered_map<string, fs::path> rawByStem;
  for (const auto& e : fs::recursive_directory_iterator(rawRoot)) {
    if (!e.is_regular_file() || e.path().extension() != ".raw") continue;
    const string stem = e.path().stem().string();
    if (rawByStem.count(stem)) throw runtime_error("duplicate round8 raw stem: " + stem);
    rawByStem[stem] = e.path();
  }
  vector<R8Item> out;
  unordered_set<string> seen;
  for (const auto& r : items.rows) {
    R8Item x;
    x.id = cell(r, icId);
    if (!seen.insert(x.id).second) throw runtime_error("duplicate round8 item: " + x.id);
    auto bit = qoy.find(x.id);
    if (bit == qoy.end()) throw runtime_error("round8 item missing i420 baseline: " + x.id);
    const auto& br = *bit->second;
    x.category = cell(r, icCat); x.group = cell(r, icGroup); x.rawSha = cell(r, icSha);
    x.width = (uint32_t)stoul(cell(r, icW)); x.height = (uint32_t)stoul(cell(r, icH));
    x.cw = (x.width + 1) / 2; x.ch = (x.height + 1) / 2;
    x.rawBytes = (uint64_t)x.width * x.height + 2ull * x.cw * x.ch;
    if (x.width != (uint32_t)stoul(cell(br, bcW)) || x.height != (uint32_t)stoul(cell(br, bcH)))
      throw runtime_error("round8 baseline geometry mismatch: " + x.id);
    if (x.rawBytes != stoull(cell(r, icBytes)))
      throw runtime_error("round8 dataset i420_bytes mismatch: " + x.id);
    x.qoyRef = stoull(cell(br, bcBytes));
    auto rit = rawByStem.find(x.id + "_i420");
    if (rit == rawByStem.end()) throw runtime_error("missing round8 raw for " + x.id);
    x.rawPath = rit->second;
    if ((uint64_t)fs::file_size(x.rawPath) != x.rawBytes)
      throw runtime_error("round8 raw file size mismatch: " + x.id);
    out.push_back(move(x));
  }
  return out;
}

// ---------------------------------------------------------------------------
// Independent bit-cost oracle matching bin/qoi-next-research/review-rate7/i420.ps1
// ---------------------------------------------------------------------------
struct OracleBits {
  uint64_t left = 0, run = 0, up = 0, copy = 0, spanBits = 0;
};

static inline uint64_t oracleRun(uint64_t n) {
  return (n / 256) * 13 + min<uint64_t>((n % 256) * 4, 13);
}
static inline uint64_t oracleSpan(uint64_t n) {
  return 17 * (n / 256) + min<uint64_t>(17, 9 * (n % 256));
}
static inline int oracleH(int m, int a, int b, int c, int d, int e, int f, int g) {
  return 4 + min({a + 16, b + 32, c + 48, d + 64, e + 80, f + 96, g + 112, 16 * widthOf(m)});
}

static OracleBits oracleBits(const uint8_t* raw, uint32_t w, uint32_t h) {
  uint64_t res[5] = {0, 0, 0, 0, 0};
  auto plane = [&](const uint8_t* p, uint32_t pw, uint32_t ph) {
    for (uint32_t y = 0; y < ph; ++y) {
      int prev = 0;
      uint64_t n = 0, above = 0;
      for (uint32_t x = 0; x < pw; x += 16) {
        const uint32_t rem = min<uint32_t>(16, pw - x);
        int m = 0, a = 0, b = 0, c = 0, d = 0, e = 0, f = 0, g = 0;
        int M = 0, A = 0, B = 0, C = 0, D = 0, E = 0, F = 0, G = 0;
        for (uint32_t j = 0; j < rem; ++j) {
          const int s = p[(size_t)y * pw + x + j];
          const int v = zigzagRaw(s - prev);
          const int u = y > 0 ? zigzagRaw(s - p[(size_t)(y - 1) * pw + x + j]) : v;
          prev = s;
          m |= v; a += v; b += v >> 1; c += v >> 2; d += v >> 3; e += v >> 4; f += v >> 5; g += v >> 6;
          M |= u; A += u; B += u >> 1; C += u >> 2; D += u >> 3; E += u >> 4; F += u >> 5; G += u >> 6;
        }
        const int l = rem == 16 ? oracleH(m, a, b, c, d, e, f, g) : (int)(8 * rem);
        const int up = rem == 16 ? oracleH(M, A, B, C, D, E, F, G) : (int)(8 * rem);
        res[0] += (uint64_t)l;
        if (rem == 16 && m == 0) {
          res[4] += oracleSpan(above);
          above = 0;
          ++n;
          continue;
        }
        const uint64_t r = oracleRun(n);
        n = 0;
        res[4] += r;
        if (rem == 16 && M == 0) {
          ++above;
        } else {
          res[4] += oracleSpan(above) + (uint64_t)min(l, up + 5);
          above = 0;
        }
        res[1] += r + (uint64_t)l;
        res[2] += r + (uint64_t)min(l, up + 5);
        res[3] += r + (uint64_t)min(l, (rem == 16 && M == 0) ? 5 : l);
      }
      res[4] += oracleSpan(above);
      const uint64_t rr = oracleRun(n);
      for (int i = 1; i <= 4; ++i) res[i] += rr;
    }
  };
  const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
  const size_t pix = (size_t)w * h, cs = (size_t)cw * ch;
  plane(raw, w, h);
  plane(raw + pix, cw, ch);
  plane(raw + pix + cs, cw, ch);
  OracleBits o;
  o.left = res[0]; o.run = res[1]; o.up = res[2]; o.copy = res[3]; o.spanBits = res[4];
  return o;
}

// ---------------------------------------------------------------------------
// In-memory helpers and single-pass audit
// ---------------------------------------------------------------------------
struct VectorSink : ByteSink {
  vector<uint8_t> data;
  explicit VectorSink(size_t reserveBytes = 0) { if (reserveBytes) data.reserve(reserveBytes); }
  void write(const uint8_t* p, size_t n) override { data.insert(data.end(), p, p + n); }
};

struct MemoryRowSource : RowSource {
  const uint8_t* data;
  size_t size;
  size_t pos = 0;
  explicit MemoryRowSource(const vector<uint8_t>& raw) : data(raw.data()), size(raw.size()) {}
  void read(uint8_t* dst, size_t len) override {
    if (len > size - pos) throw runtime_error("row_source_overflow");
    if (len) memcpy(dst, data + pos, len);
    pos += len;
  }
};

struct RowSpec { int plane; uint32_t y, len; };

struct AuditedSink : ByteSink {
  vector<uint8_t> data;
  vector<size_t> writes;
  void write(const uint8_t* p, size_t n) override {
    data.insert(data.end(), p, p + n);
    writes.push_back(n);
  }
};

struct AuditEvent {
  string name;
  int plane = -1;
  uint32_t y = 0, len = 0;
  size_t bytesWritten = 0;
};

struct AuditState {
  const vector<uint8_t>* raw = nullptr;
  uint32_t w = 0, h = 0, cw = 0, ch = 0;
  vector<RowSpec> expected;
  size_t rowsRead = 0, rowsEncoded = 0, bytesRead = 0, maxReadLen = 0;
  bool windowOk = true, readOrderOk = true, encodeOrderOk = true;
  bool headerFirst = false, tailAfterRows = false;
  bool recordEvents = false;
  AuditedSink* sink = nullptr;
  vector<AuditEvent> events;

  AuditState(const vector<uint8_t>& r, uint32_t W, uint32_t H)
      : raw(&r), w(W), h(H), cw((W + 1) / 2), ch((H + 1) / 2) {
    for (uint32_t y = 0; y < H; ++y) expected.push_back({0, y, W});
    for (uint32_t y = 0; y < ch; ++y) expected.push_back({1, y, cw});
    for (uint32_t y = 0; y < ch; ++y) expected.push_back({2, y, cw});
  }
  bool ok() const {
    return windowOk && readOrderOk && encodeOrderOk && headerFirst && tailAfterRows &&
           rowsRead == expected.size() && rowsEncoded == expected.size() &&
           bytesRead == raw->size() && maxReadLen <= w;
  }
};

class AuditedRowSource : public RowSource {
 public:
  explicit AuditedRowSource(AuditState& a) : a_(a) {}
  void read(uint8_t* dst, size_t len) override {
    if (a_.rowsRead != a_.rowsEncoded) {
      a_.windowOk = false;
      throw runtime_error("audit: encoder read ahead before finishing the previous row");
    }
    if (a_.rowsRead >= a_.expected.size()) {
      a_.readOrderOk = false;
      throw runtime_error("audit: read past expected rows");
    }
    const RowSpec& sp = a_.expected[a_.rowsRead];
    if (len != sp.len) {
      a_.readOrderOk = false;
      throw runtime_error("audit: row length does not match expected row order");
    }
    if (a_.bytesRead + len > a_.raw->size()) throw runtime_error("audit: raw read overflow");
    if (len) memcpy(dst, a_.raw->data() + a_.bytesRead, len);
    a_.bytesRead += len;
    ++a_.rowsRead;
    if (len > a_.maxReadLen) a_.maxReadLen = len;
  }
 private:
  AuditState& a_;
};

class AuditObserver : public EncodeObserver {
 public:
  explicit AuditObserver(AuditState& a) : a_(a) {}
  void onHeaderWritten() override {
    a_.headerFirst = (a_.rowsRead == 0 && a_.rowsEncoded == 0);
    if (a_.recordEvents) a_.events.push_back({"header", -1, 0, 0, a_.sink->data.size()});
  }
  void onRowRead(int plane, int y, uint32_t len) override {
    if (a_.rowsRead == 0 || a_.rowsRead > a_.expected.size()) { a_.readOrderOk = false; return; }
    const RowSpec& sp = a_.expected[a_.rowsRead - 1];
    if (sp.plane != plane || (int)sp.y != y || sp.len != len) a_.readOrderOk = false;
    if (a_.recordEvents) a_.events.push_back({"read_row", plane, (uint32_t)y, len, a_.sink->data.size()});
  }
  void onRowEncoded(int plane, int y) override {
    if (a_.rowsEncoded >= a_.expected.size() || a_.rowsRead != a_.rowsEncoded + 1) {
      a_.windowOk = false;
      a_.encodeOrderOk = false;
      return;
    }
    const RowSpec& sp = a_.expected[a_.rowsEncoded];
    if (sp.plane != plane || (int)sp.y != y) a_.encodeOrderOk = false;
    ++a_.rowsEncoded;
    if (a_.recordEvents) a_.events.push_back({"encoded_row", plane, (uint32_t)y, sp.len, a_.sink->data.size()});
  }
  void onTailWritten(uint32_t, uint32_t) override {
    a_.tailAfterRows = (a_.rowsRead == a_.expected.size() && a_.rowsEncoded == a_.expected.size());
    if (a_.recordEvents) a_.events.push_back({"tail", -1, 0, 0, a_.sink->data.size()});
  }
 private:
  AuditState& a_;
};

// ---------------------------------------------------------------------------
// verify
// ---------------------------------------------------------------------------
static int cmdVerify(const Args& args) {
  const fs::path i420 = oneOpt(args, "i420");
  const fs::path streams = oneOpt(args, "streams");
  const fs::path holdout = oneOpt(args, "holdout");
  vector<fs::path> roots;
  for (const auto& s : manyOpt(args, "raw-root")) roots.emplace_back(s);
  if (roots.empty()) throw runtime_error("missing --raw-root");
  const fs::path outCsv = oneOpt(args, "out-csv");
  const fs::path modeCsv = oneOpt(args, "mode-csv");
  const fs::path traceCsv = oneOpt(args, "trace-csv");
  const string traceItem = oneOpt(args, "trace-item", "");
  const fs::path traceEventsCsv = oneOpt(args, "trace-events");
  ensureParent(outCsv); ensureParent(modeCsv); ensureParent(traceCsv);
  if (!traceEventsCsv.empty()) ensureParent(traceEventsCsv);

  const auto metas = loadManifest(i420, streams, holdout, roots);
  ofstream out(outCsv), modeOut(modeCsv), traceOut(traceCsv);
  if (!out || !modeOut || !traceOut) throw runtime_error("cannot open verify output CSV");
  out << "id,source,round,group,width,height,raw_bytes,ref_qoy,up_expected_bytes,encoded_bytes,byte_match,payload_bits,oracle_up_bits,bits_match,payload_bytes,pad_bits,overhead_bytes,decoded_bytes,roundtrip_exact,strictly_smaller,delta_bytes,ratio,full_blocks,left_blocks,up_blocks,zero_run_blocks,run_short_tags,run_long_tokens,run_tokens_256,run_segments,max_run_blocks,tail_blocks,tail_raw_bytes,up_ties_left,left_fixed_total,left_rice_total,up_fixed_total,up_rice_total,rows_read,rows_encoded,raw_bytes_read,max_row_read,row_buffer_bytes,write_calls,header_first,tail_after_rows,append_only,single_pass_ok,oracle_columns_match\n";
  modeOut << "id,left_fixed_tag0,left_fixed_tag1,left_fixed_tag2,left_fixed_tag3,left_fixed_tag4,left_fixed_tag5,left_fixed_tag6,left_fixed_tag7,left_rice_k0,left_rice_k1,left_rice_k2,left_rice_k3,left_rice_k4,left_rice_k5,left_rice_k6,up_fixed_tag0,up_fixed_tag1,up_fixed_tag2,up_fixed_tag3,up_fixed_tag4,up_fixed_tag5,up_fixed_tag6,up_fixed_tag7,up_rice_k0,up_rice_k1,up_rice_k2,up_rice_k3,up_rice_k4,up_rice_k5,up_rice_k6\n";
  traceOut << "id,rows_read,rows_encoded,expected_rows,raw_bytes,bytes_read,max_row_read,row_buffer_bytes,write_calls,first_write_bytes,last_write_bytes,header_first,tail_after_rows,append_only,single_pass_ok\n";
  ofstream eventsOut;
  bool traceFound = false;

  uint64_t cases = 0, rtOk = 0, byteOk = 0, bitsOk = 0, statsOk = 0, traceOk = 0, oracleAllOk = 0, decLenOk = 0;
  uint64_t wins = 0, totalRef = 0, totalBytes = 0;
  for (const Meta& m : metas) {
    const vector<uint8_t> raw = readFileBytes(m.rawPath);
    if (raw.size() != m.rawBytes) throw runtime_error("raw size changed for " + m.id);
    const bool record = (!traceItem.empty() && m.id == traceItem);
    AuditedSink sink;
    AuditState audit(raw, m.width, m.height);
    audit.sink = &sink;
    audit.recordEvents = record;
    AuditedRowSource src(audit);
    AuditObserver obs(audit);
    const EncodeStats es = encodeI420(m.width, m.height, src, sink, CodecLimits(), &obs);

    uint64_t fullSum = 0, tailSum = 0, tailBytesSum = 0, leftSum = 0, upSum = 0, zeroSum = 0, shortSum = 0, longSum = 0, t256Sum = 0, segSum = 0, maxRunSum = 0, tieSum = 0;
    uint64_t lf[8] = {}, lr[7] = {}, uf[8] = {}, ur[7] = {};
    for (int c = 0; c < 3; ++c) {
      const PlaneStats& ps = es.plane[c];
      fullSum += ps.fullBlocks; tailSum += ps.tailBlocks; tailBytesSum += ps.tailRawBytes;
      leftSum += ps.leftBlocks; upSum += ps.upBlocks; zeroSum += ps.zeroRunBlocks;
      shortSum += ps.runShortTags; longSum += ps.runLongTokens; t256Sum += ps.runTokens256;
      segSum += ps.runSegments; maxRunSum = max(maxRunSum, ps.maxRunBlocks); tieSum += ps.upTiesLeft;
      for (int i = 0; i < 8; ++i) { lf[i] += ps.leftFixed[i]; uf[i] += ps.upFixed[i]; }
      for (int i = 0; i < 7; ++i) { lr[i] += ps.leftRice[i]; ur[i] += ps.upRice[i]; }
    }

    VectorSink dsink(raw.size());
    DecodeStats ds;
    bool rt = false, decLen = false;
    try {
      ds = decodeI420(sink.data.data(), sink.data.size(), dsink, CodecLimits());
      decLen = (dsink.data.size() == raw.size());
      rt = (dsink.data == raw);
    } catch (const exception& e) {
      cerr << "decode exception for " << m.id << ": " << e.what() << "\n";
    }
    const OracleBits ob = oracleBits(raw.data(), m.width, m.height);
    const bool oracleColumnsMatch =
        (32 + (ob.left + 7) / 8 == m.expGh16) &&
        (32 + (ob.run + 7) / 8 == m.expRun) &&
        (32 + (ob.up + 7) / 8 == m.expUp) &&
        (32 + (ob.copy + 7) / 8 == m.expCopy) &&
        (ob.spanBits == m.expSpanBits) &&
        (32 + (ob.spanBits + 7) / 8 == m.expSpan);
    const bool byteMatch = (sink.data.size() == m.expUp);
    const bool bitsMatch = (es.payloadBits == ob.up);
    const bool statsMatch = (ds.fullBlocks == fullSum && ds.tailBlocks == tailSum &&
                             ds.tailRawBytes == tailBytesSum && ds.leftBlocks == leftSum &&
                             ds.upBlocks == upSum && ds.zeroRunBlocks == zeroSum);
    const bool firstHeader = !sink.writes.empty() && sink.writes.front() == kHeaderBytes;
    const bool lastTail = !sink.writes.empty() && sink.writes.back() == kTailBytes;
    const bool sizeConsistent = sink.data.size() == es.totalBytes;
    const bool trace_ok = audit.ok() && firstHeader && lastTail && sizeConsistent;
    const bool strict = sink.data.size() < m.refQoy;

    ++cases;
    if (rt) ++rtOk;
    if (decLen) ++decLenOk;
    if (byteMatch) ++byteOk;
    if (bitsMatch) ++bitsOk;
    if (statsMatch) ++statsOk;
    if (trace_ok) ++traceOk;
    if (oracleColumnsMatch) ++oracleAllOk;
    if (strict) ++wins;
    totalRef += m.refQoy;
    totalBytes += sink.data.size();

    out << m.id << ',' << m.source << ',' << m.round << ',' << m.group << ','
        << m.width << ',' << m.height << ',' << m.rawBytes << ',' << m.refQoy << ','
        << m.expUp << ',' << sink.data.size() << ',' << (byteMatch ? 1 : 0) << ','
        << es.payloadBits << ',' << ob.up << ',' << (bitsMatch ? 1 : 0) << ','
        << es.payloadBytes << ',' << es.padBits << ',' << kOverheadBytes << ','
        << dsink.data.size() << ',' << (rt ? 1 : 0) << ',' << (strict ? 1 : 0) << ','
        << (int64_t)((int64_t)sink.data.size() - (int64_t)m.refQoy) << ','
        << fixed << setprecision(8) << ((double)sink.data.size() / (double)m.refQoy) << ','
        << fullSum << ',' << leftSum << ',' << upSum << ',' << zeroSum << ',' << shortSum << ','
        << longSum << ',' << t256Sum << ',' << segSum << ',' << maxRunSum << ',' << tailSum << ','
        << tailBytesSum << ',' << tieSum << ','
        << accumulate(begin(lf), end(lf), uint64_t(0)) << ',' << accumulate(begin(lr), end(lr), uint64_t(0)) << ','
        << accumulate(begin(uf), end(uf), uint64_t(0)) << ',' << accumulate(begin(ur), end(ur), uint64_t(0)) << ','
        << audit.rowsRead << ',' << audit.rowsEncoded << ',' << audit.bytesRead << ',' << audit.maxReadLen << ','
        << (2ull * m.width) << ',' << sink.writes.size() << ',' << (audit.headerFirst ? 1 : 0) << ','
        << (audit.tailAfterRows ? 1 : 0) << ',' << 1 << ',' << (trace_ok ? 1 : 0) << ',' << (oracleColumnsMatch ? 1 : 0) << '\n';
    modeOut << m.id;
    for (int i = 0; i < 8; ++i) modeOut << ',' << lf[i];
    for (int i = 0; i < 7; ++i) modeOut << ',' << lr[i];
    for (int i = 0; i < 8; ++i) modeOut << ',' << uf[i];
    for (int i = 0; i < 7; ++i) modeOut << ',' << ur[i];
    modeOut << '\n';
    traceOut << m.id << ',' << audit.rowsRead << ',' << audit.rowsEncoded << ',' << audit.expected.size() << ','
             << m.rawBytes << ',' << audit.bytesRead << ',' << audit.maxReadLen << ',' << (2ull * m.width) << ','
             << sink.writes.size() << ',' << (sink.writes.empty() ? 0 : sink.writes.front()) << ','
             << (sink.writes.empty() ? 0 : sink.writes.back()) << ',' << (audit.headerFirst ? 1 : 0) << ','
             << (audit.tailAfterRows ? 1 : 0) << ',' << 1 << ',' << (trace_ok ? 1 : 0) << '\n';
    if (record) {
      traceFound = true;
      if (!traceEventsCsv.empty()) {
        eventsOut.open(traceEventsCsv);
        if (!eventsOut) throw runtime_error("cannot open trace events CSV");
        eventsOut << "seq,event,plane,row,len,bytes_written\n";
        size_t seq = 0;
        for (const auto& ev : audit.events) {
          eventsOut << seq++ << ',' << ev.name << ',' << ev.plane << ',' << ev.y << ',' << ev.len << ',' << ev.bytesWritten << '\n';
        }
        eventsOut.close();
      }
    }
  }
  out.close(); modeOut.close(); traceOut.close();
  if (!traceItem.empty() && !traceFound) throw runtime_error("trace-item not found: " + traceItem);

  cout << "verify: cases=" << cases << " roundtrip=" << rtOk << " decoded_len=" << decLenOk
       << " byte_parity=" << byteOk << " bits_parity=" << bitsOk << " decode_stats=" << statsOk
       << " trace=" << traceOk << " oracle_columns=" << oracleAllOk << " wins=" << wins
       << " ref_total=" << totalRef << " bytes_total=" << totalBytes
       << " delta=" << ((int64_t)totalBytes - (int64_t)totalRef)
       << " ratio=" << fixed << setprecision(8) << ((double)totalBytes / (double)totalRef) << "\n";
  return (cases == metas.size() && rtOk == cases && decLenOk == cases && byteOk == cases &&
          bitsOk == cases && statsOk == cases && traceOk == cases && oracleAllOk == cases) ? 0 : 1;
}

// ---------------------------------------------------------------------------
// bench
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// round8 holdout: full round-trip, bit-cost oracle cross-check, optional stream dump
// ---------------------------------------------------------------------------
static int cmdRound8(const Args& args) {
  const fs::path itemsCsv = oneOpt(args, "items");
  const fs::path baselineCsv = oneOpt(args, "baseline");
  const fs::path rawRoot = oneOpt(args, "raw-root");
  const fs::path outCsv = oneOpt(args, "out-csv");
  const fs::path modeCsv = oneOpt(args, "mode-csv");
  const fs::path traceCsv = oneOpt(args, "trace-csv");
  const string dumpDirStr = oneOpt(args, "dump-dir", "");
  const fs::path dumpDir = dumpDirStr;
  ensureParent(outCsv); ensureParent(modeCsv); ensureParent(traceCsv);
  if (!dumpDir.empty()) fs::create_directories(dumpDir);
  const auto items = loadRound8(itemsCsv, baselineCsv, rawRoot);
  ofstream out(outCsv), modeOut(modeCsv), traceOut(traceCsv);
  if (!out || !modeOut || !traceOut) throw runtime_error("cannot open round8 output CSV");
  out << "id,category,group,width,height,raw_bytes,qoy_ref,encoded_bytes,delta_bytes,ratio,strictly_smaller,payload_bits,oracle_bits,bits_match,payload_bytes,pad_bits,overhead_bytes,decoded_bytes,roundtrip_exact,full_blocks,left_blocks,up_blocks,zero_run_blocks,run_short_tags,run_long_tokens,run_tokens_256,run_segments,max_run_blocks,tail_blocks,tail_raw_bytes,up_ties_left,left_fixed_total,left_rice_total,up_fixed_total,up_rice_total,rows_read,rows_encoded,raw_bytes_read,max_row_read,row_buffer_bytes,write_calls,header_first,tail_after_rows,single_pass_ok,decode_stats_match\n";
  modeOut << "id,left_fixed_tag0,left_fixed_tag1,left_fixed_tag2,left_fixed_tag3,left_fixed_tag4,left_fixed_tag5,left_fixed_tag6,left_fixed_tag7,left_rice_k0,left_rice_k1,left_rice_k2,left_rice_k3,left_rice_k4,left_rice_k5,left_rice_k6,up_fixed_tag0,up_fixed_tag1,up_fixed_tag2,up_fixed_tag3,up_fixed_tag4,up_fixed_tag5,up_fixed_tag6,up_fixed_tag7,up_rice_k0,up_rice_k1,up_rice_k2,up_rice_k3,up_rice_k4,up_rice_k5,up_rice_k6\n";
  traceOut << "id,rows_read,rows_encoded,expected_rows,raw_bytes,bytes_read,max_row_read,row_buffer_bytes,write_calls,first_write_bytes,last_write_bytes,header_first,tail_after_rows,append_only,single_pass_ok\n";

  uint64_t cases = 0, rtOk = 0, bitsOk = 0, statsOk = 0, traceOk = 0, wins = 0, dumped = 0;
  uint64_t totalRef = 0, totalBytes = 0, totalRaw = 0;
  for (const R8Item& m : items) {
    const vector<uint8_t> raw = readFileBytes(m.rawPath);
    if (raw.size() != m.rawBytes) throw runtime_error("round8 raw size changed for " + m.id);
    AuditedSink sink;
    AuditState audit(raw, m.width, m.height);
    audit.sink = &sink;
    AuditedRowSource src(audit);
    AuditObserver obs(audit);
    const EncodeStats es = encodeI420(m.width, m.height, src, sink, CodecLimits(), &obs);
    uint64_t fullSum = 0, tailSum = 0, tailBytesSum = 0, leftSum = 0, upSum = 0, zeroSum = 0, shortSum = 0, longSum = 0, t256Sum = 0, segSum = 0, maxRunSum = 0, tieSum = 0;
    uint64_t lf[8] = {}, lr[7] = {}, uf[8] = {}, ur[7] = {};
    for (int c = 0; c < 3; ++c) {
      const PlaneStats& ps = es.plane[c];
      fullSum += ps.fullBlocks; tailSum += ps.tailBlocks; tailBytesSum += ps.tailRawBytes;
      leftSum += ps.leftBlocks; upSum += ps.upBlocks; zeroSum += ps.zeroRunBlocks;
      shortSum += ps.runShortTags; longSum += ps.runLongTokens; t256Sum += ps.runTokens256;
      segSum += ps.runSegments; maxRunSum = max(maxRunSum, ps.maxRunBlocks); tieSum += ps.upTiesLeft;
      for (int i = 0; i < 8; ++i) { lf[i] += ps.leftFixed[i]; uf[i] += ps.upFixed[i]; }
      for (int i = 0; i < 7; ++i) { lr[i] += ps.leftRice[i]; ur[i] += ps.upRice[i]; }
    }
    VectorSink dsink(raw.size());
    DecodeStats ds;
    bool rt = false;
    try {
      ds = decodeI420(sink.data.data(), sink.data.size(), dsink, CodecLimits());
      rt = (dsink.data == raw);
    } catch (const exception& e) {
      cerr << "round8 decode exception for " << m.id << ": " << e.what() << "\n";
    }
    const OracleBits ob = oracleBits(raw.data(), m.width, m.height);
    const bool bitsMatch = (es.payloadBits == ob.up);
    const bool statsMatch = (ds.fullBlocks == fullSum && ds.tailBlocks == tailSum && ds.tailRawBytes == tailBytesSum &&
                             ds.leftBlocks == leftSum && ds.upBlocks == upSum && ds.zeroRunBlocks == zeroSum);
    const bool firstHeader = !sink.writes.empty() && sink.writes.front() == kHeaderBytes;
    const bool lastTail = !sink.writes.empty() && sink.writes.back() == kTailBytes;
    const bool trace_ok = audit.ok() && firstHeader && lastTail && sink.data.size() == es.totalBytes;
    const bool strict = sink.data.size() < m.qoyRef;
    ++cases;
    if (rt) ++rtOk;
    if (bitsMatch) ++bitsOk;
    if (statsMatch) ++statsOk;
    if (trace_ok) ++traceOk;
    if (strict) ++wins;
    totalRaw += raw.size(); totalRef += m.qoyRef; totalBytes += sink.data.size();
    if (!dumpDir.empty()) {
      const fs::path op = dumpDir / (m.id + ".yuv8");
      ofstream f(op, ios::binary);
      if (!f) throw runtime_error("cannot write " + op.string());
      f.write((const char*)sink.data.data(), (streamsize)sink.data.size());
      if (!f) throw runtime_error("failed writing " + op.string());
      ++dumped;
    }
    out << m.id << ',' << m.category << ',' << m.group << ',' << m.width << ',' << m.height << ','
        << raw.size() << ',' << m.qoyRef << ',' << sink.data.size() << ','
        << (int64_t)((int64_t)sink.data.size() - (int64_t)m.qoyRef) << ','
        << fixed << setprecision(8) << ((double)sink.data.size() / (double)m.qoyRef) << ','
        << (strict ? 1 : 0) << ',' << es.payloadBits << ',' << ob.up << ',' << (bitsMatch ? 1 : 0) << ','
        << es.payloadBytes << ',' << es.padBits << ',' << kOverheadBytes << ',' << dsink.data.size() << ','
        << (rt ? 1 : 0) << ',' << fullSum << ',' << leftSum << ',' << upSum << ',' << zeroSum << ','
        << shortSum << ',' << longSum << ',' << t256Sum << ',' << segSum << ',' << maxRunSum << ','
        << tailSum << ',' << tailBytesSum << ',' << tieSum << ','
        << accumulate(begin(lf), end(lf), uint64_t(0)) << ',' << accumulate(begin(lr), end(lr), uint64_t(0)) << ','
        << accumulate(begin(uf), end(uf), uint64_t(0)) << ',' << accumulate(begin(ur), end(ur), uint64_t(0)) << ','
        << audit.rowsRead << ',' << audit.rowsEncoded << ',' << audit.bytesRead << ',' << audit.maxReadLen << ','
        << (2ull * m.width) << ',' << sink.writes.size() << ',' << (audit.headerFirst ? 1 : 0) << ','
        << (audit.tailAfterRows ? 1 : 0) << ',' << (trace_ok ? 1 : 0) << ',' << (statsMatch ? 1 : 0) << '\n';
    modeOut << m.id;
    for (int i = 0; i < 8; ++i) modeOut << ',' << lf[i];
    for (int i = 0; i < 7; ++i) modeOut << ',' << lr[i];
    for (int i = 0; i < 8; ++i) modeOut << ',' << uf[i];
    for (int i = 0; i < 7; ++i) modeOut << ',' << ur[i];
    modeOut << '\n';
    traceOut << m.id << ',' << audit.rowsRead << ',' << audit.rowsEncoded << ',' << audit.expected.size() << ','
             << m.rawBytes << ',' << audit.bytesRead << ',' << audit.maxReadLen << ',' << (2ull * m.width) << ','
             << sink.writes.size() << ',' << (sink.writes.empty() ? 0 : sink.writes.front()) << ','
             << (sink.writes.empty() ? 0 : sink.writes.back()) << ',' << (audit.headerFirst ? 1 : 0) << ','
             << (audit.tailAfterRows ? 1 : 0) << ',' << 1 << ',' << (trace_ok ? 1 : 0) << '\n';
  }
  out.close(); modeOut.close(); traceOut.close();
  cout << "round8: cases=" << cases << " roundtrip=" << rtOk << " bits_parity=" << bitsOk
       << " decode_stats=" << statsOk << " trace=" << traceOk << " wins=" << wins
       << " raw_total=" << totalRaw << " ref_total=" << totalRef << " bytes_total=" << totalBytes
       << " delta=" << ((int64_t)totalBytes - (int64_t)totalRef)
       << " ratio=" << fixed << setprecision(8) << ((double)totalBytes / (double)totalRef)
       << " dumped=" << dumped << "\n";
  return (cases == items.size() && rtOk == cases && bitsOk == cases && statsOk == cases && traceOk == cases) ? 0 : 1;
}

// ---------------------------------------------------------------------------
// Stream dump and simple encode/decode CLI for independent verification
// ---------------------------------------------------------------------------
static int cmdDumpMain(const Args& args) {
  const fs::path i420 = oneOpt(args, "i420");
  const fs::path streams = oneOpt(args, "streams");
  const fs::path holdout = oneOpt(args, "holdout");
  vector<fs::path> roots;
  for (const auto& s : manyOpt(args, "raw-root")) roots.emplace_back(s);
  if (roots.empty()) throw runtime_error("missing --raw-root");
  const fs::path dumpDir = oneOpt(args, "dump-dir");
  fs::create_directories(dumpDir);
  const auto metas = loadManifest(i420, streams, holdout, roots);
  uint64_t n = 0, total = 0;
  for (const Meta& m : metas) {
    const vector<uint8_t> raw = readFileBytes(m.rawPath);
    MemoryRowSource src(raw);
    VectorSink sink(raw.size() / 2 + 1024);
    const EncodeStats es = encodeI420(m.width, m.height, src, sink, CodecLimits());
    if (sink.data.size() != es.totalBytes) throw runtime_error("dump main size inconsistency: " + m.id);
    const fs::path op = dumpDir / (m.id + ".yuv8");
    ofstream f(op, ios::binary);
    if (!f) throw runtime_error("cannot write " + op.string());
    f.write((const char*)sink.data.data(), (streamsize)sink.data.size());
    if (!f) throw runtime_error("failed writing " + op.string());
    ++n; total += sink.data.size();
  }
  cout << "dump-main: streams=" << n << " bytes=" << total << "\n";
  return 0;
}

static int cmdEncode(const Args& args) {
  const fs::path rawPath = oneOpt(args, "raw");
  const uint32_t width = (uint32_t)stoul(oneOpt(args, "width"));
  const uint32_t height = (uint32_t)stoul(oneOpt(args, "height"));
  const fs::path outPath = oneOpt(args, "out");
  ensureParent(outPath);
  const Geometry g = checkedGeometry(width, height, CodecLimits());
  const vector<uint8_t> raw = readFileBytes(rawPath);
  if (raw.size() != g.raw_bytes) throw runtime_error("encode: raw size does not match geometry");
  MemoryRowSource src(raw);
  VectorSink sink(raw.size() / 2 + 1024);
  const EncodeStats es = encodeI420(width, height, src, sink, CodecLimits());
  ofstream f(outPath, ios::binary);
  if (!f) throw runtime_error("cannot write " + outPath.string());
  f.write((const char*)sink.data.data(), (streamsize)sink.data.size());
  if (!f) throw runtime_error("failed writing " + outPath.string());
  cout << "encode: raw_bytes=" << raw.size() << " stream_bytes=" << sink.data.size()
       << " payload_bits=" << es.payloadBits << "\n";
  return 0;
}

static int cmdDecode(const Args& args) {
  const fs::path inPath = oneOpt(args, "stream");
  const fs::path outPath = oneOpt(args, "out");
  ensureParent(outPath);
  const vector<uint8_t> stream = readFileBytes(inPath);
  VectorSink out;
  const DecodeStats ds = decodeI420(stream.data(), stream.size(), out, CodecLimits());
  ofstream f(outPath, ios::binary);
  if (!f) throw runtime_error("cannot write " + outPath.string());
  f.write((const char*)out.data.data(), (streamsize)out.data.size());
  if (!f) throw runtime_error("failed writing " + outPath.string());
  cout << "decode: stream_bytes=" << stream.size() << " raw_bytes=" << out.data.size()
       << " payload_bits=" << ds.payloadBits << "\n";
  return 0;
}


static int cmdBench(const Args& args) {
  const fs::path i420 = oneOpt(args, "i420");
  const fs::path streams = oneOpt(args, "streams");
  const fs::path holdout = oneOpt(args, "holdout");
  vector<fs::path> roots;
  for (const auto& s : manyOpt(args, "raw-root")) roots.emplace_back(s);
  if (roots.empty()) throw runtime_error("missing --raw-root");
  const fs::path outCsv = oneOpt(args, "out-csv");
  ensureParent(outCsv);
  const int reps = stoi(oneOpt(args, "reps", "2"));
  const auto metas = loadManifest(i420, streams, holdout, roots);
  ofstream out(outCsv);
  if (!out) throw runtime_error("cannot open bench CSV");
  out << "id,source,group,width,height,raw_bytes,stream_bytes,reps,encode_ns_min,decode_ns_min,encode_MBps,decode_MBps,roundtrip\n";
  using clk = chrono::steady_clock;
  uint64_t totalRaw = 0, totalEnc = 0, totalDec = 0;
  uint64_t items = 0;
  for (const Meta& m : metas) {
    const vector<uint8_t> raw = readFileBytes(m.rawPath);
    // Warm-up (also verifies that the measured path produces a correct stream).
    {
      MemoryRowSource src(raw);
      VectorSink sink(raw.size() / 2 + 1024);
      encodeI420(m.width, m.height, src, sink, CodecLimits());
      VectorSink dec(raw.size());
      decodeI420(sink.data.data(), sink.data.size(), dec, CodecLimits());
      if (dec.data != raw) throw runtime_error("bench warmup roundtrip failed: " + m.id);
    }
    double bestE = 1e300, bestD = 1e300;
    size_t streamBytes = 0;
    for (int r = 0; r < reps; ++r) {
      MemoryRowSource src(raw);
      VectorSink sink(raw.size() / 2 + 1024);
      const auto t0 = clk::now();
      const EncodeStats es = encodeI420(m.width, m.height, src, sink, CodecLimits());
      const auto t1 = clk::now();
      VectorSink dec(raw.size());
      decodeI420(sink.data.data(), sink.data.size(), dec, CodecLimits());
      const auto t2 = clk::now();
      if (dec.data != raw) throw runtime_error("bench roundtrip failed: " + m.id);
      const double e = chrono::duration<double, nano>(t1 - t0).count();
      const double d = chrono::duration<double, nano>(t2 - t1).count();
      if (e < bestE) bestE = e;
      if (d < bestD) bestD = d;
      streamBytes = es.totalBytes;
    }
    ++items;
    totalRaw += raw.size(); totalEnc += (uint64_t)bestE; totalDec += (uint64_t)bestD;
    out << m.id << ',' << m.source << ',' << m.group << ',' << m.width << ',' << m.height << ','
        << raw.size() << ',' << streamBytes << ',' << reps << ','
        << (uint64_t)bestE << ',' << (uint64_t)bestD << ','
        << fixed << setprecision(3) << ((double)raw.size() * 1e3 / bestE) << ','
        << ((double)raw.size() * 1e3 / bestD) << ',' << 1 << '\n';
  }
  cout << "bench: items=" << items << " reps=" << reps << " raw_bytes=" << totalRaw
       << " encode_sum_ns=" << totalEnc << " decode_sum_ns=" << totalDec
       << " encode_MBps=" << fixed << setprecision(3) << ((double)totalRaw * 1e3 / (double)totalEnc)
       << " decode_MBps=" << ((double)totalRaw * 1e3 / (double)totalDec) << "\n";
  return 0;
}

// ---------------------------------------------------------------------------
// Boundary tests (positive mode boundaries, odd geometry, header/tail layout)
// ---------------------------------------------------------------------------
struct BoundaryLog {
  ofstream csv;
  long long checks = 0, passed = 0;
  map<string, pair<long long, long long>> bySuite;
  explicit BoundaryLog(const fs::path& p) {
    ensureParent(p);
    csv.open(p);
    if (!csv) throw runtime_error("cannot open boundary CSV");
    csv << "suite,case,check,expected,actual,pass\n";
  }
  void check(const string& suite, const string& name, const string& what,
             const string& expected, const string& actual) {
    const bool ok = (expected == actual);
    ++checks;
    if (ok) ++passed;
    auto& v = bySuite[suite];
    ++v.first;
    if (ok) ++v.second;
    csv << csvQuote(suite) << ',' << csvQuote(name) << ',' << csvQuote(what) << ','
        << csvQuote(expected) << ',' << csvQuote(actual) << ',' << (ok ? 1 : 0) << '\n';
  }
  void finish(const fs::path& summaryPath) {
    csv.close();
    ofstream s(summaryPath);
    if (!s) throw runtime_error("cannot open boundary summary CSV");
    s << "suite,checks,passed\n";
    for (const auto& kv : bySuite) s << kv.first << ',' << kv.second.first << ',' << kv.second.second << '\n';
  }
};

static vector<uint8_t> makeFrame(uint32_t w, uint32_t h,
                                 const function<uint8_t(int, uint32_t, uint32_t)>& fn) {
  const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
  const size_t pix = (size_t)w * h, cs = (size_t)cw * ch;
  vector<uint8_t> raw(pix + 2 * cs, 0);
  for (uint32_t y = 0; y < h; ++y) for (uint32_t x = 0; x < w; ++x) raw[(size_t)y * w + x] = fn(0, y, x);
  for (uint32_t y = 0; y < ch; ++y) for (uint32_t x = 0; x < cw; ++x) raw[pix + (size_t)y * cw + x] = fn(1, y, x);
  for (uint32_t y = 0; y < ch; ++y) for (uint32_t x = 0; x < cw; ++x) raw[pix + cs + (size_t)y * cw + x] = fn(2, y, x);
  return raw;
}

static vector<uint8_t> patternFrame(uint32_t w, uint32_t h, uint32_t salt = 0) {
  return makeFrame(w, h, [salt](int c, uint32_t y, uint32_t x) -> uint8_t {
    const uint32_t mix = x * 37u + y * 101u + (uint32_t)c * 53u + x * y * 13u + salt * 17u + 7u;
    return (uint8_t)(mix & 0xFFu);
  });
}

struct FrameRun {
  vector<uint8_t> raw, stream, decoded;
  EncodeStats es;
  DecodeStats ds;
  uint64_t oracleUp = 0;
};

static FrameRun runFrame(uint32_t w, uint32_t h, const vector<uint8_t>& raw, const CodecLimits& limits = {}) {
  FrameRun r;
  r.raw = raw;
  MemoryRowSource src(raw);
  VectorSink sink(raw.size() / 2 + 1024);
  r.es = encodeI420(w, h, src, sink, limits);
  r.stream = move(sink.data);
  VectorSink dec(raw.size());
  r.ds = decodeI420(r.stream.data(), r.stream.size(), dec, limits);
  r.decoded = move(dec.data);
  r.oracleUp = oracleBits(raw.data(), w, h).up;
  return r;
}

static FrameRun checkFrame(BoundaryLog& log, const string& suite, const string& name,
                           uint32_t w, uint32_t h, const vector<uint8_t>& raw) {
  FrameRun r = runFrame(w, h, raw);
  log.check(suite, name, "roundtrip", "exact", r.decoded == raw ? "exact" : "mismatch");
  log.check(suite, name, "decoded_bytes", to_string(raw.size()), to_string(r.decoded.size()));
  log.check(suite, name, "payload_bits_oracle", to_string(r.oracleUp), to_string(r.es.payloadBits));
  log.check(suite, name, "stream_size", to_string(32 + (r.oracleUp + 7) / 8), to_string(r.stream.size()));
  uint64_t full = 0, run = 0, left = 0, up = 0;
  for (int c = 0; c < 3; ++c) {
    full += r.es.plane[c].fullBlocks;
    run += r.es.plane[c].zeroRunBlocks;
    left += r.es.plane[c].leftBlocks;
    up += r.es.plane[c].upBlocks;
  }
  log.check(suite, name, "decode_full_blocks", to_string(full), to_string(r.ds.fullBlocks));
  log.check(suite, name, "decode_mode_blocks", to_string(left + up + run),
            to_string(r.ds.leftBlocks + r.ds.upBlocks + r.ds.zeroRunBlocks));
  log.check(suite, name, "decode_up_blocks", to_string(up), to_string(r.ds.upBlocks));
  return r;
}

static int cmdBoundary(const Args& args) {
  const fs::path outCsv = oneOpt(args, "out-csv");
  const fs::path summaryCsv = oneOpt(args, "summary-csv");
  BoundaryLog log(outCsv);

  // Unit helpers across every zigzag/difference and width threshold.
  for (int v : {0, 1, 2, 3, 4, 7, 8, 15, 16, 31, 32, 63, 64, 127, 128, 255}) {
    const int expected = v == 0 ? 0 : v < 4 ? 2 : v < 8 ? 3 : v < 16 ? 4 : v < 32 ? 5
                        : v < 64 ? 6 : v < 128 ? 7 : 8;
    log.check("unit", "widthOf_" + to_string(v), "width", to_string(expected), to_string(widthOf(v)));
  }
  for (int d = -128; d <= 127; ++d) {
    const int z = zigzagRaw(d);
    const int back = unzigzag((uint32_t)z);
    log.check("unit", "zigzag_" + to_string(d), "roundtrip", to_string(d), to_string(back));
    if (d == -128 || d == -1 || d == 0 || d == 1 || d == 127)
      log.check("unit", "zigzag_endpoint_" + to_string(d), "code", to_string(zigzagRaw(d)), to_string(z));
  }

  // Fixed-width tags 0..7. Uniform residual values hit each width boundary.
  // tag0 (width 0) is exercised by the UP zero-residual case below.
  for (int u : {1, 2, 3, 4, 7, 8, 15, 16, 31, 32, 63, 64, 127, 128, 255}) {
    vector<uint8_t> raw(16 + 2 * 8, 0);
    int prev = 0;
    for (int i = 0; i < 16; ++i) { prev = (uint8_t)(prev + unzigzag((uint32_t)u)); raw[(size_t)i] = (uint8_t)prev; }
    const string name = "fixed_u" + to_string(u);
    FrameRun r = checkFrame(log, "fixed_width", name, 16, 1, raw);
    const int ww = widthOf(u), tag = tagOfWidth(ww);
    bool exact = (r.es.plane[0].leftFixed[tag] == 1);
    uint64_t otherFixed = 0;
    for (int i = 0; i < 8; ++i) if (i != tag) otherFixed += r.es.plane[0].leftFixed[i];
    uint64_t riceTotal = 0;
    for (int i = 0; i < 7; ++i) riceTotal += r.es.plane[0].leftRice[i];
    exact = exact && otherFixed == 0 && riceTotal == 0 && r.es.plane[0].upBlocks == 0;
    log.check("fixed_width", name, "chosen_fixed_tag", to_string(tag) + ":1", exact ? to_string(tag) + ":1" : "other");
    // Y block cost is 4 + 16*ww; U/V are 8-byte raw tails each (128 bits).
    log.check("fixed_width", name, "y_block_bits", to_string(4 + 16 * ww), to_string(r.es.payloadBits - 128));
  }

  // Rice k=0..6. Each vector was chosen so the named k is the unique fixed-cost winner.
  const uint8_t riceVectors[7][16] = {
    {0, 5, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 4},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 39, 0, 0, 0},
    {0, 0, 0, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 63, 0},
    {54, 0, 0, 0, 0, 0, 48, 63, 0, 0, 0, 0, 0, 0, 28, 0},
    {110, 0, 0, 0, 0, 0, 0, 200, 0, 0, 0, 0, 7, 0, 178, 24},
    {0, 0, 229, 0, 0, 132, 0, 101, 0, 106, 0, 0, 0, 0, 0, 0},
    {161, 0, 86, 0, 104, 0, 0, 126, 200, 163, 0, 0, 162, 0, 0, 0},
  };
  for (int k = 0; k < 7; ++k) {
    vector<uint8_t> raw(16 + 2 * 8, 0);
    int prev = 0;
    int sumShift = 0;
    for (int i = 0; i < 16; ++i) {
      const int u = riceVectors[k][i];
      sumShift += u >> k;
      prev = (uint8_t)(prev + unzigzag((uint32_t)u));
      raw[(size_t)i] = (uint8_t)prev;
    }
    const string name = "rice_k" + to_string(k);
    FrameRun r = checkFrame(log, "rice", name, 16, 1, raw);
    bool exact = (r.es.plane[0].leftRice[k] == 1);
    uint64_t otherRice = 0;
    for (int i = 0; i < 7; ++i) if (i != k) otherRice += r.es.plane[0].leftRice[i];
    uint64_t fixedTotal = 0;
    for (int i = 0; i < 8; ++i) fixedTotal += r.es.plane[0].leftFixed[i];
    exact = exact && otherRice == 0 && fixedTotal == 0 && r.es.plane[0].upBlocks == 0;
    log.check("rice", name, "chosen_rice_k", to_string(k) + ":1", exact ? to_string(k) + ":1" : "other");
    const int blockBits = 4 + 16 * (1 + k) + sumShift;
    log.check("rice", name, "y_block_bits", to_string(blockBits), to_string(r.es.payloadBits - 128));
  }

  // Run(n): short 4-bit zero tags vs 13-bit RUN segments, 256-block chunks, row-end reset.
  for (uint64_t n : {1ull, 2ull, 3ull, 4ull, 5ull, 255ull, 256ull, 257ull, 260ull, 511ull, 512ull}) {
    const uint32_t w = (uint32_t)(16 * n), h = 1;
    vector<uint8_t> raw = makeFrame(w, h, [](int c, uint32_t y, uint32_t x) -> uint8_t {
      (void)y;
      if (c == 0) return 0;
      return (uint8_t)((x * 7u + (uint32_t)c * 29u + 3u) & 0xFFu);
    });
    const string name = "run_n" + to_string(n);
    FrameRun r = checkFrame(log, "run", name, w, h, raw);
    const PlaneStats& ps = r.es.plane[0];
    const uint64_t rem = n % 256;
    const uint64_t expShort = rem < 4 ? rem : 0;
    const uint64_t expLong = n / 256 + (rem >= 4 ? 1 : 0);
    log.check("run", name, "zero_run_blocks", to_string(n), to_string(ps.zeroRunBlocks));
    log.check("run", name, "run_short_tags", to_string(expShort), to_string(ps.runShortTags));
    log.check("run", name, "run_long_tokens", to_string(expLong), to_string(ps.runLongTokens));
    log.check("run", name, "run_tokens_256", to_string(n / 256), to_string(ps.runTokens256));
    log.check("run", name, "run_segments", "1", to_string(ps.runSegments));
    log.check("run", name, "max_run_blocks", to_string(n), to_string(ps.maxRunBlocks));
    log.check("run", name, "left_blocks", "0", to_string(ps.leftBlocks));
    log.check("run", name, "up_blocks", "0", to_string(ps.upBlocks));
    log.check("run", name, "full_blocks", to_string(n), to_string(ps.fullBlocks));
  }

  {
    // 2 zero blocks, one non-zero LEFT block, then 3 zero blocks (equal to block2's last sample).
    const uint32_t w = 96, h = 1;
    vector<uint8_t> raw = makeFrame(w, h, [](int c, uint32_t y, uint32_t x) -> uint8_t {
      (void)y;
      if (c == 0) {
        if (x < 32) return 0;
        if (x < 48) return (uint8_t)(20u + (x - 32u));
        return 35;
      }
      return (uint8_t)((x * 7u + (uint32_t)c * 29u + 3u) & 0xFFu);
    });
    FrameRun r = checkFrame(log, "run", "run_interrupted", w, h, raw);
    const PlaneStats& ps = r.es.plane[0];
    log.check("run", "run_interrupted", "zero_run_blocks", "5", to_string(ps.zeroRunBlocks));
    log.check("run", "run_interrupted", "left_blocks", "1", to_string(ps.leftBlocks));
    log.check("run", "run_interrupted", "run_segments", "2", to_string(ps.runSegments));
    log.check("run", "run_interrupted", "run_short_tags", "5", to_string(ps.runShortTags));
    log.check("run", "run_interrupted", "max_run_blocks", "3", to_string(ps.maxRunBlocks));
  }
  {
    // RUN must not cross a row end: width=2 blocks, height=2 rows of zeros.
    const uint32_t w = 32, h = 2;
    vector<uint8_t> raw = makeFrame(w, h, [](int c, uint32_t y, uint32_t x) -> uint8_t {
      (void)y;
      if (c == 0) return 0;
      return (uint8_t)((x * 7u + (uint32_t)c * 29u + 3u) & 0xFFu);
    });
    FrameRun r = checkFrame(log, "run", "run_resets_at_row", w, h, raw);
    const PlaneStats& ps = r.es.plane[0];
    log.check("run", "run_resets_at_row", "zero_run_blocks", "4", to_string(ps.zeroRunBlocks));
    log.check("run", "run_resets_at_row", "run_short_tags", "4", to_string(ps.runShortTags));
    log.check("run", "run_resets_at_row", "run_segments", "2", to_string(ps.runSegments));
    log.check("run", "run_resets_at_row", "max_run_blocks", "2", to_string(ps.maxRunBlocks));
    log.check("run", "run_resets_at_row", "up_blocks", "0", to_string(ps.upBlocks));
  }
  {
    // RUN flushed before a 7-sample raw tail.
    const uint32_t w = 39, h = 1;
    vector<uint8_t> raw = makeFrame(w, h, [](int c, uint32_t y, uint32_t x) -> uint8_t {
      (void)y;
      if (c == 0) return x < 32 ? 0 : (uint8_t)(x - 30);
      return (uint8_t)((x * 7u + (uint32_t)c * 29u + 3u) & 0xFFu);
    });
    FrameRun r = checkFrame(log, "run", "run_before_tail", w, h, raw);
    const PlaneStats& ps = r.es.plane[0];
    log.check("run", "run_before_tail", "zero_run_blocks", "2", to_string(ps.zeroRunBlocks));
    log.check("run", "run_before_tail", "run_short_tags", "2", to_string(ps.runShortTags));
    log.check("run", "run_before_tail", "tail_blocks", "1", to_string(ps.tailBlocks));
    log.check("run", "run_before_tail", "tail_raw_bytes", "7", to_string(ps.tailRawBytes));
  }

  {
    // UP with zero residual costs 5+4=9 bits, not the 5-bit COPY shortcut (which this format lacks).
    const uint32_t w = 16, h = 2;
    vector<uint8_t> raw = makeFrame(w, h, [](int c, uint32_t y, uint32_t x) -> uint8_t {
      (void)x; (void)y;
      return c == 0 ? 100 : 0;
    });
    FrameRun r = checkFrame(log, "up", "up_zero_residual_9bits", w, h, raw);
    const PlaneStats& ps = r.es.plane[0];
    uint8_t ul[16] = {};
    ul[0] = (uint8_t)zigzagRaw(100);
    const Gh16Plan row0 = analyzeGh16(ul);
    log.check("up", "up_zero_residual_9bits", "left_blocks", "1", to_string(ps.leftBlocks));
    log.check("up", "up_zero_residual_9bits", "up_blocks", "1", to_string(ps.upBlocks));
    log.check("up", "up_zero_residual_9bits", "up_fixed_tag0", "1", to_string(ps.upFixed[0]));
    log.check("up", "up_zero_residual_9bits", "up_ties_left", "0", to_string(ps.upTiesLeft));
    log.check("up", "up_zero_residual_9bits", "total_bits", to_string(row0.totalBits + 9 + 128), to_string(r.es.payloadBits));
  }
  {
    // LEFT zero-residual RUN takes precedence over UP on every row.
    const uint32_t w = 16, h = 2;
    const vector<uint8_t> raw = makeFrame(w, h, [](int, uint32_t, uint32_t) -> uint8_t { return 0; });
    FrameRun r = checkFrame(log, "up", "left_zero_run_precedence", w, h, raw);
    const PlaneStats& ps = r.es.plane[0];
    log.check("up", "left_zero_run_precedence", "up_blocks", "0", to_string(ps.upBlocks));
    log.check("up", "left_zero_run_precedence", "zero_run_blocks", "2", to_string(ps.zeroRunBlocks));
    log.check("up", "left_zero_run_precedence", "run_short_tags", "2", to_string(ps.runShortTags));
    log.check("up", "left_zero_run_precedence", "total_bits", "136", to_string(r.es.payloadBits));
  }
  {
    // Exact tie: LEFT cost 65 == UP cost 60 + 5 -> LEFT must win.
    const uint8_t ul[16] = {8, 0, 4, 2, 2, 3, 5, 9, 1, 2, 9, 2, 2, 2, 2, 23};
    const uint8_t uu[16] = {4, 5, 3, 2, 8, 3, 0, 2, 0, 7, 3, 2, 6, 5, 4, 1};
    const uint32_t w = 16, h = 2;
    vector<uint8_t> raw = makeFrame(w, h, [](int, uint32_t, uint32_t) -> uint8_t { return 0; });
    int s = 0;
    for (int i = 0; i < 16; ++i) {
      s = (uint8_t)(s + unzigzag(ul[i]));
      raw[16 + i] = (uint8_t)s;
      raw[i] = (uint8_t)(s - unzigzag(uu[i]));
    }
    FrameRun r = checkFrame(log, "up", "up_tie_goes_left", w, h, raw);
    const PlaneStats& ps = r.es.plane[0];
    const Gh16Plan pl = analyzeGh16(ul), pu = analyzeGh16(uu);
    log.check("up", "up_tie_goes_left", "left_cost_at_row1", "65", to_string(pl.totalBits));
    log.check("up", "up_tie_goes_left", "up_cost_at_row1", "60", to_string(pu.totalBits));
    log.check("up", "up_tie_goes_left", "up_blocks", "0", to_string(ps.upBlocks));
    log.check("up", "up_tie_goes_left", "left_blocks", "2", to_string(ps.leftBlocks));
    log.check("up", "up_tie_goes_left", "up_ties_left", "1", to_string(ps.upTiesLeft));
  }
  {
    // Strict win by one bit: LEFT 123 vs UP 117+5=122 -> UP must win.
    const uint8_t ul[16] = {2, 32, 255, 0, 0, 159, 1, 24, 191, 0, 128, 4, 0, 0, 48, 48};
    const uint8_t uu[16] = {5, 64, 24, 0, 12, 5, 1, 0, 4, 223, 191, 4, 0, 24, 128, 3};
    const uint32_t w = 16, h = 2;
    vector<uint8_t> raw = makeFrame(w, h, [](int, uint32_t, uint32_t) -> uint8_t { return 0; });
    int s = 0;
    for (int i = 0; i < 16; ++i) {
      s = (uint8_t)(s + unzigzag(ul[i]));
      raw[16 + i] = (uint8_t)s;
      raw[i] = (uint8_t)(s - unzigzag(uu[i]));
    }
    FrameRun r = checkFrame(log, "up", "up_strict_win_by_one", w, h, raw);
    const PlaneStats& ps = r.es.plane[0];
    const Gh16Plan pl = analyzeGh16(ul), pu = analyzeGh16(uu);
    log.check("up", "up_strict_win_by_one", "left_cost_at_row1", "123", to_string(pl.totalBits));
    log.check("up", "up_strict_win_by_one", "up_cost_at_row1", "117", to_string(pu.totalBits));
    log.check("up", "up_strict_win_by_one", "up_blocks", "1", to_string(ps.upBlocks));
    log.check("up", "up_strict_win_by_one", "left_blocks", "1", to_string(ps.leftBlocks));
    log.check("up", "up_strict_win_by_one", "up_ties_left", "0", to_string(ps.upTiesLeft));
  }
  {
    // First row is always LEFT, even if its residual pattern would otherwise resemble UP.
    const uint32_t w = 16, h = 1;
    vector<uint8_t> raw = patternFrame(w, h, 3);
    FrameRun r = checkFrame(log, "up", "first_row_only_left", w, h, raw);
    log.check("up", "first_row_only_left", "up_blocks", "0", to_string(r.es.plane[0].upBlocks));
    log.check("up", "first_row_only_left", "left_blocks", "1", to_string(r.es.plane[0].leftBlocks));
  }

  // Odd widths/heights: chroma ceil geometry, raw tails, empty full-block rows.
  for (auto wh : vector<pair<uint32_t, uint32_t>>{{1, 1}, {1, 2}, {2, 1}, {3, 3}, {7, 5}, {8, 1}, {15, 2}, {16, 1}, {17, 1}, {17, 5}, {19, 9}, {31, 5}, {32, 5}, {33, 7}, {35, 4}, {47, 6}}) {
    const uint32_t w = wh.first, h = wh.second;
    const string name = "odd_" + to_string(w) + "x" + to_string(h);
    vector<uint8_t> raw = patternFrame(w, h, 11);
    FrameRun r = checkFrame(log, "odd_geometry", name, w, h, raw);
    uint64_t full = 0, tail = 0, tailBytes = 0;
    const uint32_t pws[3] = {w, (w + 1) / 2, (w + 1) / 2};
    const uint32_t phs[3] = {h, (h + 1) / 2, (h + 1) / 2};
    for (int c = 0; c < 3; ++c) {
      full += (uint64_t)(pws[c] / 16) * phs[c];
      if (pws[c] % 16 != 0) { tail += phs[c]; tailBytes += (uint64_t)(pws[c] % 16) * phs[c]; }
    }
    uint64_t sumFull = 0, sumTail = 0, sumTailBytes = 0;
    for (int c = 0; c < 3; ++c) {
      sumFull += r.es.plane[c].fullBlocks; sumTail += r.es.plane[c].tailBlocks; sumTailBytes += r.es.plane[c].tailRawBytes;
    }
    log.check("odd_geometry", name, "full_blocks", to_string(full), to_string(sumFull));
    log.check("odd_geometry", name, "tail_blocks", to_string(tail), to_string(sumTail));
    log.check("odd_geometry", name, "tail_raw_bytes", to_string(tailBytes), to_string(sumTailBytes));
  }

  // Header/tail layout and CRC on a real-sized synthetic odd frame.
  {
    const uint32_t w = 37, h = 5;
    const vector<uint8_t> raw = patternFrame(w, h, 5);
    FrameRun r = runFrame(w, h, raw);
    const auto& s = r.stream;
    const auto& e = r.es;
    log.check("layout", "header_tail", "stream_roundtrip", "exact", r.decoded == raw ? "exact" : "mismatch");
    log.check("layout", "header_tail", "magic", "QNY8", string((const char*)s.data(), 4));
    log.check("layout", "header_tail", "version", "1", to_string(s[4]));
    log.check("layout", "header_tail", "layout", "0", to_string(s[5]));
    log.check("layout", "header_tail", "flags", "0", to_string(s[6]));
    log.check("layout", "header_tail", "reserved_byte7", "0", to_string(s[7]));
    log.check("layout", "header_tail", "width", to_string(w), to_string(rd32(s.data() + 8)));
    log.check("layout", "header_tail", "height", to_string(h), to_string(rd32(s.data() + 12)));
    log.check("layout", "header_tail", "raw_size", to_string(raw.size()), to_string(rd32(s.data() + 16)));
    log.check("layout", "header_tail", "total_bytes", to_string(s.size()), to_string(rd32(s.data() + s.size() - 8)));
    log.check("layout", "header_tail", "payload_bits", to_string(e.payloadBits), to_string(rd32(s.data() + s.size() - 12)));
    log.check("layout", "header_tail", "crc32", to_string(crc32Bytes(s.data(), s.size() - 4)), to_string(rd32(s.data() + s.size() - 4)));
    log.check("layout", "header_tail", "overhead_bytes", "32", to_string(s.size() - e.payloadBytes));
    log.check("layout", "header_tail", "stream_formula", to_string(32 + (e.payloadBits + 7) / 8), to_string(s.size()));
    log.check("layout", "header_tail", "payload_bits_oracle", to_string(r.oracleUp), to_string(e.payloadBits));
  }

  log.finish(summaryCsv);
  cout << "boundary: checks=" << log.checks << " passed=" << log.passed << "\n";
  return log.checks == log.passed ? 0 : 1;
}

// ---------------------------------------------------------------------------
// Negative tests: synthetic exhaustive corruption + all-175 corpus sampled corruption
// ---------------------------------------------------------------------------
struct ErrorLog {
  ofstream csv;
  long long total = 0, passed = 0;
  map<string, pair<long long, long long>> byTest;
  map<string, long long> byActual;
  explicit ErrorLog(const fs::path& p) {
    ensureParent(p);
    csv.open(p);
    if (!csv) throw runtime_error("cannot open errors CSV");
    csv << "scope,case,test,param,expected,actual,pass\n";
  }
  void add(const string& scope, const string& scopeCase, const string& test, const string& param,
           const string& expected, const string& actual) {
    bool ok = false;
    if (expected == "rejected") ok = (actual != "ok");
    else ok = (actual == expected);
    ++total;
    if (ok) ++passed;
    const string key = scope + "|" + test;
    auto& v = byTest[key];
    ++v.first;
    if (ok) ++v.second;
    ++byActual[scope + "|" + test + "|" + actual];
    csv << scope << ',' << csvQuote(scopeCase) << ',' << test << ',' << csvQuote(param) << ','
        << expected << ',' << actual << ',' << (ok ? 1 : 0) << '\n';
  }
  void finish(const fs::path& summaryPath, const fs::path& actualPath) {
    csv.close();
    ofstream s(summaryPath);
    if (!s) throw runtime_error("cannot open errors summary CSV");
    s << "scope,test,cases,passed\n";
    for (const auto& kv : byTest) {
      const auto pos = kv.first.find('|');
      s << kv.first.substr(0, pos) << ',' << kv.first.substr(pos + 1) << ',' << kv.second.first << ',' << kv.second.second << '\n';
    }
    ofstream a(actualPath);
    if (!a) throw runtime_error("cannot open errors actual CSV");
    a << "scope,test,actual,count\n";
    for (const auto& kv : byActual) {
      string k = kv.first;
      const auto p1 = k.find('|');
      const auto p2 = k.find('|', p1 + 1);
      a << k.substr(0, p1) << ',' << k.substr(p1 + 1, p2 - p1 - 1) << ',' << k.substr(p2 + 1) << ',' << kv.second << '\n';
    }
  }
};

static string decodeErrorOf(const vector<uint8_t>& stream, const CodecLimits& limits = {}) {
  VectorSink sink;
  try {
    decodeI420(stream.data(), stream.size(), sink, limits);
    return "ok";
  } catch (const CodecError& e) {
    return e.code;
  } catch (const std::exception& e) {
    return string("other_error:") + e.what();
  }
}

static void fixCrc(vector<uint8_t>& s) {
  if (s.size() < kOverheadBytes) return;
  wr32(s.data() + s.size() - 4, crc32Bytes(s.data(), s.size() - 4));
}

struct BitPacker {
  vector<uint8_t> bytes;
  uint64_t bits = 0;
  void put(uint32_t v, int n) {
    for (int i = 0; i < n; ++i) {
      if (bits % 8 == 0) bytes.push_back(0);
      if ((v >> i) & 1u) bytes.back() |= (uint8_t)(1u << (bits % 8));
      ++bits;
    }
  }
};

static vector<uint8_t> wrapPayload(uint32_t w, uint32_t h, const vector<uint8_t>& payload, uint32_t payloadBits) {
  const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
  const uint64_t rawBytes = (uint64_t)w * h + 2ull * cw * ch;
  const uint64_t total = kHeaderBytes + payload.size() + kTailBytes;
  if (total > kMaxStreamBytes || rawBytes > 0xFFFFFFFFull || payload.size() != ((uint64_t)payloadBits + 7) / 8)
    throw runtime_error("wrapPayload: invalid sizes");
  vector<uint8_t> s((size_t)total, 0);
  s[0] = 'Q'; s[1] = 'N'; s[2] = 'Y'; s[3] = '8';
  s[4] = 1; s[5] = 0; s[6] = 0; s[7] = 0;
  wr32(s.data() + 8, w); wr32(s.data() + 12, h); wr32(s.data() + 16, (uint32_t)rawBytes);
  if (!payload.empty()) memcpy(s.data() + kHeaderBytes, payload.data(), payload.size());
  wr32(s.data() + total - 12, payloadBits);
  wr32(s.data() + total - 8, (uint32_t)total);
  wr32(s.data() + total - 4, crc32Bytes(s.data(), (size_t)total - 4));
  return s;
}

static int cmdErrors(const Args& args) {
  const fs::path i420 = oneOpt(args, "i420");
  const fs::path streams = oneOpt(args, "streams");
  const fs::path holdout = oneOpt(args, "holdout");
  vector<fs::path> roots;
  for (const auto& s : manyOpt(args, "raw-root")) roots.emplace_back(s);
  if (roots.empty()) throw runtime_error("missing --raw-root");
  const fs::path outCsv = oneOpt(args, "out-csv");
  const fs::path summaryCsv = oneOpt(args, "summary-csv");
  const fs::path actualCsv = oneOpt(args, "actual-csv");
  ErrorLog log(outCsv);

  // Small synthetic frame with at least one payload padding bit, for exhaustive sweeps.
  const uint32_t sw = 51, sh = 3;
  vector<uint8_t> sraw;
  vector<uint8_t> svalid;
  EncodeStats se;
  for (uint32_t salt = 0; salt < 64; ++salt) {
    sraw = patternFrame(sw, sh, salt);
    MemoryRowSource src(sraw);
    VectorSink sink(sraw.size() / 2 + 1024);
    se = encodeI420(sw, sh, src, sink, CodecLimits());
    if (se.padBits > 0) { svalid = move(sink.data); break; }
  }
  if (se.padBits == 0) throw runtime_error("errors: could not find a small frame with padding bits");
  const uint32_t spb = (uint32_t)se.payloadBits;
  const size_t sbytes = svalid.size();
  const uint32_t spayloadBytes = (uint32_t)se.payloadBytes;
  if (decodeErrorOf(svalid) != "ok") throw runtime_error("errors: synthetic valid frame does not decode");

  // 1) Exhaustive prefix truncation of the small frame.
  for (size_t keep = 0; keep < sbytes; ++keep) {
    vector<uint8_t> t(svalid.begin(), svalid.begin() + (ptrdiff_t)keep);
    log.add("synthetic", "small", "truncate_prefix", to_string(keep), "rejected", decodeErrorOf(t));
  }
  // 2) Trailing bytes after a valid frame.
  for (size_t extra : {1u, 2u, 7u, 12u, 13u, 64u}) {
    vector<uint8_t> t = svalid;
    t.insert(t.end(), extra, 0);
    log.add("synthetic", "small", "append_trailing", to_string(extra), "rejected", decodeErrorOf(t));
  }
  // 3) Exhaustive single-bit flips of the whole small stream (header + payload + tail CRC).
  for (size_t i = 0; i < sbytes; ++i) {
    for (int b = 0; b < 8; ++b) {
      vector<uint8_t> t = svalid;
      t[i] ^= (uint8_t)(1u << b);
      log.add("synthetic", "small", "bitflip", to_string(i) + ":" + to_string(b), "rejected", decodeErrorOf(t));
    }
  }
  // 4) Targeted structural errors with CRC repaired, so the specific check is reached.
  auto mutate = [&](const string& name, const function<void(vector<uint8_t>&)>& fn,
                    const string& expected, bool repair = true) {
    vector<uint8_t> t = svalid;
    fn(t);
    if (repair) fixCrc(t);
    log.add("synthetic", "small", name, "-", expected, decodeErrorOf(t));
  };
  mutate("bad_magic", [](vector<uint8_t>& t) { t[0] ^= 1; }, "bad_magic");
  mutate("bad_version", [](vector<uint8_t>& t) { t[4] = 2; }, "bad_version");
  mutate("unsupported_layout", [](vector<uint8_t>& t) { t[5] = 1; }, "unsupported_layout");
  mutate("unsupported_flags", [](vector<uint8_t>& t) { t[6] = 1; }, "unsupported_flags");
  mutate("bad_reserved", [](vector<uint8_t>& t) { t[7] = 1; }, "bad_reserved");
  mutate("bad_dimensions_w0", [](vector<uint8_t>& t) { wr32(t.data() + 8, 0); }, "bad_dimensions");
  mutate("bad_dimensions_h0", [](vector<uint8_t>& t) { wr32(t.data() + 12, 0); }, "bad_dimensions");
  mutate("raw_size_mismatch", [](vector<uint8_t>& t) { wr32(t.data() + 16, rd32(t.data() + 16) + 1); }, "raw_size_mismatch");
  mutate("crc_field_flip", [](vector<uint8_t>& t) { t.back() ^= 1; }, "crc_mismatch", false);
  mutate("payload_bit_flip_no_crc", [](vector<uint8_t>& t) { t[20] ^= 1; }, "crc_mismatch", false);
  mutate("payload_bits_plus1", [&](vector<uint8_t>& t) { wr32(t.data() + t.size() - 12, spb + 1); }, "bit_length_mismatch");
  mutate("payload_bits_minus1", [&](vector<uint8_t>& t) { wr32(t.data() + t.size() - 12, spb - 1); }, "truncated_payload");
  mutate("payload_bits_plus8", [&](vector<uint8_t>& t) { wr32(t.data() + t.size() - 12, spb + 8); }, "length_mismatch");
  mutate("total_bytes_minus1", [](vector<uint8_t>& t) { wr32(t.data() + t.size() - 8, rd32(t.data() + t.size() - 8) - 1); }, "length_mismatch");
  mutate("nonzero_padding", [&](vector<uint8_t>& t) { t[20 + spayloadBytes - 1] |= 0x80u; }, "nonzero_padding");
  {
    CodecLimits lim;
    lim.max_raw_bytes = sraw.size() - 1;
    log.add("synthetic", "small", "capacity_max_raw_bytes", "-", "capacity_exceeded", decodeErrorOf(svalid, lim));
    lim = CodecLimits();
    lim.max_dimension = sw - 1;
    log.add("synthetic", "small", "dimension_limit", "-", "dimension_limit", decodeErrorOf(svalid, lim));
  }

  // 5) Syntactically invalid crafted payloads (header/tail CRC valid).
  auto crafted = [&](const string& name, uint32_t w, uint32_t h, const function<void(BitPacker&)>& fn,
                     const string& expected) {
    BitPacker bp;
    fn(bp);
    vector<uint8_t> s = wrapPayload(w, h, bp.bytes, (uint32_t)bp.bits);
    log.add("synthetic", "crafted", name, "-", expected, decodeErrorOf(s));
  };
  crafted("up_on_first_row", 16, 1, [](BitPacker& b) { b.put(15, 4); b.put(1, 1); b.put(0, 4); }, "up_on_first_row");
  crafted("illegal_nested_tag", 16, 2, [](BitPacker& b) {
    b.put(1, 4);
    for (int i = 0; i < 16; ++i) b.put(3, 2);
    b.put(15, 4); b.put(1, 1); b.put(15, 4);
  }, "illegal_nested_tag");
  crafted("run_crosses_row_one_block", 16, 1, [](BitPacker& b) {
    b.put(15, 4); b.put(0, 1); b.put(1, 8);
  }, "run_crosses_row");
  crafted("run_crosses_row_with_tail", 24, 1, [](BitPacker& b) {
    b.put(15, 4); b.put(0, 1); b.put(1, 8);
  }, "run_crosses_row");
  crafted("overlong_unary", 16, 1, [](BitPacker& b) {
    b.put(8, 4);
    for (int i = 0; i < 256; ++i) b.put(0, 1);
  }, "overlong_unary");
  crafted("u_out_of_range", 16, 1, [](BitPacker& b) {
    b.put(9, 4);
    for (int i = 0; i < 128; ++i) b.put(0, 1);
    b.put(1, 1); b.put(0, 1);
  }, "u_out_of_range");
  crafted("truncated_payload_tag_only", 16, 1, [](BitPacker& b) { b.put(1, 4); }, "truncated_payload");

  // 6) All 175 real streams: sampled truncation, trailing, and bit flips over every region.
  const auto metas = loadManifest(i420, streams, holdout, roots);
  for (const Meta& m : metas) {
    const vector<uint8_t> raw = readFileBytes(m.rawPath);
    MemoryRowSource src(raw);
    VectorSink sink(raw.size() / 2 + 1024);
    const EncodeStats es = encodeI420(m.width, m.height, src, sink, CodecLimits());
    const vector<uint8_t>& s = sink.data;
    const size_t size = s.size(), pb = es.payloadBytes;
    set<size_t> cuts;
    for (size_t cut : {size_t(1), size_t(12), size_t(20), size_t(20 + pb / 2), size - 12, size - 4, size - 1}) {
      if (cut > 0 && cut < size) cuts.insert(cut);
    }
    for (size_t cut : cuts) {
      vector<uint8_t> t(s.begin(), s.end() - (ptrdiff_t)cut);
      log.add("corpus", m.id, "truncate_suffix", to_string(cut), "rejected", decodeErrorOf(t));
    }
    {
      vector<uint8_t> t = s;
      t.push_back(0);
      log.add("corpus", m.id, "append_trailing", "1", "rejected", decodeErrorOf(t));
    }
    vector<size_t> positions = {0, 4, 8, 16, 20, 20 + pb / 2, 20 + pb - 1, size - 12, size - 8, size - 4};
    sort(positions.begin(), positions.end());
    positions.erase(unique(positions.begin(), positions.end()), positions.end());
    for (size_t pos : positions) {
      if (pos >= size) continue;
      vector<uint8_t> t = s;
      t[pos] ^= 1;
      log.add("corpus", m.id, "bitflip", to_string(pos), "rejected", decodeErrorOf(t));
    }
  }

  log.finish(summaryCsv, actualCsv);
  cout << "errors: cases=" << log.total << " passed=" << log.passed << "\n";
  return log.total == log.passed ? 0 : 1;
}

int main(int argc, char** argv) {
  try {
    if (argc < 2) {
      cerr << "usage: yuv8_tool verify|round8|dump-main|encode|decode|bench|boundary|errors [options]\n";
      return 2;
    }
    const string cmd = argv[1];
    const Args args = parseArgs(argc, argv, 2);
    if (cmd == "verify") return cmdVerify(args);
    if (cmd == "round8") return cmdRound8(args);
    if (cmd == "dump-main") return cmdDumpMain(args);
    if (cmd == "encode") return cmdEncode(args);
    if (cmd == "decode") return cmdDecode(args);
    if (cmd == "bench") return cmdBench(args);
    if (cmd == "boundary") return cmdBoundary(args);
    if (cmd == "errors") return cmdErrors(args);
    cerr << "unknown command: " << cmd << "\n";
    return 2;
  } catch (const exception& e) {
    cerr << "fatal: " << e.what() << "\n";
    return 2;
  }
}
