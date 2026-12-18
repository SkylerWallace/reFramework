#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace settings::mcm::packages {
// IoStore v2 and single-part v3. Only export bundles identify packages.
// Read the index without opening UCAS data or requiring a decompressor.
template<class Visitor>
bool Exports(const std::filesystem::path& toc, size_t& budget, Visitor visit) {
    std::ifstream input(toc, std::ios::binary);
    std::array<unsigned char,144> h{};
    if (!input.read(reinterpret_cast<char*>(h.data()), h.size()) ||
        std::memcmp(h.data(), "-==--==--==--==-", 16)) return false;
    auto word = [&](size_t offset) {
        uint32_t n{};
        std::memcpy(&n, h.data()+offset, sizeof(n));
        return n;
    };
    const size_t count = word(24);
    std::error_code error;
    if ((h[16] != 2 && !(h[16] == 3 && word(52) == 1)) || word(20) != h.size() ||
        word(32) != 12 || (h[80] & ~9) || !count || count > budget ||
        std::filesystem::file_size(toc,error) < h.size() + 22 * count || error) return false;
    budget -= count;
    std::vector<unsigned char> chunks(12 * count);
    if (!input.read(reinterpret_cast<char*>(chunks.data()), chunks.size())) return false;
    for (size_t off=0; off<chunks.size(); off+=12) {
        if (chunks[off+11]!=2) continue;
        uint64_t id{};
        std::memcpy(&id,chunks.data()+off,sizeof id);
        if (id && !visit(id)) return false;
    }
    return true;
}
}
