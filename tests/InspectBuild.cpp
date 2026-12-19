// Map only file-backed bytes at the preferred image base. Never execute game code.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include "rebirth_addr.h"
#include "Settings.h"
#include "Dispatcher.h"
#include "MenuKeys.h"
#include "ArchiveBindings.h"

namespace {
struct Image {
    HANDLE file = INVALID_HANDLE_VALUE;
    unsigned char* base = nullptr;

    ~Image() {
        if (base) VirtualFree(base, 0, MEM_RELEASE);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }

    void read(void* buffer, DWORD size) const {
        DWORD got = 0;
        if (!ReadFile(file, buffer, size, &got, nullptr) || got != size)
            throw std::runtime_error("file read failed");
    }

    void seek(DWORD position) const {
        if (SetFilePointer(file, static_cast<LONG>(position), nullptr, FILE_BEGIN) == INVALID_SET_FILE_POINTER)
            throw std::runtime_error("invalid position");
    }

    void open(const wchar_t* path) {
        file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("cannot open executable");
        IMAGE_DOS_HEADER dos{};
        read(&dos, sizeof dos);
        if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0)
            throw std::runtime_error("bad DOS header");
        seek(dos.e_lfanew);
        IMAGE_NT_HEADERS64 nt{};
        read(&nt, sizeof nt);
        const auto& opt = nt.OptionalHeader;
        const auto sectionEnd = static_cast<size_t>(dos.e_lfanew) + sizeof nt +
                                nt.FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER);
        if (nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
            nt.FileHeader.SizeOfOptionalHeader != sizeof opt || opt.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
            sectionEnd > opt.SizeOfHeaders || opt.SizeOfHeaders > opt.SizeOfImage ||
            !opt.ImageBase || opt.SizeOfImage > 512 * 1024 * 1024)
            throw std::runtime_error("expected a local x64 Rebirth executable");
        base = static_cast<unsigned char*>(VirtualAlloc(reinterpret_cast<void*>(opt.ImageBase),
            opt.SizeOfImage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!base) throw std::runtime_error("preferred base unavailable");
        seek(0);
        read(base, opt.SizeOfHeaders);
        auto section = reinterpret_cast<IMAGE_SECTION_HEADER*>(base + dos.e_lfanew + sizeof nt);
        for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i, ++section) {
            const auto rva = section->VirtualAddress;
            if (rva < opt.SizeOfHeaders || rva > opt.SizeOfImage ||
                section->Misc.VirtualSize > opt.SizeOfImage - rva ||
                section->SizeOfRawData > opt.SizeOfImage - rva)
                throw std::runtime_error("invalid section");
            seek(section->PointerToRawData);
            read(base + rva, section->SizeOfRawData);
        }
    }
};
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    try {
        Image image;
        image.open(argv[1]);
        rebirth_addr::bind_module(reinterpret_cast<uintptr_t>(image.base));
        const auto pause=settings::mcm::FindPauseAction();
        std::printf("Native field pause action: %s\n",pause ? "verified" : "unavailable");
        if (pause) {
            auto* opcode=reinterpret_cast<unsigned char*>(pause.site);
            *opcode=0x90;
            if (settings::mcm::FindPauseAction()) throw std::runtime_error("Modified pause call accepted");
            *opcode=0xe8;
        }
        const auto routes = settings::archives::ResolveRoutes();
        std::printf("Archive bindings plugin=%s loader=%s loose=%s\n", routes.plugin.detail,
                    routes.loader.detail, routes.loose.detail);
        if (!routes) std::puts("Archive interception unavailable, keep native loading");
        settings::Sites sites{};
        for (const auto& group : settings::groups) {
            const auto error = settings::Discover(group, sites);
            std::printf("%s: %s\n", group.owner, error ? error : "verified");
            if (error && !group.begin) return 1;
        }
        for (auto name : {"ue.FNamePool", "ue.GUObjectArray"}) {
            if (!rebirth_addr::resolve(name)) throw std::runtime_error(name);
            std::printf("%s verified\n", name);
        }
        const auto table = rebirth_addr::class_sites("EndNewOptionsMenu").vtable;
        if (!settings::mcm::PrepareKeys()) throw std::runtime_error("Options key preparation");
        if (settings::mcm::FindKeys(0)) throw std::runtime_error("Missing Options table accepted");
        const auto keys = settings::mcm::FindKeys(table);
        if (!keys) throw std::runtime_error("Options key routing");

        // Simulate equipment registration on this private, nonexecuting
        // image. The Options handler must still be independently validated.
        const auto equip = rebirth_addr::class_sites("EndEquipWindow").vtable;
        auto offset = reinterpret_cast<uintptr_t>(keys.slot) - table;
        auto sibling = reinterpret_cast<void**>(equip + offset);
        *sibling = nullptr;
        if (!settings::mcm::FindKeys(table)) throw std::runtime_error("Equipment displaced Options");
        if (!settings::mcm::PrepareKeys()) throw std::runtime_error("Repeated preparation failed");
        if (settings::mcm::FindKeys(equip)) throw std::runtime_error("Mismatched table accepted");
        *keys.slot = nullptr;
        if (settings::mcm::FindKeys(table)) throw std::runtime_error("Unverified Options handler accepted");
        if (settings::mcm::PrepareKeys()) throw std::runtime_error("Stale preparation accepted");
        *keys.slot = keys.original;
        if (!settings::mcm::FindKeys(table)) throw std::runtime_error("Options did not recover");
        std::puts("Options key routing verified before and after equipment registration");
        // The image is private, writable data. Simulate an earlier mod's
        // jump before a fresh resolution, without executing any image bytes.
        const auto event = rebirth_addr::resolve("ue.UObject.ProcessEvent");
        if (!event) throw std::runtime_error("Missing stock ProcessEvent");
        auto* entry = reinterpret_cast<unsigned char*>(event.address);
        const unsigned char jump[] = {0xe9,0,0,0,0};
        std::memcpy(entry,jump,sizeof jump);
        rebirth_addr::bind_module(reinterpret_cast<uintptr_t>(image.base));
        const auto strict = rebirth_addr::resolve("ue.UObject.ProcessEvent");
        const auto callable = settings::ui::ResolveDispatcher();
        if (strict.status!=rebirth_addr::Status::CheckFailed || !callable ||
            callable.address!=event.address || std::memcmp(entry,jump,sizeof jump))
            throw std::runtime_error("Existing ProcessEvent hook not preserved");
        std::puts("ProcessEvent call accepted an existing hook, strict lookup refused it");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
