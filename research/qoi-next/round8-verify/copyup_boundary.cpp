// COPY_UP 49152 B 行预算边界：w*3==49152 应允许，49155 应禁用。
#include "qn_rgb8.hpp"
#include <cstdio>
#include <fstream>
#include <vector>
#include <string>
using namespace std;
int main(int argc, char** argv) {
    if (argc != 4) { fprintf(stderr, "usage: %s raw outstream w\n", argv[0]); return 2; }
    ifstream f(argv[1], ios::binary); f.seekg(0, ios::end); long long n = f.tellg(); f.seekg(0, ios::beg);
    vector<uint8_t> raw((size_t)n); f.read((char*)raw.data(), n);
    int w = atoi(argv[3]); int h = 2;
    if ((long long)raw.size() != (long long)w * h * 3) { fprintf(stderr, "size mismatch\n"); return 2; }
    vector<uint8_t> out; out.reserve(raw.size()/4 + 4096);
    struct C { vector<uint8_t>* o; } c{&out};
    auto cb = [](void* p, const uint8_t* d, size_t len) -> bool { ((C*)p)->o->insert(((C*)p)->o->end(), d, d + len); return true; };
    qnrgb8::Encoder enc; qnrgb8::Sink sink{&c, cb};
    auto st = enc.begin(sink, (uint32_t)w, (uint32_t)h); if (st != qnrgb8::OK) { fprintf(stderr, "begin %s\n", qnrgb8::status_name(st)); return 2; }
    size_t rb = (size_t)w * 3;
    for (int y = 0; y < h && st == qnrgb8::OK; ++y) st = enc.push_row(raw.data() + (size_t)y * rb, rb);
    if (st == qnrgb8::OK) st = enc.finish();
    if (st != qnrgb8::OK) { fprintf(stderr, "encode %s\n", qnrgb8::status_name(st)); return 2; }
    vector<uint8_t> dec(raw.size(), 0); size_t rl = 0;
    auto ds = qnrgb8::decode(out.data(), out.size(), dec.data(), dec.size(), &rl, nullptr);
    bool rt = ds == qnrgb8::OK && rl == raw.size() && dec == raw;
    auto& s = enc.stats();
    ofstream of(argv[2], ios::binary); of.write((const char*)out.data(), out.size());
    printf("w=%d row_bytes=%zu total=%zu payload_bits=%llu groups=%llu copy_up_groups=%llu roundtrip=%d\n", w, rb, out.size(), (unsigned long long)enc.payload_bits(), (unsigned long long)s.groups, (unsigned long long)s.copy_up_groups, (int)rt);
    return rt ? 0 : 1;
}
