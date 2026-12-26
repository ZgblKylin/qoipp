// Independent bit-length estimator for round-7 W8/GW8/GH16 and GH16+zero-run models.
// Written from the prose model in review-rate6/REVIEW.md; does not call the PowerShell probe.
#include <bits/stdc++.h>
#include <filesystem>
using namespace std;
namespace fs = std::filesystem;

struct Table { vector<string> head; vector<vector<string>> rows; };
static vector<string> splitLine(const string& line) {
  vector<string> out; string cur; bool q = false;
  for (size_t i = 0; i < line.size(); ++i) {
    char c = line[i];
    if (q) { if (c == '"') { if (i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; ++i; } else q = false; } else cur += c; }
    else if (c == '"') q = true;
    else if (c == ',') { out.push_back(cur); cur.clear(); }
    else if ((unsigned char)c != 13) cur += c;
  }
  out.push_back(cur); return out;
}
static Table readCSV(const fs::path& p) {
  ifstream f(p); if (!f) throw runtime_error("cannot open " + p.string());
  Table t; string line; bool first = true;
  while (getline(f, line)) { if (line.empty()) continue; auto v = splitLine(line); if (first) { t.head = v; first = false; } else t.rows.push_back(v); }
  return t;
}
static int col(const Table& t, const string& name) { for (size_t i = 0; i < t.head.size(); ++i) if (t.head[i] == name) return (int)i; throw runtime_error("missing column " + name); }

static inline int widthOf(int v) { return v == 0 ? 0 : v < 4 ? 2 : v < 8 ? 3 : v < 16 ? 4 : v < 32 ? 5 : v < 64 ? 6 : v < 128 ? 7 : 8; }
static inline int zig(int d) { return d >= 0 ? 2 * d : -2 * d - 1; }

struct HStat { unsigned long long blocks = 0, fixedWins = 0, riceWins = 0; unsigned long long widthWins[9] = {}, kWin[7] = {}; unsigned long long riceBeatsWAny = 0; long long riceBits = 0, fixedBits = 0; };

// Scan one planar component. Payload bit totals for base,noTags,W16,H16,W8,H8,full.
static void scanPlane(const uint8_t* p, int w, int h, long long z[7], HStat* hs) {
  for (int y = 0; y < h; ++y) {
    int prev = 0;
    for (int x = 0; x < w; x += 16) {
      int len = min(16, w - x);
      int u[16] = {};
      for (int j = 0; j < len; ++j) {
        int val = p[(size_t)y * w + x + j];
        int d = (int8_t)(val - prev); prev = val;
        u[j] = zig(d);
      }
      // 8-sample sub-blocks, used by W8 and H8; remainder of a partial chunk is raw.
      for (int j = 0; j + 8 <= len; j += 8) {
        int m = 0; long long s[7] = {};
        for (int k = 0; k < 8; ++k) { int v = u[j + k]; m |= v; for (int q = 0; q < 7; ++q) s[q] += (v >> q); }
        int ww = widthOf(m);
        z[4] += 3 + 8LL * ww;
        long long best = 8LL * ww; for (int k = 0; k < 7; ++k) best = min(best, 8LL * (1 + k) + s[k]);
        z[5] += 4 + best;
      }
      int rem = len % 8; z[4] += 8LL * rem; z[5] += 8LL * rem;
      if (len < 16) {
        z[0] += 8LL * len; z[1] += 8LL * len; z[2] += 8LL * len; z[3] += 8LL * len; z[6] += 8LL * len;
        continue;
      }
      int m = 0; long long s[7] = {};
      for (int j = 0; j < 16; ++j) { int v = u[j]; m |= v; for (int q = 0; q < 7; ++q) s[q] += (v >> q); }
      int ww = widthOf(m);
      int old = ww == 3 ? 4 : (ww > 5 ? 8 : ww);
      z[0] += 8 + 16LL * old;
      z[1] += 16LL * old;
      z[2] += 3 + 16LL * ww;
      long long fixed = 16LL * ww;
      long long best = fixed; int bestKind = 0;
      for (int k = 0; k < 7; ++k) { long long c = 16LL * (1 + k) + s[k]; if (c < best) { best = c; bestKind = k + 1; } }
      z[3] += 4 + best;
      z[6] += 8 + 16LL * (ww == 7 ? 8 : ww);
      if (hs) {
        hs->blocks++; hs->fixedBits += fixed; hs->riceBits += 0;
        if (bestKind == 0) { hs->fixedWins++; hs->widthWins[ww]++; }
        else { hs->riceWins++; hs->kWin[bestKind - 1]++; }
        for (int k = 0; k < 7; ++k) if (16LL * (1 + k) + s[k] < fixed) { hs->riceBeatsWAny++; break; }
      }
    }
  }
}

