#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "LegacyAdapter.h"
#include <array>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace settings::mcm::legacy {
namespace {
// Read export metadata as data. Loading first to check GetProcAddress
// would give even an unsupported DLL a chance to run its entry point.
class Image {
    std::ifstream input;
    size_t length;
    std::vector<IMAGE_SECTION_HEADER> sections;

    template<class T> T Read(size_t offset) {
        T value{};
        if (offset > length || sizeof(T) > length - offset ||
            !input.seekg(offset).read(reinterpret_cast<char*>(&value),sizeof(T)))
            throw std::runtime_error("invalid plugin header");
        return value;
    }

    size_t Offset(size_t address, size_t bytes, bool code = false) const {
        for (const auto& section : sections) {
            if (address < section.VirtualAddress) continue;
            const size_t index = address - section.VirtualAddress;
            if (index + bytes > section.SizeOfRawData || index + bytes > section.Misc.VirtualSize) continue;
            if (code && !(section.Characteristics & IMAGE_SCN_MEM_EXECUTE)) break;
            const size_t at = section.PointerToRawData + index;
            if (at + bytes <= length) return at;
        }
        throw std::runtime_error("invalid plugin export");
    }
    template<class T> T Element(DWORD start, size_t index) {
        return Read<T>(Offset(start + index * sizeof(T),sizeof(T)));
    }

public:
    explicit Image(const fs::path& path) : input(path,std::ios::binary | std::ios::ate),
        length(static_cast<size_t>(input.tellg())) {}

    template<size_t N> bool Supports(const char (&required)[N], bool compiler = false) {
        if (!input || length > 32*1024*1024) return false;
        const auto dos = Read<IMAGE_DOS_HEADER>(0);
        if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0) return false;
        const auto nt = Read<IMAGE_NT_HEADERS64>(dos.e_lfanew);
        const auto& hdr = nt.FileHeader;
        const auto& opt = nt.OptionalHeader;
        if (nt.Signature != IMAGE_NT_SIGNATURE || hdr.Machine != IMAGE_FILE_MACHINE_AMD64 ||
            !(hdr.Characteristics & IMAGE_FILE_DLL) || hdr.NumberOfSections > 96 ||
            hdr.SizeOfOptionalHeader != sizeof(opt) || opt.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
            !opt.NumberOfRvaAndSizes || opt.DataDirectory[IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR].Size)
            return false;
        for (size_t i=0; i<hdr.NumberOfSections; ++i)
            sections.push_back(Read<IMAGE_SECTION_HEADER>(dos.e_lfanew + sizeof(nt) + i*sizeof(IMAGE_SECTION_HEADER)));
        const auto table = opt.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        if (!table.VirtualAddress || table.Size < sizeof(IMAGE_EXPORT_DIRECTORY)) return false;
        const auto dir = Read<IMAGE_EXPORT_DIRECTORY>(Offset(table.VirtualAddress,sizeof(IMAGE_EXPORT_DIRECTORY)));
        if (dir.NumberOfNames > 4096 || dir.NumberOfNames > dir.NumberOfFunctions) return false;
        bool found{};
        for (size_t i=0; i<dir.NumberOfNames; ++i) {
            const auto address = Element<DWORD>(dir.AddressOfNames,i);
            // Never attach another reLink or legacy framework as a compiler.
            if (compiler && Element<char>(address,0)=='R' &&
                Read<std::array<char,3>>(Offset(address,3)) == std::array<char,3>{'R','F','_'})
                return false;
            if (Element<char>(address,0) != required[0]) continue;
            const auto name = Read<std::array<char,sizeof(required)>>(Offset(address,sizeof(required)));
            if (memcmp(name.data(),required,sizeof(required))) continue;
            const auto index = Element<WORD>(dir.AddressOfNameOrdinals,i);
            if (found || index >= dir.NumberOfFunctions) return false;
            const auto target = Element<DWORD>(dir.AddressOfFunctions,index);
            if (!target || (target >= table.VirtualAddress && target-table.VirtualAddress < table.Size))
                return false; // No forwarded entry points.
            Offset(target,1,true);
            found = true;
        }
        return found;
    }
};
}

bool HasCompilerEntry(const fs::path& file) {
    try { return Image(file).Supports("D3DDisassemble",true); }
    catch (...) { return false; }
}

bool HasAsiEntry(const fs::path& file) {
    try { return Image(file).Supports("InitializeASI"); }
    catch (...) { return false; }
}
}
