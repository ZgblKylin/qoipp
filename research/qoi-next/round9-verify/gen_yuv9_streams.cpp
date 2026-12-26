// 用被测 yuv9 编码器 API 生成消融实际码流到 ignored bin（仅驱动；验证由独立实现完成）。
#include "yuv9_codec.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
using namespace std;
using u8 = uint8_t;
struct MemSrc : yuv9::RowSource {
    const vector<u8>& raw; size_t pos = 0;
    explicit MemSrc(const vector<u8>& r) : raw(r) {}
    void read(u8* d, size_t n) override { if (pos + n > raw.size()) throw runtime_error("row source overread"); memcpy(d, raw.data() + pos, n); pos += n; }
};
struct VecSink : yuv9::ByteSink {
    vector<u8> out;
    void write(const u8* d, size_t n) override { out.insert(out.end(), d, d + n); }
};
static vector<u8> readFile(const string& p) { ifstream f(p, ios::binary); if (!f) throw runtime_error("open " + p); f.seekg(0, ios::end); long long n = f.tellg(); f.seekg(0, ios::beg); vector<u8> d((size_t)n); if (n > 0 && !f.read((char*)d.data(), n)) throw runtime_error("read " + p); return d; }
int main(int argc, char** argv) {
    if (argc != 2) { cerr << "usage: gen_yuv9_streams manifest.tsv\n"; return 2; }
    ifstream in(argv[1]); if (!in) { cerr << "manifest open fail\n"; return 2; }
    string line; int n = 0;
    while (getline(in, line)) {
        if (line.empty()) continue;
        vector<string> c; size_t st = 0;
        while (true) { size_t t = line.find('\t', st); if (t == string::npos) { c.push_back(line.substr(st)); break; } c.push_back(line.substr(st, t - st)); st = t + 1; }
        if (c.size() != 6) { cerr << "bad manifest\n"; return 2; }
        int flags = stoi(c[0]); uint32_t w = (uint32_t)stoul(c[2]), h = (uint32_t)stoul(c[3]);
        vector<u8> raw = readFile(c[4]);
        MemSrc src(raw); VecSink sink;
        yuv9::encodeI420(w, h, (u8)flags, src, sink);
        if (src.pos != raw.size()) { cerr << "source not fully read " << c[1] << "\n"; return 2; }
        ofstream o(c[5], ios::binary); if (!o) { cerr << "cannot write " << c[5] << "\n"; return 2; }
        o.write((const char*)sink.out.data(), (streamsize)sink.out.size());
        if (!o) { cerr << "write fail\n"; return 2; }
        ++n;
    }
    cerr << "gen_yuv9_streams: wrote " << n << " streams\n";
    return 0;
}
