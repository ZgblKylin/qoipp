// 用被测 yuv8 编码器 API 从 raw 生成实际码流文件到 ignored bin（仅驱动，不含验证逻辑）。
#include "yuv8_codec.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
using namespace std;
struct MemSource : yuv8::RowSource {
    const vector<uint8_t>& raw; size_t pos = 0;
    explicit MemSource(const vector<uint8_t>& r) : raw(r) {}
    void read(uint8_t* dst, size_t len) override { if (pos + len > raw.size()) throw runtime_error("row source overread"); memcpy(dst, raw.data() + pos, len); pos += len; }
};
struct VecSink : yuv8::ByteSink {
    vector<uint8_t> out;
    void write(const uint8_t* data, size_t n) override { out.insert(out.end(), data, data + n); }
};
static vector<uint8_t> readFile(const string& p) { ifstream f(p, ios::binary); if (!f) throw runtime_error("open " + p); f.seekg(0, ios::end); long long n = f.tellg(); f.seekg(0, ios::beg); vector<uint8_t> d((size_t)n); if (n > 0 && !f.read((char*)d.data(), n)) throw runtime_error("read " + p); return d; }
int main(int argc, char** argv) {
    if (argc != 2) { cerr << "usage: gen_yuv8_streams manifest.tsv\n"; return 2; }
    ifstream in(argv[1]); if (!in) { cerr << "manifest open fail\n"; return 2; }
    string line; int n = 0;
    while (getline(in, line)) {
        if (line.empty()) continue;
        vector<string> c; size_t st = 0;
        while (true) { size_t t = line.find('\t', st); if (t == string::npos) { c.push_back(line.substr(st)); break; } c.push_back(line.substr(st, t - st)); st = t + 1; }
        if (c.size() != 5) { cerr << "bad manifest\n"; return 2; }
        uint32_t w = (uint32_t)stoul(c[1]), h = (uint32_t)stoul(c[2]);
        vector<uint8_t> raw = readFile(c[3]);
        MemSource src(raw); VecSink sink;
        yuv8::encodeI420(w, h, src, sink);
        if (src.pos != raw.size()) { cerr << "source not fully read " << c[0] << "\n"; return 2; }
        ofstream o(c[4], ios::binary); if (!o) { cerr << "cannot write " << c[4] << "\n"; return 2; }
        o.write((const char*)sink.out.data(), (streamsize)sink.out.size());
        if (!o) { cerr << "write fail\n"; return 2; }
        ++n;
    }
    cerr << "gen_yuv8_streams: wrote " << n << " streams\n";
    return 0;
}
