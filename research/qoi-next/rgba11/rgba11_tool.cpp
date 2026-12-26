// rgba11_tool.cpp - CLI and batch encoder/decoder for QNC2 RGBA11 profiles.
// Build: g++ -std=c++17 -O2 -I research/qoi-next/rgba11 rgba11_tool.cpp -o .../rgba11_tool
#include "qn_rgba11.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <filesystem>

using namespace qnc2rgba11;

static bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    const std::streamoff n = f.tellg();
    if (n < 0) return false;
    f.seekg(0, std::ios::beg);
    out.resize((size_t)n);
    if (n > 0) f.read((char*)out.data(), n);
    return f.good() || f.eof();
}
static bool write_file(const std::string& path, const uint8_t* data, size_t n) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    if (n > 0) f.write((const char*)data, (std::streamsize)n);
    return f.good();
}
static bool write_file(const std::string& path, const std::vector<uint8_t>& v) {
    return write_file(path, v.empty() ? nullptr : v.data(), v.size());
}

static void emit_stats(std::ostream& o, const Stats& s) {
    o << "{\"header_bytes\":" << s.header_bytes
      << ",\"payload_bits\":" << s.payload_bits
      << ",\"payload_bytes\":" << s.payload_bytes
      << ",\"pad_bits\":" << s.pad_bits
      << ",\"total_bytes\":" << s.total_bytes
      << ",\"groups\":" << s.groups
      << ",\"gw8_groups\":" << s.gw8_groups
      << ",\"run_groups\":" << s.run_groups
      << ",\"mask_groups\":" << s.mask_groups
      << ",\"copy_up_groups\":" << s.copy_up_groups
      << ",\"flat_groups\":" << s.flat_groups
      << ",\"run_codes\":" << s.run_codes
      << ",\"changed_pixels\":" << s.changed_pixels
      << ",\"raw_tail_pixels\":" << s.raw_tail_pixels
      << ",\"qoi_index\":" << s.qoi_index
      << ",\"qoi_index2\":" << s.qoi_index2
      << ",\"qoi_diff\":" << s.qoi_diff
      << ",\"qoi_luma\":" << s.qoi_luma
      << ",\"qoi_rgb\":" << s.qoi_rgb
      << ",\"qoi_rgba\":" << s.qoi_rgba
      << ",\"qoi_ref17\":" << s.qoi_ref17
      << ",\"gw8_bits\":" << s.gw8_bits
      << ",\"run_bits\":" << s.run_bits
      << ",\"mask_bits\":" << s.mask_bits
      << ",\"copy_up_bits\":" << s.copy_up_bits
      << ",\"tail_bits\":" << s.tail_bits << "}";
}
static bool profile_from_name(const std::string& s, Profile& out) {
    if (s == "base" || s == "0x04" || s == "rgba10") { out = PROFILE_BASELINE; return true; }
    if (s == "b6" || s == "0x1C" || s == "0x1c") { out = PROFILE_B6; return true; }
    if (s == "b8" || s == "0x24") { out = PROFILE_B8; return true; }
    if (s == "b10" || s == "0x2C" || s == "0x2c") { out = PROFILE_B10; return true; }
    return false;
}