struct Planes { vector<uint8_t> p[3]; int w[3], h[3]; string layout; };
static Planes makePlanes(const vector<uint8_t>& raw, int w, int h, const string& layout, bool green) {
  Planes P; P.layout = layout;
  int cw = (w + 1) / 2, ch = (h + 1) / 2; size_t pix = (size_t)w * h;
  if (layout == "rgb24") {
    if (raw.size() != pix * 3) throw runtime_error("rgb24 length");
    for (int c = 0; c < 3; ++c) { P.p[c].resize(pix); P.w[c] = w; P.h[c] = h; }
    if (green) {
      for (size_t i = 0; i < pix; ++i) { int R = raw[3*i], G = raw[3*i+1], B = raw[3*i+2]; P.p[0][i] = (uint8_t)(R - G); P.p[1][i] = (uint8_t)G; P.p[2][i] = (uint8_t)(B - G); }
    } else {
      for (size_t i = 0; i < pix; ++i) { P.p[0][i] = raw[3*i]; P.p[1][i] = raw[3*i+1]; P.p[2][i] = raw[3*i+2]; }
    }
  } else {
    size_t cs = (size_t)cw * ch;
    if (raw.size() != pix + 2 * cs) throw runtime_error(layout + " length");
    P.p[0].assign(raw.begin(), raw.begin() + pix); P.w[0] = w; P.h[0] = h;
    P.p[1].resize(cs); P.p[2].resize(cs); P.w[1] = P.w[2] = cw; P.h[1] = P.h[2] = ch;
    if (layout == "i420") { memcpy(P.p[1].data(), raw.data() + pix, cs); memcpy(P.p[2].data(), raw.data() + pix + cs, cs); }
    else if (layout == "nv12") { for (size_t i = 0; i < cs; ++i) { P.p[1][i] = raw[pix + 2*i]; P.p[2][i] = raw[pix + 2*i + 1]; } }
    else throw runtime_error("layout " + layout);
  }
  return P;
}

// GH16 zero-run scan in the order fixed by review-rate6/runs.ps1.
struct RunStat { long long zeros = 0, savedBits = 0, runs4 = 0, blocksInRuns = 0, maxRun = 0, capped259 = 0; long long hist[260] = {}; };
static void scanRuns(const Planes& P, RunStat& rs) {
  int run = 0;
  auto flush = [&]() { if (run >= 4) { rs.savedBits += 4LL * run - 12; rs.runs4++; rs.blocksInRuns += run; rs.maxRun = max<long long>(rs.maxRun, run); rs.hist[run]++; if (run == 259) rs.capped259++; } run = 0; };
  auto chunk = [&](int c, int row, int x) {
    int w = P.w[c];
    if (x >= w) return;
    int len = min(16, w - x);
    if (len < 16) { flush(); return; }
    const uint8_t* rowp = P.p[c].data() + (size_t)row * w;
    int prev = x == 0 ? 0 : rowp[x - 1];
    bool zero = true;
    for (int i = 0; i < 16; ++i) if (rowp[x + i] != prev) { zero = false; break; }
    if (zero) { rs.zeros++; if (++run == 259) flush(); }
    else flush();
  };
  if (P.layout == "rgb24") {
    int w = P.w[0], h = P.h[0];
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; x += 16) for (int c = 0; c < 3; ++c) chunk(c, y, x);
      flush();
    }
  } else {
    int w = P.w[0], h = P.h[0];
    for (int y = 0; y < h; y += 2) {
      for (int x = 0; x < w; x += 32) {
        for (int r = y; r < min(y + 2, h); ++r) { chunk(0, r, x); chunk(0, r, x + 16); }
        chunk(1, y / 2, x / 2); chunk(2, y / 2, x / 2);
      }
      flush();
    }
  }
}

