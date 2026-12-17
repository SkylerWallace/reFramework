#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace cooked {
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
using Tables = std::map<std::string, Bytes>;
inline void Check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}
inline void Bounds(const Bytes& b, size_t offset, size_t n) {
    Check(offset <= b.size() && n <= b.size()-offset, "Truncated or invalid cooked range");
}
inline uint64_t Get(const Bytes& b, size_t at, size_t width=4, bool big=false) {
    Bounds(b,at,width);
    uint64_t n{};
    for (size_t i=0; i<width; ++i) n |= uint64_t(b[at+i]) << (8*(big ? width-1-i : i));
    return n;
}
inline void Set(Bytes& b, size_t at, uint64_t n, size_t width=4, bool big=false) {
    Bounds(b,at,width);
    for (size_t i=0; i<width; ++i) {
        b[at+(big ? width-1-i : i)]=uint8_t(n);
        n >>= 8;
    }
    Check(!n, "Cooked value overflow");
}
inline Bytes Slice(const Bytes& b, size_t at, size_t length) {
    Bounds(b,at,length);
    return {b.begin()+at,b.begin()+at+length};
}

Bytes ChunkHash(const Bytes& bytes);
struct Conflict : std::runtime_error { using std::runtime_error::runtime_error; };
struct Layer { Bytes baseline, mod; };
Bytes MergeTable(const std::string& name, const Bytes& baseline, const Bytes& primary,
                 const std::vector<Layer>& layers);
struct Source { fs::path baseline, archive; };
std::vector<std::string> MergeArchives(const fs::path& output, const std::vector<Source>& sources);
int Run(int argc, wchar_t** argv);
}