static int cmd_encode(int argc, char** argv) {
    std::string profile, rawpath, outpath;
    uint32_t w = 0, h = 0;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--profile" && i + 1 < argc) profile = argv[++i];
        else if (a == "--raw" && i + 1 < argc) rawpath = argv[++i];
        else if (a == "--out" && i + 1 < argc) outpath = argv[++i];
        else if (a == "--width" && i + 1 < argc) w = (uint32_t)std::strtoul(argv[++i], nullptr, 10);
        else if (a == "--height" && i + 1 < argc) h = (uint32_t)std::strtoul(argv[++i], nullptr, 10);
        else { std::cerr << "unknown argument: " << a << "\n"; return 2; }
    }
    Profile p;
    bool allow_ref17 = true;
    if (profile == "no17b8") { p = PROFILE_B8; allow_ref17 = false; }
    else if (!profile_from_name(profile, p)) { std::cerr << "bad --profile\n"; return 2; }
    std::vector<uint8_t> raw;
    if (!read_file(rawpath, raw)) { std::cerr << "cannot read raw\n"; return 3; }
    std::vector<uint8_t> stream;
    Stats es;
    const Status s = encode_rgba11_ex(raw.data(), raw.size(), w, h, p, allow_ref17, stream, &es);
    if (s != OK) { std::cerr << "encode failed: " << status_name(s) << "\n"; return 1; }
    if (!write_file(outpath, stream)) { std::cerr << "cannot write stream\n"; return 3; }
    std::cout << "{\"ok\":true,\"profile\":\"" << profile << "\""
              << ",\"stream_bytes\":" << stream.size() << ",\"stats\":";
    emit_stats(std::cout, es);
    std::cout << "}\n";
    return 0;
}

static int cmd_decode(int argc, char** argv) {
    std::string inpath, outpath, expect = "auto";
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--in" && i + 1 < argc) inpath = argv[++i];
        else if (a == "--out" && i + 1 < argc) outpath = argv[++i];
        else if (a == "--expect" && i + 1 < argc) expect = argv[++i];
        else { std::cerr << "unknown argument: " << a << "\n"; return 2; }
    }
    Profile ep = PROFILE_AUTO;
    if (expect != "auto" && !profile_from_name(expect, ep)) { std::cerr << "bad --expect\n"; return 2; }
    std::vector<uint8_t> stream;
    if (!read_file(inpath, stream)) { std::cerr << "cannot read stream\n"; return 3; }
    std::vector<uint8_t> raw;
    Stats ds;
    uint32_t w = 0, h = 0;
    const Status s = decode_rgba11_alloc(stream.data(), stream.size(), raw, &w, &h, ep, &ds);
    if (s != OK) {
        std::cout << "{\"ok\":false,\"status\":\"" << status_name(s) << "\"}\n";
        std::cerr << "decode failed: " << status_name(s) << "\n";
        return 1;
    }
    if (!write_file(outpath, raw)) { std::cerr << "cannot write raw\n"; return 3; }
    std::cout << "{\"ok\":true,\"width\":" << w << ",\"height\":" << h
              << ",\"raw_bytes\":" << raw.size() << ",\"stats\":";
    emit_stats(std::cout, ds);
    std::cout << "}\n";
    return 0;
}

