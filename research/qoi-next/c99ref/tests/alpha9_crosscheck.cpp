// alpha9_crosscheck.cpp - test bridge: QNA9 RGBA32 / YUVA420P encode+decode via
// alpha9's C++ headers (read-only include) for C99 cross-checks.
#include "../../alpha9/alpha9_buffers.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using namespace qna9;
static bool readf(const char* p, std::vector<uint8_t>& v) {
  FILE* f = fopen(p, "rb"); if (!f) return false;
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  if (n < 0) { fclose(f); return false; }
  v.resize((size_t)n); bool ok = !n || fread(v.data(), 1, v.size(), f) == v.size();
  fclose(f); return ok;
}
static bool writef(const char* p, const std::vector<uint8_t>& v) {
  FILE* f = fopen(p, "wb"); if (!f) return false;
  bool ok = v.empty() || fwrite(v.data(), 1, v.size(), f) == v.size();
  return fclose(f) == 0 && ok;
}
int main(int argc, char** argv) {
  if (argc == 7 && !strcmp(argv[1], "encode")) {
    uint32_t w = (uint32_t)strtoul(argv[3], 0, 10), h = (uint32_t)strtoul(argv[4], 0, 10);
    std::vector<uint8_t> raw, out; if (!readf(argv[5], raw)) return 2;
    Status st = !strcmp(argv[2], "rgba") ? encode_rgba9_buffer(raw.data(), raw.size(), w, h, out)
                                         : encode_yuva9_buffer(raw.data(), raw.size(), w, h, out);
    if (st != OK) { fprintf(stderr, "encode status %s\n", status_name(st)); return 1; }
    if (!writef(argv[6], out)) return 2;
    printf("alpha9 encode %s %ux%u bytes=%zu\n", argv[2], w, h, out.size());
    return 0;
  }
  if (argc == 4 && !strcmp(argv[1], "decode")) {
    std::vector<uint8_t> in, raw; if (!readf(argv[2], in)) return 2;
    uint32_t w = 0, h = 0;
    Status st = in.size() > 6 && in[5] == 0 ? decode_rgba9_alloc(in.data(), in.size(), raw, &w, &h)
                                            : decode_yuva9_alloc(in.data(), in.size(), raw, &w, &h);
    if (st != OK) { fprintf(stderr, "decode status %s\n", status_name(st)); return 1; }
    if (!writef(argv[3], raw)) return 2;
    printf("alpha9 decode rgba=%d %ux%u raw=%zu\n", in[5] == 0, w, h, raw.size());
    return 0;
  }
  fprintf(stderr, "usage: alpha9_crosscheck encode rgba|yuva w h raw out | decode stream out\n");
  return 2;
}
