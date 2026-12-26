// YUV9 research harness: oracle parity, 8-config full matrix, boundary/error tests.
#include "yuv9_codec.hpp"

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
using namespace yuv9;

// ---------------------------------------------------------------------------
// CSV and argument helpers
// ---------------------------------------------------------------------------
struct CsvTable { vector<string> head; vector<vector<string>> rows; };

static vector<string> splitCsv(const string& line) {
  vector<string> out; string cur; bool quoted = false;
  for (size_t i = 0; i < line.size(); ++i) {
    const char ch = line[i];
    if (quoted) {
      if (ch == '"') { if (i + 1 < line.size() && line[i + 1] == '"') { cur.push_back('"'); ++i; } else quoted = false; }
      else cur.push_back(ch);
    } else if (ch == '"') quoted = true;
    else if (ch == ',') { out.push_back(cur); cur.clear(); }
    else if (ch != '\r') cur.push_back(ch);
  }
  out.push_back(cur);
  return out;
}
static CsvTable readCsv(const fs::path& p) {
  ifstream f(p, ios::binary);
  if (!f) throw runtime_error("cannot open CSV: " + p.string());
  CsvTable t; string line; bool first = true;
  while (getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    auto v = splitCsv(line);
    if (first) { t.head = move(v); first = false; } else t.rows.push_back(move(v));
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
  for (char ch : s) { if (ch == '"') q += "\"\""; else q.push_back(ch); }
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
  if (!b.empty()) { f.read((char*)b.data(), (streamsize)b.size()); if (!f) throw runtime_error("short read: " + p.string()); }
  return b;
}
struct Args { unordered_map<string, vector<string>> opt; vector<string> pos; };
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
static vector<string> manyOpt(const Args& a, const string& k) {
  auto it = a.opt.find(k);
  return it == a.opt.end() ? vector<string>{} : it->second;
}
static string oneOpt(const Args& a, const string& k, const string& def = {}, bool allowMissing = false) {
  auto it = a.opt.find(k);
  if (it == a.opt.end() || it->second.empty()) {
    if (allowMissing) return def;
    throw runtime_error("missing --" + k);
  }
  return it->second[0];
}
static const char* configName(int mask) {
  switch (mask) {
    case 0: return "base";
    case 1: return "tail";
    case 2: return "tagOnly";
    case 3: return "tailTag";
    case 4: return "rowOnly";
    case 5: return "tailRow";
    case 6: return "tagRow";
    case 7: return "tailTagRow";
    default: return "invalid";
  }
}
static int csvColumnMask(const string& name) {
  if (name == "base") return 0;
  if (name == "tail") return 1;
  if (name == "tailTag") return 3;
  if (name == "tailTagRow") return 7;
  if (name == "rowOnly") return 4;
  if (name == "tailRow") return 5;
  throw runtime_error("no review-rate8 column for " + name);
}
static string datasetOf(const string& id) {
  if (id.rfind("uic", 0) == 0) return "ui";
  if (id.rfind("r8", 0) == 0) return "round8";
  return "main";
}

// ---------------------------------------------------------------------------
// review-rate8/i420.csv manifest + raw roots
// ---------------------------------------------------------------------------
struct Meta9 {
  string id, dataset, group;
  uint32_t width = 0, height = 0, cw = 0, ch = 0;
  uint64_t rawBytes = 0, qoy = 0;
  uint64_t expected[8] = {}; // CSV six columns by mask; 0 for optional masks
  bool hasCsvExpected[8] = {};
  uint64_t rawTailBytes = 0, tailCodeBits = 0, sameRows = 0, totalRows = 0;
  fs::path rawPath;
};

static vector<Meta9> loadManifest9(const fs::path& i420Csv, const vector<fs::path>& rawRoots) {
  const CsvTable t = readCsv(i420Csv);
  const int cId = colOf(t, "id"), cW = colOf(t, "width"), cH = colOf(t, "height"), cQ = colOf(t, "qoy");
  int cCol[8] = {}; bool cHas[8] = {};
  for (const char* n : {"base", "tail", "tailTag", "tailTagRow", "rowOnly", "tailRow"}) {
    const int m = csvColumnMask(n);
    cCol[m] = colOf(t, n); cHas[m] = true;
  }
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
  vector<Meta9> out;
  unordered_set<string> seen;
  uint64_t counts[3] = {};
  for (const auto& r : t.rows) {
    Meta9 m;
    m.id = cell(r, cId);
    if (!seen.insert(m.id).second) throw runtime_error("duplicate id in i420.csv: " + m.id);
    m.dataset = datasetOf(m.id);
    if (m.dataset == "main") ++counts[0]; else if (m.dataset == "round8") ++counts[1]; else ++counts[2];
    m.width = (uint32_t)stoul(cell(r, cW));
    m.height = (uint32_t)stoul(cell(r, cH));
    m.cw = (m.width + 1) / 2; m.ch = (m.height + 1) / 2;
    m.rawBytes = (uint64_t)m.width * m.height + 2ull * m.cw * m.ch;
    m.qoy = stoull(cell(r, cQ));
    for (int i = 0; i < 8; ++i) { m.hasCsvExpected[i] = cHas[i]; if (cHas[i]) m.expected[i] = stoull(cell(r, cCol[i])); }
    m.rawTailBytes = stoull(cell(r, colOf(t, "rawTailBytes")));
    m.tailCodeBits = stoull(cell(r, colOf(t, "tailCodeBits")));
    m.sameRows = stoull(cell(r, colOf(t, "sameRows")));
    m.totalRows = stoull(cell(r, colOf(t, "totalRows")));
    const string stem = (m.id.rfind("auto_", 0) == 0 ? m.id.substr(5) : m.id) + "_i420";
    auto it = rawByStem.find(stem);
    if (it == rawByStem.end()) throw runtime_error("missing raw for " + m.id + " stem=" + stem);
    m.rawPath = it->second;
    if ((uint64_t)fs::file_size(m.rawPath) != m.rawBytes)
      throw runtime_error("raw size mismatch for " + m.id);
    out.push_back(move(m));
  }
  if (counts[0] != 175 || counts[1] != 59 || counts[2] != 72)
    throw runtime_error("unexpected dataset counts: main=" + to_string(counts[0]) + " round8=" + to_string(counts[1]) + " ui=" + to_string(counts[2]));
  if (out.size() != 306) throw runtime_error("expected 306 i420.csv rows, got " + to_string(out.size()));
  return out;
}

// ---------------------------------------------------------------------------
// Independent bit-cost oracle matching bin/qoi-next-research/review-rate8/i420.ps1
// ---------------------------------------------------------------------------
struct Oracle9 {
  uint64_t bits[8] = {};
  uint64_t rawTailBytes = 0, tailCodeBits = 0, sameRows = 0, totalRows = 0;
  uint64_t tailHist[16] = {};
};

static inline uint64_t oracleRun(uint64_t n) {
  return (n / 256) * 13 + min<uint64_t>((n % 256) * 4, 13);
}
static inline int oracleH(int n, int m, int a, int b, int c, int d, int e, int f, int last) {
  return 4 + min({n + a, 2 * n + b, 3 * n + c, 4 * n + d, 5 * n + e, 6 * n + f,
                  n * widthOf(m), last});
}
struct OracleCost { int oldCost = 0, altCost = 0; bool zero = false; };
static OracleCost oracleCost(const uint8_t* p, int n, int stride, int left) {
  int m = 0, a = 0, b = 0, c = 0, d = 0, e = 0, f = 0, g = 0, lim = 0;
  for (int i = 0; i < n; ++i) {
    const int sample = p[i];
    const int pred = stride == 0 ? left : p[i - stride];
    const int u = zigzagRaw(sample - pred);
    left = sample;
    m |= u; a += u; b += u >> 1; c += u >> 2; d += u >> 3; e += u >> 4; f += u >> 5; g += u >> 6;
    lim += u < 4 ? u + 1 : 12;
  }
  OracleCost r;
  r.oldCost = oracleH(n, m, a, b, c, d, e, f, 7 * n + g);
  r.altCost = oracleH(n, m, a, b, c, d, e, f, lim);
  r.zero = (m == 0);
  return r;
}

static Oracle9 oracleScan(const uint8_t* raw, uint32_t w, uint32_t h) {
  Oracle9 o;
  auto plane = [&](const uint8_t* p, uint32_t pw, uint32_t ph) {
    for (uint32_t y = 0; y < ph; ++y) {
      const size_t row = (size_t)y * pw;
      const bool same = (y > 0) && (std::memcmp(p + row, p + row - pw, pw) == 0);
      uint64_t rawRow = 0, tailRow = 0, tagRow = 0, n = 0;
      uint64_t tailAltRow = 0, tailLenRow = 0;
      for (uint32_t x = 0; x < pw; x += 16) {
        const uint32_t len = min<uint32_t>(16, pw - x);
        const size_t pos = row + x;
        const int left = (x == 0 ? 0 : p[pos - 1]);
        const OracleCost L = oracleCost(p + pos, (int)len, 0, left);
        if (len == 16 && L.zero) { ++n; continue; }
        rawRow += oracleRun(n); tailRow += oracleRun(n); tagRow += oracleRun(n); n = 0;
        int cOld = L.oldCost, cAlt = L.altCost;
        if (y > 0) {
          const OracleCost U = oracleCost(p + pos, (int)len, (int)pw, 0);
          cOld = min(cOld, 5 + U.oldCost);
          cAlt = min(cAlt, 5 + U.altCost);
        }
        rawRow += (len == 16 ? cOld : 8ULL * len);
        tailRow += (uint64_t)cOld;
        tagRow += (uint64_t)cAlt;
        if (len < 16) {
          o.rawTailBytes += len;
          o.tailCodeBits += (uint64_t)cOld;
          ++o.tailHist[len];
          tailAltRow += (uint64_t)cAlt;
          tailLenRow += len;
        }
      }
      rawRow += oracleRun(n); tailRow += oracleRun(n); tagRow += oracleRun(n);
      const uint64_t flag = (y == 0 ? 0ULL : 1ULL);
      const uint64_t tagOnlyRow = tagRow - tailAltRow + 8ULL * tailLenRow;
      const uint64_t vals[8] = {
        rawRow, tailRow, tagOnlyRow, tagRow,
        flag + (same ? 0ULL : rawRow),
        flag + (same ? 0ULL : tailRow),
        flag + (same ? 0ULL : tagOnlyRow),
        flag + (same ? 0ULL : tagRow),
      };
      for (int m = 0; m < 8; ++m) o.bits[m] += vals[m];
      if (same) ++o.sameRows;
      ++o.totalRows;
    }
  };
  const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
  const size_t pix = (size_t)w * h, cs = (size_t)cw * ch;
  plane(raw, w, h);
  plane(raw + pix, cw, ch);
  plane(raw + pix + cs, cw, ch);
  return o;
}

// ---------------------------------------------------------------------------
// Simple sinks / sources and single-pass audit
// ---------------------------------------------------------------------------
struct VectorSink : ByteSink {
  vector<uint8_t> data;
  explicit VectorSink(size_t reserveBytes = 0) { if (reserveBytes) data.reserve(reserveBytes); }
  void write(const uint8_t* p, size_t n) override { data.insert(data.end(), p, p + n); }
};
struct MemoryRowSource : RowSource {
  const uint8_t* data; size_t size; size_t pos = 0;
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
  string name; int plane = -1; uint32_t y = 0, len = 0; size_t bytesWritten = 0;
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
    if (a_.rowsRead >= a_.expected.size()) { a_.readOrderOk = false; throw runtime_error("audit: read past expected rows"); }
    const RowSpec& sp = a_.expected[a_.rowsRead];
    if (len != sp.len) { a_.readOrderOk = false; throw runtime_error("audit: row length mismatch"); }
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
      a_.windowOk = false; a_.encodeOrderOk = false; return;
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
// oracle command
// ---------------------------------------------------------------------------
static int cmdOracle(const Args& args) {
  const fs::path i420Csv = oneOpt(args, "i420");
  vector<fs::path> roots;
  for (const auto& s : manyOpt(args, "raw-root")) roots.emplace_back(s);
  if (roots.empty()) throw runtime_error("missing --raw-root");
  const fs::path outCsv = oneOpt(args, "out-csv");
  ensureParent(outCsv);
  const auto metas = loadManifest9(i420Csv, roots);
  ofstream out(outCsv);
  if (!out) throw runtime_error("cannot open oracle CSV");
  out << "id,dataset,width,height,raw_bytes,qoy,rawTailBytes,expected_rawTailBytes,tailCodeBits,expected_tailCodeBits,sameRows,expected_sameRows,totalRows,expected_totalRows";
  for (int m = 0; m < 8; ++m) out << ",bits" << m;
  for (int m = 0; m < 8; ++m) out << ",bytes" << m;
  out << ",csv_six_match,attr_match";
  for (int n = 1; n < 16; ++n) out << ",tail_n" << n;
  out << '\n';
  uint64_t sixOk = 0, attrOk = 0, cases = 0;
  uint64_t hist[16] = {};
  for (const Meta9& m : metas) {
    const vector<uint8_t> raw = readFileBytes(m.rawPath);
    const Oracle9 o = oracleScan(raw.data(), m.width, m.height);
    uint64_t bytes[8] = {};
    for (int k = 0; k < 8; ++k) bytes[k] = 32 + (o.bits[k] + 7) / 8;
    bool six = true;
    for (int k = 0; k < 8; ++k) if (m.hasCsvExpected[k] && bytes[k] != m.expected[k]) six = false;
    const bool attr = (o.rawTailBytes == m.rawTailBytes && o.tailCodeBits == m.tailCodeBits &&
                       o.sameRows == m.sameRows && o.totalRows == m.totalRows);
    if (six) ++sixOk;
    if (attr) ++attrOk;
    ++cases;
    for (int n = 1; n < 16; ++n) hist[n] += o.tailHist[n];
    out << m.id << ',' << m.dataset << ',' << m.width << ',' << m.height << ',' << m.rawBytes << ',' << m.qoy << ','
        << o.rawTailBytes << ',' << m.rawTailBytes << ',' << o.tailCodeBits << ',' << m.tailCodeBits << ','
        << o.sameRows << ',' << m.sameRows << ',' << o.totalRows << ',' << m.totalRows;
    for (int k = 0; k < 8; ++k) out << ',' << o.bits[k];
    for (int k = 0; k < 8; ++k) out << ',' << bytes[k];
    out << ',' << (six ? 1 : 0) << ',' << (attr ? 1 : 0);
    for (int n = 1; n < 16; ++n) out << ',' << o.tailHist[n];
    out << '\n';
    if (!six || !attr) {
      cerr << "oracle mismatch " << m.id << " six=" << six << " attr=" << attr << "\n";
    }
  }
  cout << "oracle: cases=" << cases << " six_columns_match=" << sixOk << " attr_match=" << attrOk << " tail_hist:";
  for (int n = 1; n < 16; ++n) cout << ' ' << n << '=' << hist[n];
  cout << "\n";
  return (sixOk == cases && attrOk == cases) ? 0 : 1;
}

// ---------------------------------------------------------------------------
// matrix command: one flags mask over all 306 streams (or --limit for smoke)
// ---------------------------------------------------------------------------
static int cmdMatrix(const Args& args) {
  const int mask = stoi(oneOpt(args, "flags"));
  if (mask < 0 || mask > 7) throw runtime_error("flags must be 0..7");
  const fs::path i420Csv = oneOpt(args, "i420");
  vector<fs::path> roots;
  for (const auto& s : manyOpt(args, "raw-root")) roots.emplace_back(s);
  if (roots.empty()) throw runtime_error("missing --raw-root");
  const fs::path oracleCsv = oneOpt(args, "oracle-csv");
  const fs::path outCsv = oneOpt(args, "out-csv");
  const fs::path dumpDir = oneOpt(args, "dump-dir", "", true);
  const string traceItem = oneOpt(args, "trace-item", "", true);
  const fs::path traceEventsCsv = oneOpt(args, "trace-events", "", true);
  const size_t limit = (size_t)stoull(oneOpt(args, "limit", "0", true));
  ensureParent(outCsv);
  if (!dumpDir.empty()) fs::create_directories(dumpDir);
  if (!traceEventsCsv.empty()) ensureParent(traceEventsCsv);
  const auto metas = loadManifest9(i420Csv, roots);
  const CsvTable ot = readCsv(oracleCsv);
  const int oId = colOf(ot, "id");
  int oBits = -1;
  {
    const string bn = "bits" + to_string(mask);
    oBits = colOf(ot, bn);
  }
  unordered_map<string, uint64_t> oracleBits;
  for (const auto& r : ot.rows) oracleBits[cell(r, oId)] = stoull(cell(r, oBits));

  ofstream out(outCsv);
  if (!out) throw runtime_error("cannot open matrix CSV");
  out << "mask,config,dataset,id,width,height,raw_bytes,qoy_ref,expected_bytes,encoded_bytes,byte_match,payload_bits,oracle_bits,bits_match,content_crc32,roundtrip_exact,decoded_bytes,"
         "full_blocks,left_blocks,up_blocks,zero_run_blocks,tail_blocks,tail_raw_bytes,left_tag14,up_tag14,left_fixed_total,left_rice_total,up_fixed_total,up_rice_total,"
         "tail_up_blocks,same_rows,copied_rows,row_flag_bits,run_short_tags,run_long_tokens,run_tokens_256,run_segments,max_run_blocks,up_ties_left";
  for (int n = 1; n < 16; ++n) out << ",tail_n" << n;
  out << ",rows_read,rows_encoded,bytes_read,max_row_read,row_buffer_bytes,write_calls,first_write_bytes,last_write_bytes,single_pass_ok,decode_stats_match\n";
  ofstream eventsOut;
  bool traceFound = false;
  uint64_t cases = 0, rtOk = 0, byteOk = 0, bitsOk = 0, traceOk = 0, statsOk = 0, wins = 0, dumped = 0;
  uint64_t totalRaw = 0, totalQoy = 0, totalBytes = 0;
  size_t processed = 0;
  for (const Meta9& m : metas) {
    if (limit != 0 && processed >= limit) break;
    ++processed;
    const vector<uint8_t> raw = readFileBytes(m.rawPath);
    if (raw.size() != m.rawBytes) throw runtime_error("raw size changed for " + m.id);
    const bool record = (!traceItem.empty() && m.id == traceItem);
    AuditedSink sink;
    AuditState audit(raw, m.width, m.height);
    audit.sink = &sink;
    audit.recordEvents = record;
    AuditedRowSource src(audit);
    AuditObserver obs(audit);
    const EncodeStats es = encodeI420(m.width, m.height, (uint8_t)mask, src, sink, CodecLimits(), &obs);
    uint64_t fullSum = 0, tailSum = 0, tailByteSum = 0, leftSum = 0, upSum = 0, zeroSum = 0;
    uint64_t leftT14Sum = 0, upT14Sum = 0, tailUpSum = 0, sameSum = 0, copiedSum = 0, rowFlagSum = 0;
    uint64_t shortSum = 0, longSum = 0, t256Sum = 0, segSum = 0, maxRunSum = 0, tieSum = 0;
    uint64_t lf[8] = {}, lr[7] = {}, uf[8] = {}, ur[7] = {}, tailHist[16] = {};
    for (int c = 0; c < 3; ++c) {
      const PlaneStats& ps = es.plane[c];
      fullSum += ps.fullBlocks; tailSum += ps.tailBlocks; tailByteSum += ps.tailRawBytes;
      leftSum += ps.leftBlocks; upSum += ps.upBlocks; zeroSum += ps.zeroRunBlocks;
      leftT14Sum += ps.leftTag14; upT14Sum += ps.upTag14; tailUpSum += ps.tailUpBlocks;
      sameSum += ps.identicalRows; copiedSum += ps.copiedRows; rowFlagSum += ps.rowFlagBits;
      shortSum += ps.runShortTags; longSum += ps.runLongTokens; t256Sum += ps.runTokens256;
      segSum += ps.runSegments; maxRunSum = max(maxRunSum, ps.maxRunBlocks); tieSum += ps.upTiesLeft;
      for (int i = 0; i < 8; ++i) { lf[i] += ps.leftFixed[i]; uf[i] += ps.upFixed[i]; }
      for (int i = 0; i < 7; ++i) { lr[i] += ps.leftRice[i]; ur[i] += ps.upRice[i]; }
      for (int n = 1; n < 16; ++n) tailHist[n] += ps.tailLenHist[n];
    }
    VectorSink dec(raw.size());
    DecodeStats ds;
    bool rt = false;
    try {
      ds = decodeI420(sink.data.data(), sink.data.size(), dec, CodecLimits());
      rt = (dec.data == raw);
    } catch (const exception& e) {
      cerr << "decode exception mask=" << mask << " id=" << m.id << ": " << e.what() << "\n";
    }
    const uint64_t obits = oracleBits.at(m.id);
    const uint64_t expected = m.hasCsvExpected[mask] ? m.expected[mask] : (32 + (obits + 7) / 8);
    const bool byteParity = (sink.data.size() == expected) && (sink.data.size() == 32 + (obits + 7) / 8);
    const bool bitsMatch = (es.payloadBits == obits);
    bool dsHist = true;
    for (int n = 1; n < 16; ++n) if (ds.tailLenHist[n] != tailHist[n]) dsHist = false;
    const bool statsMatch = (ds.fullBlocks == fullSum && ds.tailBlocks == tailSum && ds.tailRawBytes == tailByteSum &&
                             ds.leftBlocks == leftSum && ds.upBlocks == upSum && ds.zeroRunBlocks == zeroSum &&
                             ds.leftTag14 == leftT14Sum && ds.upTag14 == upT14Sum && ds.copiedRows == copiedSum &&
                             ds.rowFlagBits == rowFlagSum && ds.tailUpBlocks == tailUpSum && dsHist);
    const bool firstHeader = !sink.writes.empty() && sink.writes.front() == kHeaderBytes;
    const bool lastTail = !sink.writes.empty() && sink.writes.back() == kTailBytes;
    const bool trace_ok = audit.ok() && firstHeader && lastTail && sink.data.size() == es.totalBytes && ds.flags == (uint8_t)mask;
    const bool strict = sink.data.size() < m.qoy;
    ++cases;
    if (rt) ++rtOk;
    if (byteParity) ++byteOk;
    if (bitsMatch) ++bitsOk;
    if (trace_ok) ++traceOk;
    if (statsMatch) ++statsOk;
    if (strict) ++wins;
    totalRaw += raw.size(); totalQoy += m.qoy; totalBytes += sink.data.size();
    if (!dumpDir.empty()) {
      const fs::path op = dumpDir / (m.id + ".yuv8");
      ofstream f(op, ios::binary);
      if (!f) throw runtime_error("cannot write " + op.string());
      f.write((const char*)sink.data.data(), (streamsize)sink.data.size());
      if (!f) throw runtime_error("failed writing " + op.string());
      ++dumped;
    }
    if (record) {
      traceFound = true;
      if (!traceEventsCsv.empty()) {
        eventsOut.open(traceEventsCsv);
        if (!eventsOut) throw runtime_error("cannot open trace events CSV");
        eventsOut << "seq,event,plane,row,len,bytes_written\n";
        size_t seq = 0;
        for (const auto& ev : audit.events) eventsOut << seq++ << ',' << ev.name << ',' << ev.plane << ',' << ev.y << ',' << ev.len << ',' << ev.bytesWritten << '\n';
        eventsOut.close();
      }
    }
    out << mask << ',' << configName(mask) << ',' << m.dataset << ',' << m.id << ',' << m.width << ',' << m.height << ','
        << m.rawBytes << ',' << m.qoy << ',' << expected << ',' << sink.data.size() << ',' << (byteParity ? 1 : 0) << ','
        << es.payloadBits << ',' << obits << ',' << (bitsMatch ? 1 : 0) << ',' << crc32Bytes(sink.data.data(), sink.data.size() - 4) << ','
        << (rt ? 1 : 0) << ',' << dec.data.size() << ',' << fullSum << ',' << leftSum << ',' << upSum << ',' << zeroSum << ','
        << tailSum << ',' << tailByteSum << ',' << leftT14Sum << ',' << upT14Sum << ','
        << accumulate(begin(lf), end(lf), uint64_t(0)) << ',' << accumulate(begin(lr), end(lr), uint64_t(0)) << ','
        << accumulate(begin(uf), end(uf), uint64_t(0)) << ',' << accumulate(begin(ur), end(ur), uint64_t(0)) << ','
        << tailUpSum << ',' << sameSum << ',' << copiedSum << ',' << rowFlagSum << ','
        << shortSum << ',' << longSum << ',' << t256Sum << ',' << segSum << ',' << maxRunSum << ',' << tieSum;
    for (int n = 1; n < 16; ++n) out << ',' << tailHist[n];
    out << ',' << audit.rowsRead << ',' << audit.rowsEncoded << ',' << audit.bytesRead << ',' << audit.maxReadLen << ','
        << (2ull * m.width) << ',' << sink.writes.size() << ',' << (sink.writes.empty() ? 0 : sink.writes.front()) << ','
        << (sink.writes.empty() ? 0 : sink.writes.back()) << ',' << (trace_ok ? 1 : 0) << ',' << (statsMatch ? 1 : 0) << '\n';
  }
  out.close();
  if (!traceItem.empty() && !traceFound) throw runtime_error("trace-item not found: " + traceItem);
  cout << "matrix: flags=" << mask << " config=" << configName(mask) << " cases=" << cases
       << " roundtrip=" << rtOk << " byte_parity=" << byteOk << " bits_parity=" << bitsOk
       << " trace=" << traceOk << " decode_stats=" << statsOk << " wins=" << wins
       << " raw_total=" << totalRaw << " qoy_total=" << totalQoy << " bytes_total=" << totalBytes
       << " delta=" << ((int64_t)totalBytes - (int64_t)totalQoy) << " dumped=" << dumped << "\n";
  return (rtOk == cases && byteOk == cases && bitsOk == cases && traceOk == cases && statsOk == cases) ? 0 : 1;
}

// ---------------------------------------------------------------------------
// encode / decode CLI for independent parsing and smoke tests
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// encode / decode CLI for independent parsing and smoke tests
// ---------------------------------------------------------------------------
static int cmdEncode(const Args& args) {
  const fs::path rawPath = oneOpt(args, "raw");
  const uint32_t width = (uint32_t)stoul(oneOpt(args, "width"));
  const uint32_t height = (uint32_t)stoul(oneOpt(args, "height"));
  const int flags = stoi(oneOpt(args, "flags", "7"));
  const fs::path outPath = oneOpt(args, "out");
  ensureParent(outPath);
  const Geometry g = checkedGeometry(width, height, CodecLimits());
  const vector<uint8_t> raw = readFileBytes(rawPath);
  if (raw.size() != g.raw_bytes) throw runtime_error("encode: raw size does not match geometry");
  MemoryRowSource src(raw);
  VectorSink sink(raw.size() / 2 + 1024);
  const EncodeStats es = encodeI420(width, height, (uint8_t)flags, src, sink, CodecLimits());
  ofstream f(outPath, ios::binary);
  if (!f) throw runtime_error("cannot write " + outPath.string());
  f.write((const char*)sink.data.data(), (streamsize)sink.data.size());
  if (!f) throw runtime_error("failed writing " + outPath.string());
  cout << "encode: flags=" << flags << " raw_bytes=" << raw.size() << " stream_bytes=" << sink.data.size()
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
  cout << "decode: flags=" << (int)ds.flags << " stream_bytes=" << stream.size()
       << " raw_bytes=" << out.data.size() << " payload_bits=" << ds.payloadBits << "\n";
  return 0;
}


// ---------------------------------------------------------------------------
// Synthetic boundary tests for YUV9 switches
// ---------------------------------------------------------------------------
struct BoundaryLog {
  ofstream csv;
  long long checks = 0, passed = 0;
  map<string, pair<long long, long long>> bySuite;
  explicit BoundaryLog(const fs::path& p) {
    ensureParent(p); csv.open(p);
    if (!csv) throw runtime_error("cannot open boundary CSV");
    csv << "suite,case,check,expected,actual,pass\n";
  }
  void check(const string& suite, const string& name, const string& what,
             const string& expected, const string& actual) {
    const bool ok = (expected == actual);
    ++checks; if (ok) ++passed;
    auto& v = bySuite[suite]; ++v.first; if (ok) ++v.second;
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

static vector<uint8_t> makeFrame9(uint32_t w, uint32_t h,
                                  const function<uint8_t(int, uint32_t, uint32_t)>& fn) {
  const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
  const size_t pix = (size_t)w * h, cs = (size_t)cw * ch;
  vector<uint8_t> raw(pix + 2 * cs, 0);
  for (uint32_t y = 0; y < h; ++y) for (uint32_t x = 0; x < w; ++x) raw[(size_t)y * w + x] = fn(0, y, x);
  for (uint32_t y = 0; y < ch; ++y) for (uint32_t x = 0; x < cw; ++x) raw[pix + (size_t)y * cw + x] = fn(1, y, x);
  for (uint32_t y = 0; y < ch; ++y) for (uint32_t x = 0; x < cw; ++x) raw[pix + cs + (size_t)y * cw + x] = fn(2, y, x);
  return raw;
}
static vector<uint8_t> patternFrame9(uint32_t w, uint32_t h, uint32_t salt = 0) {
  return makeFrame9(w, h, [salt](int c, uint32_t y, uint32_t x) -> uint8_t {
    const uint32_t mix = x * 37u + y * 101u + (uint32_t)c * 53u + x * y * 13u + salt * 17u + 7u;
    return (uint8_t)(mix & 0xFFu);
  });
}
struct FrameRun9 {
  vector<uint8_t> raw, stream, decoded;
  EncodeStats es; DecodeStats ds; Oracle9 orc;
};
static FrameRun9 runFrame9(uint32_t w, uint32_t h, int flags, const vector<uint8_t>& raw,
                           const CodecLimits& limits = {}) {
  FrameRun9 r; r.raw = raw;
  MemoryRowSource src(raw);
  VectorSink sink(raw.size() / 2 + 1024);
  r.es = encodeI420(w, h, (uint8_t)flags, src, sink, limits);
  r.stream = move(sink.data);
  VectorSink dec(raw.size());
  r.ds = decodeI420(r.stream.data(), r.stream.size(), dec, limits);
  r.decoded = move(dec.data);
  r.orc = oracleScan(raw.data(), w, h);
  return r;
}
static FrameRun9 checkFrame9(BoundaryLog& log, const string& suite, const string& name,
                             uint32_t w, uint32_t h, int flags, const vector<uint8_t>& raw) {
  FrameRun9 r = runFrame9(w, h, flags, raw);
  log.check(suite, name, "roundtrip", "exact", r.decoded == raw ? "exact" : "mismatch");
  log.check(suite, name, "decoded_bytes", to_string(raw.size()), to_string(r.decoded.size()));
  log.check(suite, name, "payload_bits_oracle", to_string(r.orc.bits[flags]), to_string(r.es.payloadBits));
  log.check(suite, name, "stream_size", to_string(32 + (r.orc.bits[flags] + 7) / 8), to_string(r.stream.size()));
  log.check(suite, name, "decode_flags", to_string(flags), to_string((int)r.ds.flags));
  return r;
}

static void fixCrc9(vector<uint8_t>& s) {
  if (s.size() >= kOverheadBytes) wr32(s.data() + s.size() - 4, crc32Bytes(s.data(), s.size() - 4));
}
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
static vector<uint8_t> wrapPayload9(uint32_t w, uint32_t h, uint8_t flags,
                                    const vector<uint8_t>& payload, uint32_t payloadBits) {
  const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
  const uint64_t rawBytes = (uint64_t)w * h + 2ull * cw * ch;
  const uint64_t total = kHeaderBytes + payload.size() + kTailBytes;
  if (total > kMaxStreamBytes || rawBytes > 0xFFFFFFFFull || payload.size() != ((uint64_t)payloadBits + 7) / 8)
    throw runtime_error("wrapPayload9: invalid sizes");
  vector<uint8_t> s((size_t)total, 0);
  s[0] = 'Q'; s[1] = 'N'; s[2] = 'Y'; s[3] = '9';
  s[4] = 2; s[5] = 0; s[6] = flags; s[7] = 0;
  wr32(s.data() + 8, w); wr32(s.data() + 12, h); wr32(s.data() + 16, (uint32_t)rawBytes);
  if (!payload.empty()) memcpy(s.data() + kHeaderBytes, payload.data(), payload.size());
  wr32(s.data() + total - 12, payloadBits);
  wr32(s.data() + total - 8, (uint32_t)total);
  wr32(s.data() + total - 4, crc32Bytes(s.data(), (size_t)total - 4));
  return s;
}

static int cmdBoundary(const Args& args) {
  const fs::path outCsv = oneOpt(args, "out-csv");
  const fs::path summaryCsv = oneOpt(args, "summary-csv");
  BoundaryLog log(outCsv);

  // Unit: width thresholds and all ZigZag differences.
  for (int v : {0, 1, 2, 3, 4, 7, 8, 15, 16, 31, 32, 63, 64, 127, 128, 255}) {
    const int expected = v == 0 ? 0 : v < 4 ? 2 : v < 8 ? 3 : v < 16 ? 4 : v < 32 ? 5
                        : v < 64 ? 6 : v < 128 ? 7 : 8;
    log.check("unit", "widthOf_" + to_string(v), "width", to_string(expected), to_string(widthOf(v)));
  }
  for (int d = -128; d <= 127; ++d) {
    const int z = zigzagRaw(d);
    log.check("unit", "zigzag_" + to_string(d), "roundtrip", to_string(d), to_string(unzigzag((uint32_t)z)));
  }

  // Every tail length 1..15 under every flags mask.
  for (int n = 1; n <= 15; ++n) {
    const vector<uint8_t> raw = patternFrame9((uint32_t)(16 + n), 1, (uint32_t)n);
    for (int mask = 0; mask < 8; ++mask) {
      const string name = "n" + to_string(n) + "_m" + to_string(mask);
      FrameRun9 r = checkFrame9(log, "tail_all_masks", name, (uint32_t)(16 + n), 1, mask, raw);
      const PlaneStats& ps = r.es.plane[0];
      log.check("tail_all_masks", name, "y_tail_blocks", "1", to_string(ps.tailBlocks));
      log.check("tail_all_masks", name, "y_tail_len_hist", "1", to_string(ps.tailLenHist[n]));
      log.check("tail_all_masks", name, "y_tail_raw_bytes", to_string(n), to_string(ps.tailRawBytes));
      log.check("tail_all_masks", name, "y_tail_code_bits_nonzero", (mask & 1) ? "1" : "0",
                ps.tailCodeBits > 0 ? "1" : "0");
    }
  }

  // Zero-residual short tails are GH blocks, not RUN entries and not raw tails.
  for (int n = 1; n <= 15; ++n) {
    const uint32_t w = (uint32_t)(16 + n);
    vector<uint8_t> raw = makeFrame9(w, 1, [](int, uint32_t, uint32_t) -> uint8_t { return 0; });
    for (int mask : {1, 3}) {
      const string name = "zero_n" + to_string(n) + "_m" + to_string(mask);
      FrameRun9 r = checkFrame9(log, "tail_zero", name, w, 1, mask, raw);
      const PlaneStats& ps = r.es.plane[0];
      log.check("tail_zero", name, "y_tail_code_bits", "4", to_string(ps.tailCodeBits));
      log.check("tail_zero", name, "y_zero_run_blocks", "1", to_string(ps.zeroRunBlocks));
      log.check("tail_zero", name, "y_tail_blocks", "1", to_string(ps.tailBlocks));
      log.check("tail_zero", name, "y_tail_len", "1", to_string(ps.tailLenHist[n]));
    }
    // flag bit0 off: raw tail, no tail GH bits.
    FrameRun9 r0 = runFrame9(w, 1, 0, raw);
    log.check("tail_zero", "zero_n" + to_string(n) + "_m0", "y_tail_code_bits", "0", to_string(r0.es.plane[0].tailCodeBits));
    log.check("tail_zero", "zero_n" + to_string(n) + "_m0", "payload_bits_oracle", to_string(r0.orc.bits[0]), to_string(r0.es.payloadBits));
  }

  // UP on a short tail: row1 equals row0; tail left cost > 9, up residual zero => UP used.
  for (int n = 1; n <= 15; ++n) {
    const uint32_t w = (uint32_t)(16 + n);
    vector<uint8_t> raw = makeFrame9(w, 2, [n](int c, uint32_t y, uint32_t x) -> uint8_t {
      (void)y; (void)n;
      if (c == 0) {
        if (x < 15) return (uint8_t)((x * 37u + 9u) & 0xFFu);
        if (x == 15) return 0;
        return 100; // all tail samples equal 100
      }
      return (uint8_t)((x * 7u + (uint32_t)c * 29u + 3u) & 0xFFu);
    });
    for (int mask : {1, 3}) {
      const string name = "uptail_n" + to_string(n) + "_m" + to_string(mask);
      FrameRun9 r = checkFrame9(log, "tail_up", name, w, 2, mask, raw);
      log.check("tail_up", name, "y_tail_up_blocks", "1", to_string(r.es.plane[0].tailUpBlocks));
      log.check("tail_up", name, "y_up_blocks", "2", to_string(r.es.plane[0].upBlocks));
    }
    for (int mask : {5, 7}) {
      const string name = "uptail_rowcopy_n" + to_string(n) + "_m" + to_string(mask);
      FrameRun9 r = checkFrame9(log, "tail_up", name, w, 2, mask, raw);
      log.check("tail_up", name, "y_copied_rows", "1", to_string(r.es.plane[0].copiedRows));
      log.check("tail_up", name, "y_tail_up_blocks", "0", to_string(r.es.plane[0].tailUpBlocks));
    }
  }

  // Tag 14: canonical truncated-Rice decode, noncanonical escapes, nested noncanonical.
  {
    const uint32_t w = 16, h = 1;
    BitPacker bp;
    bp.put(14, 4);
    bp.put(0, 4); bp.put(4, 8);       // first u = 4: escape + 8-bit 4
    for (int i = 0; i < 15; ++i) bp.put(1, 1); // remaining u = 0: one 1 bit each
    bp.put(0, 4); bp.put(0, 4);       // U/V tails (n=8, zero -> tag0 fixed width0)
    vector<uint8_t> s = wrapPayload9(w, h, 7, bp.bytes, (uint32_t)bp.bits);
    vector<uint8_t> expected = makeFrame9(w, h, [](int c, uint32_t, uint32_t) -> uint8_t { return c == 0 ? 2 : 0; });
    DecodeStats ds;
    string err;
    bool ok = false;
    try { VectorSink out; ds = decodeI420(s.data(), s.size(), out, CodecLimits()); ok = (out.data == expected); }
    catch (const CodecError& e) { err = e.code; }
    log.check("tag14", "canonical_escape_u4", "decode_exact", "1", ok ? "1" : "0");
    log.check("tag14", "canonical_escape_u4", "left_tag14_blocks", "1", to_string(ds.leftTag14));
    log.check("tag14", "canonical_escape_u4", "tail_blocks", "2", to_string(ds.tailBlocks));
  }
  for (uint32_t bad = 0; bad < 4; ++bad) {
    BitPacker bp;
    bp.put(14, 4); bp.put(0, 4); bp.put(bad, 8);
    vector<uint8_t> s = wrapPayload9(16, 1, 7, bp.bytes, (uint32_t)bp.bits);
    log.check("tag14", "noncanonical_u" + to_string(bad), "error", "noncanonical_tag14", decodeErrorOf(s));
  }
  {
    BitPacker bp;
    bp.put(14, 4); bp.put(0, 4); bp.put(0, 4); // only 4 of the 8 escape bits
    vector<uint8_t> s = wrapPayload9(16, 1, 7, bp.bytes, (uint32_t)bp.bits);
    log.check("tag14", "truncated_escape", "error", "truncated_payload", decodeErrorOf(s));
  }
  {
    // Row 0: tag1 (fixed width 2) + 16 x u=1; row 1: UP prefix + nested tag14 + noncanonical u=0.
    BitPacker bp;
    bp.put(1, 4);
    for (int i = 0; i < 16; ++i) bp.put(1, 2);
    bp.put(15, 4); bp.put(1, 1); bp.put(14, 4); bp.put(0, 4); bp.put(0, 8);
    vector<uint8_t> s = wrapPayload9(16, 2, 3, bp.bytes, (uint32_t)bp.bits);
    log.check("tag14", "nested_up_noncanonical", "error", "noncanonical_tag14", decodeErrorOf(s));
  }

  // Tag14 replaces Rice k=6 only when the flag is on; flag off uses original Rice k=6.
  {
    uint8_t u[16];
    u[0] = 255; for (int i = 1; i < 16; ++i) u[i] = 60;
    vector<uint8_t> raw = makeFrame9(16, 1, [](int, uint32_t, uint32_t) -> uint8_t { return 0; });
    int prev = 0;
    for (int i = 0; i < 16; ++i) { prev = (uint8_t)(prev + unzigzag(u[i])); raw[(size_t)i] = (uint8_t)prev; }
    FrameRun9 r0 = checkFrame9(log, "tag14", "old_k6_m0", 16, 1, 0, raw);
    log.check("tag14", "old_k6_m0", "left_rice_k6", "1", to_string(r0.es.plane[0].leftRice[6]));
    log.check("tag14", "old_k6_m0", "left_tag14", "0", to_string(r0.es.plane[0].leftTag14));
    FrameRun9 r2 = checkFrame9(log, "tag14", "old_k6_m2", 16, 1, 2, raw);
    log.check("tag14", "old_k6_m2", "left_rice_k5", "1", to_string(r2.es.plane[0].leftRice[5]));
    log.check("tag14", "old_k6_m2", "left_rice_k6", "0", to_string(r2.es.plane[0].leftRice[6]));
    log.check("tag14", "old_k6_m2", "left_tag14", "0", to_string(r2.es.plane[0].leftTag14));
  }
  {
    uint8_t u[16] = {}; u[0] = 255;
    vector<uint8_t> raw = makeFrame9(16, 1, [](int, uint32_t, uint32_t) -> uint8_t { return 0; });
    int prev = 0;
    for (int i = 0; i < 16; ++i) { prev = (uint8_t)(prev + unzigzag(u[i])); raw[(size_t)i] = (uint8_t)prev; }
    for (int mask : {2, 3}) {
      const string name = "tag14_winner_m" + to_string(mask);
      FrameRun9 r = checkFrame9(log, "tag14", name, 16, 1, mask, raw);
      log.check("tag14", name, "left_tag14", "1", to_string(r.es.plane[0].leftTag14));
      log.check("tag14", name, "left_blocks", "1", to_string(r.es.plane[0].leftBlocks));
    }
  }

  // ROW_COPY: identical rows, differing rows, first-row no flag, flag positions crafted.
  {
    const uint32_t w = 17, h = 3;
    vector<uint8_t> raw = makeFrame9(w, h, [](int c, uint32_t y, uint32_t x) -> uint8_t {
      const uint32_t yy = (y == 1 ? 0u : y);
      return (uint8_t)((x * 37u + yy * 101u + (uint32_t)c * 53u + 7u) & 0xFFu);
    });
    for (int mask : {4, 5, 7}) {
      const string name = "same_rows_m" + to_string(mask);
      FrameRun9 r = checkFrame9(log, "row_copy", name, w, h, mask, raw);
      log.check("row_copy", name, "y_identical_rows", "1", to_string(r.es.plane[0].identicalRows));
      log.check("row_copy", name, "y_copied_rows", "1", to_string(r.es.plane[0].copiedRows));
      log.check("row_copy", name, "y_row_flag_bits", "2", to_string(r.es.plane[0].rowFlagBits));
      uint64_t copied = 0, flags = 0;
      for (int c = 0; c < 3; ++c) { copied += r.es.plane[c].copiedRows; flags += r.es.plane[c].rowFlagBits; }
      log.check("row_copy", name, "total_copied_rows", "3", to_string(copied));
      log.check("row_copy", name, "total_row_flag_bits", "4", to_string(flags));
    }
    for (int mask : {0, 3}) {
      const string name = "same_rows_m" + to_string(mask);
      FrameRun9 r = checkFrame9(log, "row_copy", name, w, h, mask, raw);
      log.check("row_copy", name, "y_identical_rows", "1", to_string(r.es.plane[0].identicalRows));
      log.check("row_copy", name, "copied_rows", "0", to_string(r.es.plane[0].copiedRows));
      log.check("row_copy", name, "row_flag_bits", "0", to_string(r.es.plane[0].rowFlagBits));
    }
  }
  {
    // Crafted row-copy stream: w=1,h=2,flags=4; Y row0 raw 5, Y row1 flag 1; U/V raw 0.
    BitPacker bp;
    bp.put(5, 8); bp.put(1, 1); bp.put(0, 8); bp.put(0, 8);
    vector<uint8_t> s = wrapPayload9(1, 2, 4, bp.bytes, (uint32_t)bp.bits);
    vector<uint8_t> expected = {5, 5, 0, 0};
    VectorSink out; DecodeStats ds;
    string err; bool ok = false;
    try { ds = decodeI420(s.data(), s.size(), out, CodecLimits()); ok = (out.data == expected); }
    catch (const CodecError& e) { err = e.code; }
    log.check("row_copy", "crafted_rowcopy_bits", "decode_exact", "1", ok ? "1" : "0");
    log.check("row_copy", "crafted_rowcopy_bits", "copied_rows", "1", to_string(ds.copiedRows));
    log.check("row_copy", "crafted_rowcopy_bits", "row_flag_bits", "1", to_string(ds.rowFlagBits));
  }

  // All eight masks on random frames of several geometries.
  for (auto wh : vector<pair<uint32_t, uint32_t>>{{1, 1}, {15, 2}, {17, 3}, {31, 5}, {33, 2}, {16, 2}}) {
    const uint32_t w = wh.first, h = wh.second;
    const vector<uint8_t> raw = patternFrame9(w, h, w * 31u + h);
    const uint32_t ch = (h + 1) / 2;
    const uint64_t totalRows = (uint64_t)h + 2ull * ch;
    for (int mask = 0; mask < 8; ++mask) {
      const string name = to_string(w) + "x" + to_string(h) + "_m" + to_string(mask);
      FrameRun9 r = checkFrame9(log, "flags_matrix", name, w, h, mask, raw);
      log.check("flags_matrix", name, "encode_flags", to_string(mask), to_string((int)r.es.flags));
      uint64_t flags = 0;
      for (int c = 0; c < 3; ++c) flags += r.es.plane[c].rowFlagBits;
      log.check("flags_matrix", name, "row_flag_bits", (mask & 4) ? to_string(totalRows - 3) : "0", to_string(flags));
    }
  }

  // Header/tail layout and version/flags distinction inside YUV9.
  {
    const uint32_t w = 37, h = 5;
    const vector<uint8_t> raw = patternFrame9(w, h, 5);
    FrameRun9 r = runFrame9(w, h, 7, raw);
    const auto& s = r.stream;
    const auto& e = r.es;
    log.check("layout", "header_tail", "stream_roundtrip", "exact", r.decoded == raw ? "exact" : "mismatch");
    log.check("layout", "header_tail", "magic", "QNY9", string((const char*)s.data(), 4));
    log.check("layout", "header_tail", "version", "2", to_string(s[4]));
    log.check("layout", "header_tail", "layout", "0", to_string(s[5]));
    log.check("layout", "header_tail", "flags", "7", to_string(s[6]));
    log.check("layout", "header_tail", "reserved_byte7", "0", to_string(s[7]));
    log.check("layout", "header_tail", "width", to_string(w), to_string(rd32(s.data() + 8)));
    log.check("layout", "header_tail", "height", to_string(h), to_string(rd32(s.data() + 12)));
    log.check("layout", "header_tail", "raw_size", to_string(raw.size()), to_string(rd32(s.data() + 16)));
    log.check("layout", "header_tail", "total_bytes", to_string(s.size()), to_string(rd32(s.data() + s.size() - 8)));
    log.check("layout", "header_tail", "payload_bits", to_string(e.payloadBits), to_string(rd32(s.data() + s.size() - 12)));
    log.check("layout", "header_tail", "crc32", to_string(crc32Bytes(s.data(), s.size() - 4)), to_string(rd32(s.data() + s.size() - 4)));
    log.check("layout", "header_tail", "overhead_bytes", "32", to_string(s.size() - e.payloadBytes));
    log.check("layout", "header_tail", "stream_formula", to_string(32 + (e.payloadBits + 7) / 8), to_string(s.size()));
    log.check("layout", "header_tail", "payload_bits_oracle", to_string(r.orc.bits[7]), to_string(e.payloadBits));
  }

  log.finish(summaryCsv);
  cout << "boundary: checks=" << log.checks << " passed=" << log.passed << "\n";
  return log.checks == log.passed ? 0 : 1;
}

// ---------------------------------------------------------------------------
// Negative tests: corruption + syntax errors
// ---------------------------------------------------------------------------
struct ErrorLog {
  ofstream csv;
  long long total = 0, passed = 0;
  map<string, pair<long long, long long>> byTest;
  map<string, long long> byActual;
  explicit ErrorLog(const fs::path& p) {
    ensureParent(p); csv.open(p);
    if (!csv) throw runtime_error("cannot open errors CSV");
    csv << "scope,case,test,param,expected,actual,pass\n";
  }
  void add(const string& scope, const string& scopeCase, const string& test, const string& param,
           const string& expected, const string& actual) {
    const bool ok = (expected == "rejected") ? (actual != "ok") : (actual == expected);
    ++total; if (ok) ++passed;
    auto& v = byTest[scope + "|" + test]; ++v.first; if (ok) ++v.second;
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

static int cmdErrors(const Args& args) {
  const fs::path outCsv = oneOpt(args, "out-csv");
  const fs::path summaryCsv = oneOpt(args, "summary-csv");
  const fs::path actualCsv = oneOpt(args, "actual-csv");
  ErrorLog log(outCsv);

  // Find a small flags=7 frame with at least one payload padding bit.
  const uint32_t sw = 51, sh = 3;
  vector<uint8_t> sraw, svalid;
  EncodeStats se;
  for (uint32_t salt = 0; salt < 128; ++salt) {
    sraw = patternFrame9(sw, sh, salt);
    MemoryRowSource src(sraw);
    VectorSink sink(sraw.size() / 2 + 1024);
    se = encodeI420(sw, sh, 7, src, sink, CodecLimits());
    if (se.padBits > 0) { svalid = move(sink.data); break; }
  }
  if (se.padBits == 0) throw runtime_error("errors: no padding-bit small frame found");
  const uint32_t spb = (uint32_t)se.payloadBits;
  const uint32_t spayloadBytes = (uint32_t)se.payloadBytes;
  const size_t sbytes = svalid.size();
  if (decodeErrorOf(svalid) != "ok") throw runtime_error("errors: synthetic valid flags7 frame does not decode");

  for (size_t keep = 0; keep < sbytes; ++keep) {
    vector<uint8_t> t(svalid.begin(), svalid.begin() + (ptrdiff_t)keep);
    log.add("synthetic", "small_flags7", "truncate_prefix", to_string(keep), "rejected", decodeErrorOf(t));
  }
  for (size_t extra : {1u, 2u, 7u, 12u, 13u, 64u}) {
    vector<uint8_t> t = svalid; t.insert(t.end(), extra, 0);
    log.add("synthetic", "small_flags7", "append_trailing", to_string(extra), "rejected", decodeErrorOf(t));
  }
  for (size_t i = 0; i < sbytes; ++i) {
    for (int b = 0; b < 8; ++b) {
      vector<uint8_t> t = svalid; t[i] ^= (uint8_t)(1u << b);
      log.add("synthetic", "small_flags7", "bitflip", to_string(i) + ":" + to_string(b), "rejected", decodeErrorOf(t));
    }
  }
  auto mutate = [&](const string& name, const function<void(vector<uint8_t>&)>& fn,
                    const string& expected, bool repair = true) {
    vector<uint8_t> t = svalid; fn(t); if (repair) fixCrc9(t);
    log.add("synthetic", "small_flags7", name, "-", expected, decodeErrorOf(t));
  };
  mutate("bad_magic", [](vector<uint8_t>& t) { t[0] ^= 1; }, "bad_magic");
  mutate("old_yuv8_magic", [](vector<uint8_t>& t) { t[0]='Q'; t[1]='N'; t[2]='Y'; t[3]='8'; t[4]=1; t[6]=0; }, "bad_magic");
  mutate("bad_version", [](vector<uint8_t>& t) { t[4] = 1; }, "bad_version");
  mutate("unsupported_layout", [](vector<uint8_t>& t) { t[5] = 1; }, "unsupported_layout");
  mutate("unsupported_flags_bit3", [](vector<uint8_t>& t) { t[6] |= 8; }, "unsupported_flags");
  mutate("unsupported_flags_ff", [](vector<uint8_t>& t) { t[6] = 0xFF; }, "unsupported_flags");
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
    CodecLimits lim; lim.max_raw_bytes = sraw.size() - 1;
    log.add("synthetic", "small_flags7", "capacity_max_raw_bytes", "-", "capacity_exceeded", decodeErrorOf(svalid, lim));
    lim = CodecLimits(); lim.max_dimension = sw - 1;
    log.add("synthetic", "small_flags7", "dimension_limit", "-", "dimension_limit", decodeErrorOf(svalid, lim));
  }

  // Crafted malformed payloads with valid header/tail CRC.
  auto crafted = [&](const string& name, uint32_t w, uint32_t h, uint8_t flags,
                     const function<void(BitPacker&)>& fn, const string& expected) {
    BitPacker bp; fn(bp);
    vector<uint8_t> s = wrapPayload9(w, h, flags, bp.bytes, (uint32_t)bp.bits);
    log.add("synthetic", "crafted", name, "-", expected, decodeErrorOf(s));
  };
  crafted("up_on_first_row", 16, 1, 7, [](BitPacker& b) { b.put(15, 4); b.put(1, 1); b.put(0, 4); }, "up_on_first_row");
  crafted("illegal_nested_tag", 16, 2, 3, [](BitPacker& b) {
    b.put(1, 4); for (int i = 0; i < 16; ++i) b.put(1, 2);
    b.put(15, 4); b.put(1, 1); b.put(15, 4);
  }, "illegal_nested_tag");
  crafted("run_crosses_row_one_block", 16, 1, 7, [](BitPacker& b) {
    b.put(15, 4); b.put(0, 1); b.put(1, 8);
  }, "run_crosses_row");
  crafted("run_crosses_row_with_tail", 24, 1, 7, [](BitPacker& b) {
    b.put(15, 4); b.put(0, 1); b.put(1, 8);
  }, "run_crosses_row");
  crafted("overlong_unary", 16, 1, 7, [](BitPacker& b) {
    b.put(8, 4); for (int i = 0; i < 256; ++i) b.put(0, 1);
  }, "overlong_unary");
  crafted("u_out_of_range", 16, 1, 7, [](BitPacker& b) {
    b.put(9, 4); for (int i = 0; i < 128; ++i) b.put(0, 1); b.put(1, 1); b.put(0, 1);
  }, "u_out_of_range");
  crafted("truncated_payload_tag_only", 16, 1, 7, [](BitPacker& b) { b.put(1, 4); }, "truncated_payload");
  for (uint32_t bad = 0; bad < 4; ++bad) {
    crafted("noncanonical_tag14_u" + to_string(bad), 16, 1, 7, [bad](BitPacker& b) {
      b.put(14, 4); b.put(0, 4); b.put(bad, 8);
    }, "noncanonical_tag14");
  }
  crafted("truncated_tag14_escape", 16, 1, 7, [](BitPacker& b) {
    b.put(14, 4); b.put(0, 4); b.put(0, 4);
  }, "truncated_payload");
  crafted("nested_up_noncanonical_tag14", 16, 2, 3, [](BitPacker& b) {
    b.put(1, 4); for (int i = 0; i < 16; ++i) b.put(1, 2);
    b.put(15, 4); b.put(1, 1); b.put(14, 4); b.put(0, 4); b.put(0, 8);
  }, "noncanonical_tag14");

  log.finish(summaryCsv, actualCsv);
  cout << "errors: cases=" << log.total << " passed=" << log.passed << "\n";
  return log.total == log.passed ? 0 : 1;
}


// ---------------------------------------------------------------------------
// round9-newdata supplemental holdout (14 new video frames; NOT part of 306)
// ---------------------------------------------------------------------------
static int cmdSupplement(const Args& args) {
  const fs::path itemsCsv = oneOpt(args, "items");
  const fs::path baselineCsv = oneOpt(args, "baseline");
  const fs::path rawRoot = oneOpt(args, "raw-root");
  const fs::path outCsv = oneOpt(args, "out-csv");
  const fs::path dumpDir = oneOpt(args, "dump-dir", "", true);
  const int flags = stoi(oneOpt(args, "flags", "7"));
  if (flags < 0 || flags > 7) throw runtime_error("flags must be 0..7");
  ensureParent(outCsv);
  if (!dumpDir.empty()) fs::create_directories(dumpDir);

  const CsvTable items = readCsv(itemsCsv);
  const int icId = colOf(items, "id"), icCat = colOf(items, "category"), icGroup = colOf(items, "group");
  const int icW = colOf(items, "width"), icH = colOf(items, "height"), icKind = colOf(items, "source_kind");
  const int icTs = colOf(items, "timestamp_s"), icSha = colOf(items, "i420_sha256");
  const CsvTable base = readCsv(baselineCsv);
  const int bcId = colOf(base, "id"), bcL = colOf(base, "layout"), bcUp = colOf(base, "upstream");
  const int bcBytes = colOf(base, "bytes"), bcW = colOf(base, "width"), bcH = colOf(base, "height");
  unordered_map<string, const vector<string>*> qoy;
  for (const auto& r : base.rows) {
    if (cell(r, bcL) != "i420") continue;
    const string id = cell(r, bcId);
    if (qoy.count(id)) throw runtime_error("duplicate supplement i420 baseline id: " + id);
    if (cell(r, bcUp) != "qoy") throw runtime_error("unexpected supplement baseline codec for " + id);
    qoy[id] = &r;
  }
  if (qoy.size() != items.rows.size()) throw runtime_error("supplement baseline/item count mismatch");

  ofstream out(outCsv);
  if (!out) throw runtime_error("cannot open supplement CSV");
  out << "id,category,group,source_kind,timestamp_s,width,height,raw_bytes,qoy_ref,encoded_bytes,delta_bytes,saving_pct,ratio,result,"
         "payload_bits,oracle_bits,bits_match,roundtrip_exact,decoded_bytes,single_pass_ok,"
         "full_blocks,left_blocks,up_blocks,zero_run_blocks,tail_blocks,copied_rows,content_crc32,raw_sha256_provided\n";
  uint64_t cases = 0, rtOk = 0, bitsOk = 0, traceOk = 0, wins = 0, eq = 0, losses = 0, dumped = 0;
  uint64_t totalRaw = 0, totalQoy = 0, totalBytes = 0;
  for (const auto& it : items.rows) {
    const string id = cell(it, icId);
    auto bit = qoy.find(id);
    if (bit == qoy.end()) throw runtime_error("supplement item missing baseline: " + id);
    const auto& br = *bit->second;
    const uint32_t w = (uint32_t)stoul(cell(it, icW)), h = (uint32_t)stoul(cell(it, icH));
    const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
    const uint64_t rawBytes = (uint64_t)w * h + 2ull * cw * ch;
    if (w != (uint32_t)stoul(cell(br, bcW)) || h != (uint32_t)stoul(cell(br, bcH)))
      throw runtime_error("supplement geometry mismatch: " + id);
    if ((uint64_t)fs::file_size(rawRoot / (id + "_i420.raw")) != rawBytes)
      throw runtime_error("supplement raw size mismatch: " + id);
    const uint64_t qoyBytes = stoull(cell(br, bcBytes));
    const vector<uint8_t> raw = readFileBytes(rawRoot / (id + "_i420.raw"));
    AuditedSink sink;
    AuditState audit(raw, w, h);
    audit.sink = &sink;
    AuditedRowSource src(audit);
    AuditObserver obs(audit);
    const EncodeStats es = encodeI420(w, h, (uint8_t)flags, src, sink, CodecLimits(), &obs);
    VectorSink dec(raw.size());
    DecodeStats ds;
    bool rt = false;
    try { ds = decodeI420(sink.data.data(), sink.data.size(), dec, CodecLimits()); rt = (dec.data == raw); }
    catch (const exception& e) { cerr << "supplement decode exception " << id << ": " << e.what() << "\n"; }
    const Oracle9 o = oracleScan(raw.data(), w, h);
    const bool bitsMatch = (es.payloadBits == o.bits[flags]);
    const bool firstHeader = !sink.writes.empty() && sink.writes.front() == kHeaderBytes;
    const bool lastTail = !sink.writes.empty() && sink.writes.back() == kTailBytes;
    const bool trace_ok = audit.ok() && firstHeader && lastTail && sink.data.size() == es.totalBytes;
    uint64_t fullSum = 0, leftSum = 0, upSum = 0, zeroSum = 0, tailSum = 0, copiedSum = 0;
    for (int c = 0; c < 3; ++c) {
      const PlaneStats& ps = es.plane[c];
      fullSum += ps.fullBlocks; leftSum += ps.leftBlocks; upSum += ps.upBlocks;
      zeroSum += ps.zeroRunBlocks; tailSum += ps.tailBlocks; copiedSum += ps.copiedRows;
    }
    const bool strict = sink.data.size() < qoyBytes;
    const bool equal = sink.data.size() == qoyBytes;
    ++cases; if (rt) ++rtOk; if (bitsMatch) ++bitsOk; if (trace_ok) ++traceOk;
    if (strict) ++wins; else if (equal) ++eq; else ++losses;
    totalRaw += raw.size(); totalQoy += qoyBytes; totalBytes += sink.data.size();
    if (!dumpDir.empty()) {
      const fs::path op = dumpDir / (id + ".yuv8");
      ofstream f(op, ios::binary);
      if (!f) throw runtime_error("cannot write " + op.string());
      f.write((const char*)sink.data.data(), (streamsize)sink.data.size());
      if (!f) throw runtime_error("failed writing " + op.string());
      ++dumped;
    }
    out << id << ',' << cell(it, icCat) << ',' << cell(it, icGroup) << ',' << cell(it, icKind) << ','
        << cell(it, icTs) << ',' << w << ',' << h << ',' << raw.size() << ',' << qoyBytes << ','
        << sink.data.size() << ',' << ((int64_t)sink.data.size() - (int64_t)qoyBytes) << ','
        << fixed << setprecision(6) << ((double)((int64_t)qoyBytes - (int64_t)sink.data.size()) / (double)qoyBytes * 100.0) << ','
        << setprecision(8) << ((double)sink.data.size() / (double)qoyBytes) << ','
        << (strict ? "<" : (equal ? "=" : ">")) << ',' << es.payloadBits << ',' << o.bits[flags] << ','
        << (bitsMatch ? 1 : 0) << ',' << (rt ? 1 : 0) << ',' << dec.data.size() << ',' << (trace_ok ? 1 : 0) << ','
        << fullSum << ',' << leftSum << ',' << upSum << ',' << zeroSum << ',' << tailSum << ',' << copiedSum << ','
        << crc32Bytes(sink.data.data(), sink.data.size() - 4) << ',' << cell(it, icSha) << '\n';
  }
  out.close();
  cout << "supplement: flags=" << flags << " cases=" << cases << " roundtrip=" << rtOk << " bits_parity=" << bitsOk
       << " trace=" << traceOk << " wins=" << wins << " equal=" << eq << " losses=" << losses
       << " raw_total=" << totalRaw << " qoy_total=" << totalQoy << " bytes_total=" << totalBytes
       << " delta=" << ((int64_t)totalBytes - (int64_t)totalQoy) << " dumped=" << dumped << "\n";
  return (cases == items.rows.size() && rtOk == cases && bitsOk == cases && traceOk == cases) ? 0 : 1;
}


int main(int argc, char** argv) {
  try {
    if (argc < 2) { cerr << "usage: yuv9_tool oracle|matrix|boundary|errors|supplement|encode|decode [options]\n"; return 2; }
    const string cmd = argv[1];
    const Args args = parseArgs(argc, argv, 2);
    if (cmd == "oracle") return cmdOracle(args);
    if (cmd == "matrix") return cmdMatrix(args);
    if (cmd == "encode") return cmdEncode(args);
    if (cmd == "decode") return cmdDecode(args);
    if (cmd == "boundary") return cmdBoundary(args);
    if (cmd == "errors") return cmdErrors(args);
    if (cmd == "supplement") return cmdSupplement(args);
    cerr << "unknown command: " << cmd << "\n";
    return 2;
  } catch (const exception& e) {
    cerr << "fatal: " << e.what() << "\n";
    return 2;
  }
}