static int cmd_batch(int argc, char** argv) {
    std::string id, rawpath, outroot, profiles = "base,b6,b8,b10";
    bool no17b8 = false;
    uint32_t w = 0, h = 0;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--id" && i + 1 < argc) id = argv[++i];
        else if (a == "--raw" && i + 1 < argc) rawpath = argv[++i];
        else if (a == "--out-root" && i + 1 < argc) outroot = argv[++i];
        else if (a == "--profiles" && i + 1 < argc) profiles = argv[++i];
        else if (a == "--no17b8") no17b8 = true;
        else if (a == "--width" && i + 1 < argc) w = (uint32_t)std::strtoul(argv[++i], nullptr, 10);
        else if (a == "--height" && i + 1 < argc) h = (uint32_t)std::strtoul(argv[++i], nullptr, 10);
        else { std::cerr << "unknown argument: " << a << "\n"; return 2; }
    }
    if (id.empty() || rawpath.empty() || outroot.empty() || w == 0 || h == 0) {
        std::cerr << "batch needs --id --raw --width --height --out-root\n"; return 2;
    }
    std::vector<uint8_t> raw;
    if (!read_file(rawpath, raw)) { std::cerr << "cannot read raw\n"; return 3; }
    std::filesystem::create_directories(outroot);
    std::vector<std::string> names;
    { size_t pos = 0; while (pos <= profiles.size()) { size_t q = profiles.find(',', pos); if (q == std::string::npos) q = profiles.size(); if (q > pos) names.push_back(profiles.substr(pos, q - pos)); pos = q + 1; } }
    if (no17b8) names.push_back("no17b8");
    for (const std::string& name : names) {
        Profile p;
        bool allow_ref17 = true;
        if (name == "no17b8") { p = PROFILE_B8; allow_ref17 = false; }
        else if (!profile_from_name(name, p)) { std::cerr << "bad profile in --profiles: " << name << "\n"; return 2; }
        const std::string dir = outroot + "/" + (name == "no17b8" ? std::string("ablation_no17_b8") : name);
        std::filesystem::create_directories(dir);
        const std::string path = dir + "/" + id + ".qnc2";
        std::vector<uint8_t> stream;
        Stats es;
        const Status se = encode_rgba11_ex(raw.data(), raw.size(), w, h, p, allow_ref17, stream, &es);
        if (se != OK) { std::cerr << "encode failed for " << name << ": " << status_name(se) << "\n"; return 1; }
        if (!write_file(path, stream)) { std::cerr << "cannot write " << path << "\n"; return 3; }
        std::vector<uint8_t> dec, decauto;
        Stats ds, dsauto;
        const Status sd = decode_rgba11_alloc(stream.data(), stream.size(), dec, nullptr, nullptr, p, &ds);
        if (sd != OK) { std::cerr << "decode failed for " << id << " " << name << ": " << status_name(sd) << "\n"; return 1; }
        const Status sa = decode_rgba11_alloc(stream.data(), stream.size(), decauto, nullptr, nullptr, PROFILE_AUTO, &dsauto);
        const bool rt = (dec == raw);
        const bool rta = (sa == OK && decauto == raw);
        const bool me = stats_modes_equal(es, ds) && stats_modes_equal(es, dsauto);
        const bool le = (es.header_bytes == ds.header_bytes && es.payload_bits == ds.payload_bits &&
                         es.payload_bytes == ds.payload_bytes && es.pad_bits == ds.pad_bits &&
                         es.total_bytes == ds.total_bytes && es.total_bytes == stream.size());
        std::cout << "{\"id\":\"" << id << "\",\"profile\":\"" << name << "\",\"flags\":"
                  << (int)flags_for_profile(p) << ",\"b\":" << index_bits_for_profile(p)
                  << ",\"width\":" << w << ",\"height\":" << h
                  << ",\"raw_bytes\":" << raw.size() << ",\"stream_bytes\":" << stream.size()
                  << ",\"roundtrip\":" << (rt ? "true" : "false")
                  << ",\"roundtrip_auto\":" << (rta ? "true" : "false")
                  << ",\"modes_equal\":" << (me ? "true" : "false")
                  << ",\"layout_equal\":" << (le ? "true" : "false")
                  << ",\"enc\":";
        emit_stats(std::cout, es);
        std::cout << ",\"dec\":";
        emit_stats(std::cout, ds);
        std::cout << "}\n";
        if (!rt || !rta || !me || !le) { std::cerr << "batch verification failed for " << id << " " << name << "\n"; return 1; }
    }
    return 0;
}

static void usage() {
    std::cerr << "usage: rgba11_tool encode --profile base|b6|b8|b10|no17b8 --raw F --width W --height H --out F\n"
              << "       rgba11_tool decode --in F --out F [--expect auto|base|b6|b8|b10]\n"
              << "       rgba11_tool batch --id ID --raw F --width W --height H --out-root DIR [--profiles base,b6,b8,b10] [--no17b8]\n";
}

int main(int argc, char** argv) {
    if (argc < 2) { usage(); return 2; }
    const std::string cmd = argv[1];
    if (cmd == "encode") return cmd_encode(argc, argv);
    if (cmd == "decode") return cmd_decode(argc, argv);
    if (cmd == "batch") return cmd_batch(argc, argv);
    usage();
    return 2;
}
