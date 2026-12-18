#pragma once
#include "../sdk/Archives.h"

#include <filesystem>
#include <string>
#include <vector>

namespace settings::archives {
struct BlockedArchive {
    std::wstring name;
    std::wstring reason;
    bool warning{};
};
std::vector<BlockedArchive> BlockedArchives();
void RecordBlock(const std::wstring& name, const std::wstring& reason, bool warning = false);
bool SameFiles(const std::filesystem::path& a, const std::filesystem::path& b);
std::string ArchiveSummary();
void Advance(uint32_t phase);
void Begin();
void Rollback(uint32_t count);
uint32_t Count();
uintptr_t Route(const RF_Request& request, RF_LoadArchive load, void* user, int& outcome);
}