struct Stream { string item, cat, bucket, layout; int w = 0, h = 0; long long pixels = 0, ref = 0, altbpp = 0; vector<uint8_t> raw; long long bits[7] = {}; long long gbits[7] = {}; HStat hs, ghs; RunStat rs; bool greenAffects = false; };

int main(int argc, char** argv) {
  if (argc < 5) { fprintf(stderr, "usage: estimator <all_streams.csv> <refs.csv> <raw-root> <out-dir>\n"); return 2; }
  fs::path streamsPath = argv[1], refsPath = argv[2], rawRoot = argv[3], outDir = argv[4];
  fs::create_directories(outDir);
  auto A = readCSV(streamsPath); auto R = readCSV(refsPath);
  unordered_map<string, long long> refs;
  for (auto& r : R.rows) refs[r[col(R, "item")] + "\x1f" + r[col(R, "layout")]] = stoll(r[col(R, "ref")]);
  unordered_map<string, fs::path> rawByStem;
  for (auto& e : fs::recursive_directory_iterator(rawRoot)) if (e.is_regular_file() && e.path().extension() == ".raw") rawByStem[e.path().stem().string()] = e.path();
  vector<Stream> S; S.reserve(A.rows.size());
  for (auto& r : A.rows) {
    Stream s; s.item = r[col(A,"item")]; s.cat = r[col(A,"category")]; s.bucket = r[col(A,"bucket")]; s.layout = r[col(A,"layout")];
    s.w = stoi(r[col(A,"width")]); s.h = stoi(r[col(A,"height")]); s.pixels = stoll(r[col(A,"pixels")]);
    string rk = s.item + "\x1f" + s.layout;
    if (!refs.count(rk)) throw runtime_error("no ref for " + rk); s.ref = refs[rk];
    string stem = (s.item.rfind("auto_", 0) == 0 ? s.item.substr(5) : s.item) + "_" + s.layout;
    if (!rawByStem.count(stem)) throw runtime_error("no raw for " + stem);
    { ifstream f(rawByStem[stem], ios::binary); f.seekg(0, ios::end); s.raw.resize((size_t)f.tellg()); f.seekg(0); f.read((char*)s.raw.data(), s.raw.size()); }
    Planes P = makePlanes(s.raw, s.w, s.h, s.layout, false);
    for (int c = 0; c < 3; ++c) scanPlane(P.p[c].data(), P.w[c], P.h[c], s.bits, nullptr);
    if (s.layout == "rgb24") { Planes G = makePlanes(s.raw, s.w, s.h, s.layout, true); s.greenAffects = true; for (int c = 0; c < 3; ++c) scanPlane(G.p[c].data(), G.w[c], G.h[c], s.gbits, nullptr); scanRuns(G, s.rs); }
    else { for (int i = 0; i < 7; ++i) s.gbits[i] = s.bits[i]; scanRuns(P, s.rs); }
    S.push_back(move(s));
  }
  // Second pass: H16 mode-selection statistics (no effect on bit totals).
  for (auto& s : S) { long long dummy[7] = {}; s.hs = HStat(); s.ghs = HStat(); Planes P = makePlanes(s.raw, s.w, s.h, s.layout, false); for (int c = 0; c < 3; ++c) scanPlane(P.p[c].data(), P.w[c], P.h[c], dummy, &s.hs); if (s.layout == "rgb24") { Planes G = makePlanes(s.raw, s.w, s.h, s.layout, true); for (int c = 0; c < 3; ++c) scanPlane(G.p[c].data(), G.w[c], G.h[c], dummy, &s.ghs); } else s.ghs = s.hs; }
  auto b = [](long long bits) { return 32 + (bits + 7) / 8; };
  const char* names[7] = {"base","noTags","W16","H16","W8","H8","full"};
  // sizes_independent.csv
  {
    ofstream o(outDir / "sizes_independent.csv");
    o << "item,category,bucket,layout,pixels,width,height,ref,base,noTags,full,W16,H16,W8,H8,GW16,GH16,GW8,GH8,GH16_payload_bits,GH16run_bits,GH16run_bytes,R_approx,delta_vs_approx,winner_W8,winner_GW8,winner_GH16,winner_GH16run\n";
    for (auto& s : S) {
      long long runBits = s.gbits[3] - s.rs.savedBits; long long runBytes = b(runBits);
      long long B = b(s.gbits[3]); long long savedNibbles = s.rs.savedBits / 4; long long approx = B - (long long)floor((double)savedNibbles / 2.0);
      o << s.item << ',' << s.cat << ',' << s.bucket << ',' << s.layout << ',' << s.pixels << ',' << s.w << ',' << s.h << ',' << s.ref << ',';
      o << b(s.bits[0]) << ',' << b(s.bits[1]) << ',' << b(s.bits[6]) << ',' << b(s.bits[2]) << ',' << b(s.bits[3]) << ',' << b(s.bits[4]) << ',' << b(s.bits[5]) << ',' << b(s.gbits[2]) << ',' << b(s.gbits[3]) << ',' << b(s.gbits[4]) << ',' << b(s.gbits[5]) << ',';
      o << s.gbits[3] << ',' << runBits << ',' << runBytes << ',' << approx << ',' << (approx - runBytes) << ',';
      o << (b(s.bits[4]) < s.ref) << ',' << (b(s.gbits[4]) < s.ref) << ',' << (b(s.gbits[3]) < s.ref) << ',' << (runBytes < s.ref) << '\n';
    }
  }
  // runs_independent.csv
  {
    ofstream o(outDir / "runs_independent.csv");
    o << "key,item,category,bucket,layout,zeros,zero_blocks_in_runs4_259,runs4,max_run,capped_259,saved_bits,saved_nibbles,saved_bytes_floor,gh16_payload_bits,gh16_bytes,gh16run_payload_bits,gh16run_bytes,delta_bytes\n";
    for (auto& s : S) {
      long long runBits = s.gbits[3] - s.rs.savedBits; long long rb = b(runBits), gb = b(s.gbits[3]);
      string key = (s.item.rfind("auto_", 0) == 0 ? s.item.substr(5) : s.item) + "_" + s.layout;
      o << key << ',' << s.item << ',' << s.cat << ',' << s.bucket << ',' << s.layout << ',' << s.rs.zeros << ',' << s.rs.blocksInRuns << ',' << s.rs.runs4 << ',' << s.rs.maxRun << ',' << s.rs.capped259 << ',' << s.rs.savedBits << ',' << (s.rs.savedBits / 4) << ',' << (s.rs.savedBits / 8) << ',' << s.gbits[3] << ',' << gb << ',' << runBits << ',' << rb << ',' << (gb - rb) << '\n';
    }
  }
  // run distribution
  {
    long long hist[260] = {}; for (auto& s : S) for (int i = 4; i < 260; ++i) hist[i] += s.rs.hist[i];
    ofstream o(outDir / "run_length_histogram.csv"); o << "run_blocks,occurrences\n"; for (int i = 4; i < 260; ++i) if (hist[i]) o << i << ',' << hist[i] << '\n';
  }
  // mode stats
  {
    ofstream o(outDir / "h16_mode_totals.csv");
    o << "item,layout,blocks,fixed_wins,rice_wins,width0,width1,width2,width3,width4,width5,width6,width7,width8,k0,k1,k2,k3,k4,k5,k6,rice_beats_fixed_count\n";
    for (auto& s : S) { auto& H = s.ghs; o << s.item << ',' << s.layout << ',' << H.blocks << ',' << H.fixedWins << ',' << H.riceWins; for (int q = 0; q < 9; ++q) o << ',' << H.widthWins[q]; for (int k = 0; k < 7; ++k) o << ',' << H.kWin[k]; o << ',' << H.riceBeatsWAny << '\n'; }
  }
  // comparison with review-rate6
  {
    fs::path reviewDir = argc >= 6 ? fs::path(argv[5]) : fs::path("bin/qoi-next-research/review-rate6");
    auto RS = readCSV(reviewDir / "sizes.csv");
    unordered_map<string, vector<string>> rmap; for (auto& r : RS.rows) rmap[r[col(RS,"item")] + "\x1f" + r[col(RS,"layout")]] = r;
    vector<string> cols = {"pixels","ref","base","noTags","full","W16","H16","W8","H8","GW16","GH16","GW8","GH8"};
    unordered_map<string, int> ci; for (auto& c : cols) ci[c] = col(RS, c);
    ofstream o(outDir / "compare_review_sizes.csv"); o << "item,layout,column,independent,review,diff\n";
    int mismatches = 0, rowsCompared = 0;
    for (auto& s : S) {
      string k = s.item + "\x1f" + s.layout; if (!rmap.count(k)) { mismatches++; continue; } auto& r = rmap[k];
      map<string,long long> mine; mine["pixels"] = s.pixels; mine["ref"] = s.ref;
      mine["base"] = b(s.bits[0]); mine["noTags"] = b(s.bits[1]); mine["full"] = b(s.bits[6]); mine["W16"] = b(s.bits[2]); mine["H16"] = b(s.bits[3]); mine["W8"] = b(s.bits[4]); mine["H8"] = b(s.bits[5]); mine["GW16"] = b(s.gbits[2]); mine["GH16"] = b(s.gbits[3]); mine["GW8"] = b(s.gbits[4]); mine["GH8"] = b(s.gbits[5]);
      for (auto& c : cols) { long long rv = stoll(r[ci[c]]); long long mv = mine[c]; if (rv != mv) { mismatches++; o << s.item << ',' << s.layout << ',' << c << ',' << mv << ',' << rv << ',' << (mv - rv) << '\n'; } }
      rowsCompared++;
    }
    ofstream j(outDir / "compare_review_sizes.json"); j << "{\"rows_compared\": " << rowsCompared << ", \"mismatches\": " << mismatches << "}\n";
    cerr << "compare sizes rows=" << rowsCompared << " mismatches=" << mismatches << "\n";
    // compare run-sizes.csv: item,layout,ref,GH16,zero_blocks,R,strictly_smaller
    auto RR = readCSV(reviewDir / "run-sizes.csv");
    unordered_map<string, vector<string>> rrm; for (auto& r : RR.rows) rrm[r[col(RR,"item")] + "\x1f" + r[col(RR,"layout")]] = r;
    ofstream ro(outDir / "compare_review_runs.csv"); ro << "item,layout,zeros_indep,zero_blocks_review,saved_nibbles,approx_recomputed,R_review,R_exact,approx_minus_exact,zeros_match,fields_match,strict_review,strict_exact\n";
    int runRows = 0, runMismatch = 0, strictDiff = 0; map<int,int> diffHist;
    for (auto& s : S) {
      string k = s.item + "\x1f" + s.layout;
      if (!rrm.count(k)) { runMismatch++; continue; }
      auto& r = rrm[k];
      long long savedNib = s.rs.savedBits / 4;
      long long exact = b(s.gbits[3] - s.rs.savedBits);
      long long approxRecomp = b(s.gbits[3]) - savedNib / 2;
      long long revZeros = stoll(r[col(RR,"zero_blocks")]);
      long long revR = stoll(r[col(RR,"R")]);
      long long revGH16 = stoll(r[col(RR,"GH16")]);
      long long revRef = stoll(r[col(RR,"ref")]);
      bool strictRev = r[col(RR,"strictly_smaller")] == "true";
      bool zm = revZeros == s.rs.zeros;
      bool sm = revR == approxRecomp && revGH16 == b(s.gbits[3]) && revRef == s.ref;
      bool sm2 = strictRev == (exact < s.ref);
      if (!zm || !sm || !sm2) runMismatch++;
      if (strictRev != (exact < s.ref)) strictDiff++;
      diffHist[(int)(revR - exact)]++; runRows++;
      ro << s.item << ',' << s.layout << ',' << s.rs.zeros << ',' << revZeros << ',' << savedNib << ',' << approxRecomp << ',' << revR << ',' << exact << ',' << (revR - exact) << ',' << zm << ',' << sm << ',' << strictRev << ',' << (exact < s.ref) << '\n';
    }
    ofstream rj(outDir / "compare_review_runs.json"); rj << "{\"rows_compared\": " << runRows << ", \"mismatches\": " << runMismatch << ", \"strict_diff\": " << strictDiff << ", \"approx_minus_exact_hist\": {"; bool first = true; for (auto& kv : diffHist) { if (!first) rj << ", "; first = false; rj << "\"" << kv.first << "\": " << kv.second; } rj << "}}\n";
    cerr << "compare runs rows=" << runRows << " mismatches=" << runMismatch << "\n";
  }
  return 0;
}
