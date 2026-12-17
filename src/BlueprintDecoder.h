#pragma once
#include "BlueprintArchive.h"
#include <array>

namespace settings::blueprint_archive {
// Only for verified client archives. Match the same decoder identity that
// retroFITS uses, independently of the plugin or any installed codec DLL.
// The PE unwind table supplies function boundaries. No executable RVA,
// fixed name-reference offset, or first-match fallback.
struct GameDecoder {
    using Decode=intptr_t(*)(const void*,intptr_t,void*,intptr_t,int,int,int,
                             void*,intptr_t,void*,void*,void*,intptr_t,int);

    struct Section {
        size_t start{},size{};
        bool Contains(size_t at,size_t bytes) const {
            return at>=start && bytes<=size && at-start<=size-bytes;
        }
    };

    static Decode Find() {
        auto image=reinterpret_cast<const uint8_t*>(GetModuleHandleW(L"ff7rebirth_.exe"));
        if (!image || image!=reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr))) return nullptr;
        const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
        if (dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<=0) return nullptr;
        const auto* pe=reinterpret_cast<const IMAGE_NT_HEADERS64*>(image+dos->e_lfanew);
        if (pe->Signature!=IMAGE_NT_SIGNATURE || pe->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC)
            return nullptr;
        const Section mapped{0,pe->OptionalHeader.SizeOfImage};
        Section code,constants;
        auto sections=IMAGE_FIRST_SECTION(pe);
        for (unsigned i=0;i<pe->FileHeader.NumberOfSections;++i) {
            auto& s=sections[i];
            Section region{s.VirtualAddress,s.Misc.VirtualSize};
            if (!mapped.Contains(region.start,region.size)) return nullptr;
            if (!std::memcmp(s.Name,".text",6)) code=region;
            if (!std::memcmp(s.Name,".rdata",7)) constants=region;
        }
        const auto& table=pe->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        if (!mapped.Contains(table.VirtualAddress,table.Size) || table.Size%sizeof(RUNTIME_FUNCTION))
            return nullptr;
        const auto* entries=reinterpret_cast<const RUNTIME_FUNCTION*>(image+table.VirtualAddress);
        constexpr char name[]="oo2::OodleLZ_Decompress";
        constexpr uint8_t entry[]={
            0x3e,0x40,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,
            0xec,0xf8,0,0,0,0x48,0x8d,0x6c,0x24,0x60,0x48,0xc7,0x45,0x40,0xfe,0xff
        };
        Decode found{};
        for (size_t i=0;i<table.Size/sizeof(RUNTIME_FUNCTION);++i) {
            const size_t start=entries[i].BeginAddress, end=entries[i].EndAddress;
            if (end<=start || end-start<sizeof entry || !code.Contains(start,end-start) ||
                std::memcmp(image+start,entry,sizeof entry)) continue;
            const auto limit=std::min(end,start+512);
            for (auto pos=start+sizeof entry;pos+7<=limit;++pos) {
                // LEA rcx,[rip+disp32] passes the decoder's own profiling name.
                if (image[pos]!=0x48 || image[pos+1]!=0x8d || image[pos+2]!=0x0d) continue;
                int32_t displacement{};
                std::memcpy(&displacement,image+pos+3,sizeof displacement);
                const auto target=pos+7+displacement;
                if (!constants.Contains(target,sizeof name) || std::memcmp(image+target,name,sizeof name)) continue;
                MEMORY_BASIC_INFORMATION page{};
                if (found || !VirtualQuery(image+start,&page,sizeof page) || page.AllocationBase!=image ||
                    page.State!=MEM_COMMIT || page.Protect!=PAGE_EXECUTE_READ) return nullptr;
                found=reinterpret_cast<Decode>(const_cast<uint8_t*>(image+start));
                break;
            }
        }
        return found;
    }

    void Expand(const Bytes& source,uint8_t* output,size_t size) const {
        static const auto decode=Find();
        Check(decode && decode(source.data(),source.size(),output,size,1,1,0,
                    nullptr,0,nullptr,nullptr,nullptr,0,3)==intptr_t(size),"Game metadata codec unavailable");
    }
};
}
