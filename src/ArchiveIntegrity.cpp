#include "ArchiveIntegrity.h"
#include "../tools/Cooked.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <mutex>
extern "C" {
#include "../third_party/puff/puff.h"
}

namespace settings::archives {
namespace {
using cooked::Bytes;
using cooked::Get;
namespace fs = std::filesystem;
constexpr size_t blockSize = 65536;
constexpr size_t maxIndex = 16 * 1024 * 1024;
constexpr size_t maxHeader = 8 * 1024 * 1024;

uint32_t Adler32(const uint8_t* data, size_t size) {
    uint32_t a=1, b=0;
    for (size_t i=0; i<size; ++i) {
        a = (a + data[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

bool Inflate(const Bytes& packed, uint8_t* dest, size_t size) {
    // puff handles raw DEFLATE. Check the Zlib wrapper and Adler-32 here.
    if (packed.size() < 8 || (packed[0] & 15) != 8 || packed[0] >> 4 > 7 ||
        (packed[0]*256 + packed[1]) % 31 || (packed[1] & 32)) return false;
    auto in = static_cast<unsigned long>(packed.size()-6);
    auto out = static_cast<unsigned long>(size);
    {
        // puff builds its shared fixed-code tables lazily on first use.
        static std::mutex decoder;
        std::lock_guard lock(decoder);
        if (puff(dest,&out,packed.data()+2,&in) || out != size || in != packed.size()-6)
            return false;
    }
    return Adler32(dest,size) == Get(packed,packed.size()-4,4,true);
}

// Rebirth stores two length-prefixed name buffers, the package IDs,
// and a byte buffer containing at least one store entry per package.
Integrity CheckTables(const Bytes& header, uint64_t container) {
    if (Get(header,0,8) != container) return {Verdict::Block,L"Container ID differs from the index."};
    const auto count = Get(header,8);
    if (count > header.size()/8) return {Verdict::Block,L"Impossible container package count."};
    size_t at = 16;
    bool negative = false;
    auto take = [&](size_t stride, uint64_t& items) {
        if (header.size()-at < 4) return false;
        items = Get(header,at);
        if (items > INT32_MAX) negative = true;
        at += 4;
        if (items > (header.size()-at)/stride) return false;
        at += items*stride;
        return true;
    };
    uint64_t names{}, hashes{}, ids{}, entries{};
    if (!take(1,names) || !take(1,hashes) || !take(8,ids) || ids!=count ||
        !take(1,entries) || entries < count*32) {
        if (negative) return {Verdict::Block,L"Negative container table length."};
        return {Verdict::Warn,L"Unrecognized container table layout."};
    }
    return {};
}

// Only the container header goes through a decoder. Never allocate the
// whole UCAS, load a codec from a mod, or call game code during pre-mount.
Integrity ReadHeader(const Bytes& toc, size_t chunk, size_t length,
                     const fs::path& data, uint64_t dataSize) {
    const auto chunks = Get(toc,24);
    const auto blocks = Get(toc,28);
    const auto codecs = Get(toc,36);
    const size_t table = 144 + chunks*22;
    const size_t names = table + blocks*12;
    const auto offset = Get(toc,144+chunks*12+chunk*10,5,true);
    if (!length || offset+length > blocks*blockSize)
        return {Verdict::Block,L"Invalid container header range."};
    // Even when the table format is unfamiliar, verify every referenced
    // block before allowing the engine to interpret the header.
    const bool inspect = length>=32 && length<=maxHeader && offset%blockSize==0;
    std::ifstream file(data,std::ios::binary);
    if (!file) return {Verdict::Block,L"Cannot open the UCAS file."};
    Bytes header(inspect ? length : 0);
    Integrity result;
    if (!inspect) result = {Verdict::Warn,L"Unsupported header layout"};
    for (auto block=offset/blockSize; block*blockSize<offset+length; ++block) {
        const auto entry = table + 12*block;
        const auto physical = Get(toc,entry,5);
        const auto packed = Get(toc,entry+5,3);
        const auto raw = Get(toc,entry+8,3);
        const auto method = Get(toc,entry+11,1);
        const auto needed = std::min<uint64_t>(blockSize,offset+length-block*blockSize);
        if (!packed || physical+packed > dataSize || raw < needed || raw > blockSize ||
            method > codecs || (!method && packed != raw))
            return {Verdict::Block,L"Invalid or truncated UCAS header block."};
        if (!inspect) continue;
        if (packed > 2*blockSize) {
            result = {Verdict::Warn,L"Unsupported block size"};
            continue;
        }
        if (method) {
            const char* codec = reinterpret_cast<const char*>(toc.data()+names+32*(method-1));
            if (_strnicmp(codec,"Zlib",5)) {
                if (result.verdict==Verdict::Pass)
                    result.reason = L"Block ranges only";
                continue;
            }
        }
        Bytes bytes(packed);
        if (!file.seekg(physical) || !file.read(reinterpret_cast<char*>(bytes.data()),packed))
            return {Verdict::Block,L"Cannot read the UCAS header block."};
        if (method) {
            Bytes output(raw);
            if (!Inflate(bytes,output.data(),output.size())) {
                // A decoder limitation must never hide a later physical range error.
                result = {Verdict::Warn,L"Could not verify the Zlib container header or checksum."};
                continue;
            }
            bytes.swap(output);
        }
        std::copy_n(bytes.begin(),needed,header.begin()+(block*blockSize-offset));
    }
    if (result.reason) return result;
    return CheckTables(header,Get(toc,56,8));
}

Integrity Inspect(const fs::path& pak, bool required) {
    if (!fs::is_regular_file(pak) || !fs::file_size(pak))
        return {Verdict::Block,L"Missing or empty PAK file."};
    const auto tocPath = fs::path(pak).replace_extension(L".utoc");
    const auto data = fs::path(pak).replace_extension(L".ucas");
    if (!fs::exists(tocPath)) {
        if (required || fs::exists(data)) return {Verdict::Block,L"Missing UTOC index."};
        return {}; // Ordinary PAK.
    }
    if (!fs::is_regular_file(tocPath) || !fs::is_regular_file(data))
        return {Verdict::Block,L"Missing IoStore companion file."};
    const auto dataSize = fs::file_size(data);
    if (!dataSize) return {Verdict::Block,L"Empty UCAS file."};
    std::ifstream file(tocPath,std::ios::binary);
    Bytes toc(144);
    if (!file.read(reinterpret_cast<char*>(toc.data()),toc.size()) ||
        std::memcmp(toc.data(),"-==--==--==--==-",16))
        return {Verdict::Block,L"Invalid or truncated UTOC index."};
    if ((toc[16]!=2 && toc[16]!=3) || Get(toc,20)!=144 || Get(toc,32)!=12 ||
        Get(toc,44)!=blockSize || Get(toc,52)>1 || (toc[80] & ~9) ||
        (Get(toc,36) && Get(toc,40)!=32)) return {Verdict::Warn,L"Unsupported index layout"};

    const auto chunks = Get(toc,24);
    const auto blocks = Get(toc,28);
    const auto indexSize = 144 + chunks*22 + blocks*12 + Get(toc,36)*32;
    if (!chunks || !blocks || indexSize > fs::file_size(tocPath))
        return {Verdict::Block,L"Invalid or truncated IoStore tables."};
    if (indexSize > maxIndex) return {Verdict::Warn,L"Large index"};
    toc.resize(indexSize);
    if (!file.read(reinterpret_cast<char*>(toc.data()+144),indexSize-144))
        return {Verdict::Block,L"Cannot read the IoStore tables."};

    size_t header = chunks;
    for (size_t i=0; i<chunks; ++i) {
        const auto id = 144 + 12*i;
        if (toc[id+11]!=10) continue;
        if (header != chunks || Get(toc,id,8)!=Get(toc,56,8))
            return {Verdict::Block,L"Duplicate or mismatched container header."};
        header = i;
    }
    if (header==chunks) return {Verdict::Warn,L"No container header"};
    const auto length = Get(toc,144+chunks*12+10*header+5,5,true);
    return ReadHeader(toc,header,length,data,dataSize);
}
}

Integrity CheckArchive(const wchar_t* path, bool required) noexcept {
    try { return Inspect(path,required); }
    catch (const fs::filesystem_error&) { return {Verdict::Block,L"Cannot access IoStore files."}; }
    catch (...) { return {Verdict::Block,L"Cannot read container header."}; }
}
}
