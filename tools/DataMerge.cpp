// Offline, lossless cell-level prototype. Inputs are complete UTF-8 CSV
// snapshots with stable row IDs in column one. See CookedArchive.cpp for --cooked.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "Cooked.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Row = std::vector<std::string>;
struct Table {
    Row header, order;
    std::map<std::string,Row> rows;
    bool bom{};
};

void Require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

std::string Fold(std::string id) {
    for (char& c : id) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return id;
}

Table Read(const fs::path& path) {
    const auto size = fs::file_size(path);
    Require(size && size <= 32*1024*1024, "empty or oversized table");
    std::ifstream file(path, std::ios::binary);
    std::string data(static_cast<size_t>(size), '\0');
    Require(bool(file.read(data.data(), data.size())) && data.find('\0') == data.npos &&
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data.data(), int(size), nullptr, 0)>0,
            "expected UTF-8 CSV");
    Table table;
    table.bom = data.compare(0,3,"\xef\xbb\xbf")==0;
    size_t i = table.bom ? 3 : 0;
    std::set<std::string> keys;
    size_t cells{};
    while (i < data.size()) {
        Row row;
        for (;;) {
            Require(++cells <= 2000000, "table cell limit");
            std::string value;
            if (i<data.size() && data[i]=='"') {
                ++i;
                for (;;) {
                    Require(i<data.size(), "unclosed quote");
                    char c=data[i++];
                    if (c=='"') {
                        if (i==data.size() || data[i]!='"') break;
                        ++i;
                    }
                    value+=c;
                }
            } else {
                while (i<data.size() && data[i]!=',' && data[i]!='\r' && data[i]!='\n') {
                    Require(data[i]!='"', "unexpected quote");
                    value+=data[i++];
                }
            }
            row.push_back(std::move(value));
            if (i==data.size()) break;
            const char delimiter=data[i++];
            if (delimiter==',') continue;
            Require(delimiter=='\r' || delimiter=='\n', "invalid delimiter");
            if (delimiter=='\r' && i<data.size() && data[i]=='\n') ++i;
            break;
        }
        if (table.header.empty()) {
            Require(row.size()>1, "missing properties");
            std::set<std::string> fields;
            for (const auto& name : row)
                Require(!name.empty() && fields.insert(Fold(name)).second, "invalid or duplicate column");
            table.header=std::move(row);
        } else {
            Require(row.size()==table.header.size() && !row[0].empty(), "invalid row");
            Require(keys.insert(Fold(row[0])).second, "duplicate row ID");
            table.order.push_back(row[0]);
            table.rows.emplace(table.order.back(),std::move(row));
        }
    }
    Require(!table.rows.empty(), "no baseline rows");
    return table;
}

struct Merge {
    Table base, result;
    std::map<std::pair<std::string,size_t>,int> owners;
    std::set<std::string> identities;
    bool conflict{};
    explicit Merge(Table input): base(std::move(input)), result(base) {
        for (const auto& id : base.order) identities.insert(Fold(id));
    }

    void Apply(int mod, const Table& original, const Table& changed) {
        Require(original.header==base.header && original.rows==base.rows && original.order==base.order,
                "different author baseline, review game version");
        Require(changed.header==base.header, "schema mismatch");
        // Reordering or deletion can change native indexes. Only accept
        // full snapshots whose extra rows are appended after the baseline.
        Require(changed.order.size()>=base.order.size() &&
                std::equal(base.order.begin(),base.order.end(),changed.order.begin()),
                "removed, renamed, reordered, or inserted base row");
        for (const auto& id : changed.order) {
            const auto& row=changed.rows.at(id);
            auto before=base.rows.find(id);
            if (before==base.rows.end()) {
                if (identities.insert(Fold(id)).second) {
                    result.rows.emplace(id,row);
                    result.order.push_back(id);
                    owners[{id,0}]=mod;
                } else if (!result.rows.count(id) || result.rows.at(id)!=row) {
                    conflict=true;
                    std::cerr<<"Conflicting new row "<<id<<" in mod "<<mod<<"\n";
                }
                continue;
            }
            auto& target=result.rows.at(id);
            for (size_t c=1; c<row.size(); ++c) {
                if (row[c]==before->second[c]) continue;
                auto [it,inserted]=owners.emplace(std::make_pair(id,c),mod);
                if (!inserted && target[c]!=row[c]) {
                    conflict=true;
                    std::cerr<<id<<" / "<<base.header[c]<<" differs in mods "<<it->second<<" and "<<mod<<"\n";
                } else target[c]=row[c];
            }
        }
    }
};

void SaveNew(const fs::path& path, const Table& table) {
    std::string output = table.bom ? "\xef\xbb\xbf" : "";
    auto write = [&](const Row& row) {
        for (size_t i=0; i<row.size(); ++i) {
            if (i) output+=',';
            bool quote=row[i].find_first_of(",\"\r\n")!=std::string::npos;
            if (quote) output+='"';
            for (char c : row[i]) {
                if (c=='"') output+='"';
                output+=c;
            }
            if (quote) output+='"';
        }
        output+="\r\n";
        Require(output.size()<=32*1024*1024, "oversized result");
    };
    write(table.header);
    for (const auto& id : table.order) write(table.rows.at(id));
    auto handle=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    Require(handle!=INVALID_HANDLE_VALUE,"choose a new writable output filename");
    DWORD written{};
    bool ok=WriteFile(handle,output.data(),DWORD(output.size()),&written,nullptr) &&
            written==output.size() && FlushFileBuffers(handle);
    CloseHandle(handle);
    if (!ok) DeleteFileW(path.c_str());
    Require(ok,"could not write complete output");
}
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc > 1 && !wcscmp(argv[1],L"--cooked")) return cooked::Run(argc,argv);
        Require(argc>=7 && argc%2==1 && argc<=131,
                "Usage: reFrameworkMerge vanilla.csv new.csv baseA.csv modA.csv baseB.csv modB.csv [...]");
        Require(!_wcsicmp(fs::path(argv[2]).extension().c_str(), L".csv"),"expected .csv output");
        Merge merge(Read(argv[1]));
        for (int i=3; i<argc; i+=2) merge.Apply((i-1)/2,Read(argv[i]),Read(argv[i+1]));
        if (merge.conflict) return 2;
        SaveNew(argv[2],merge.result);
        std::cout<<merge.owners.size()<<" distinct edits. Review the output before packing.\n";
        return 0;
    } catch (const cooked::Conflict& error) {
        std::cerr << error.what() << "\n"; return 2;
    } catch (const std::exception& error) {
        std::cerr<<error.what()<<"\n";
        return 1;
    }
}
