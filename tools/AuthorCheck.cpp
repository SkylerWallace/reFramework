// Read-only Windows author preflight. Never discover installed mods, load a
// plugin DLL, mount an archive, or consult the player's profile.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winrt/base.h>
#include "AuthorReview.h"
#include <iostream>
#include <set>
#include <string_view>

namespace settings { void Trace(const char*, ...) {} }

namespace {
namespace fs=std::filesystem;
using namespace settings::mcm;

void Require(bool ok,const std::string& why) {
    if (!ok) throw std::runtime_error(why);
}

void Plain(const fs::path& path,bool directory=false) {
    WIN32_FILE_ATTRIBUTE_DATA info{};
    Require(GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&info) &&
        !(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) &&
        bool(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)==directory &&
        (directory || info.nFileSizeLow || info.nFileSizeHigh),
        "missing, empty, or linked " + path.u8string());
}

void Companions(fs::path pak,bool required) {
    Plain(pak);
    auto toc=fs::path(pak).replace_extension(".utoc");
    auto data=fs::path(pak).replace_extension(".ucas");
    if (required || fs::exists(toc) || fs::exists(data)) {
        Plain(toc);
        Plain(data);
    }
}

void Archive(const fs::path& dir,bool blueprint=false) {
    Plain(dir,true);
    fs::path pak;
    unsigned count=0;
    for (const auto& entry : fs::directory_iterator(dir)) {
        Require(++count<=3,"too many files in " + dir.u8string());
        if (!_wcsicmp(entry.path().extension().c_str(),L".pak")) pak=entry.path();
    }
    Require(!pak.empty(),"expected one PAK in " + dir.u8string());
    Companions(pak,blueprint);
    Require(count==(fs::exists(fs::path(pak).replace_extension(".utoc")) ? 3u : 1u),
            "unexpected archive companions in " + dir.u8string());
}

void CheckPackage(const Mod& mod,const fs::path& dir) {
    Require(!fs::exists(dir/"reFramework.state.json"),"remove player state reFramework.state.json");
    if (mod.manager.type==Package::Native) {
        Plain(dir/(!mod.manager.dualBinary.empty() ? mod.manager.dualBinary :
                   mod.manager.initializeAsi ? L"plugin.asi" : L"reFrameworkPlugin.dll"));
    } else if (mod.manager.type==Package::Blueprint) {
        Plain(dir/"Content",true);
        Plain(dir/"Content/Paks",true);
        Archive(dir/"Content/Paks/WindowsNoEditor",true);
    } else if (mod.manager.type==Package::Archive) {
        auto root=dir/"Packages";
        if (mod.fields.back().command==Command::Variant) {
            Plain(root,true);
            for (const auto& variant : mod.fields.back().choices) Archive(root/variant);
        } else Archive(root);
        if (!mod.manager.patches.empty()) Plain(dir/"Patches",true);
        for (const auto& patch : mod.manager.patches) Archive(dir/"Patches"/patch.folder);
    }
}

void Check(fs::path path,AuthorReview& review,std::set<std::wstring>& ids) {
    path=fs::absolute(path).lexically_normal();
    Require(!path.has_root_name() || path.root_name().wstring().size()==2,"use a local folder");
    for (auto dir=path.parent_path();dir!=dir.root_path();dir=dir.parent_path()) Plain(dir,true);
    if (fs::is_directory(path)) {
        Plain(path,true);
        path/=fs::exists(path/"reFramework.json") ? "reFramework.json" : "settings.json";
    }
    Plain(path);
    auto name=path.filename().wstring();
    constexpr std::wstring_view suffix=L".reFramework.json";
    const bool sidecar=name.size()>suffix.size() && name.compare(name.size()-suffix.size(),suffix.size(),suffix)==0;
    Require(sidecar || name==L"reFramework.json" || name==L"settings.json",
            "expected reFramework.json, settings.json, or <archive>.reFramework.json");
    auto mod=review.Inspect(path,sidecar);
    review.section="package";
    if (sidecar) {
        if (review.package) Companions(path.parent_path()/(name.substr(0,name.size()-suffix.size())+L".pak"),false);
        std::cout<<"OK "<<path.u8string()<<" (archive metadata)\n";
        return;
    }
    if (review.package) CheckPackage(mod,path.parent_path());
    Require(ids.insert(mod.id).second,"duplicate mod ID " + winrt::to_string(mod.id));
    std::cout<<"OK "<<path.u8string()<<" ("<<winrt::to_string(mod.id)<<", "
             <<(mod.Managed() ? mod.manager.first : mod.fields.size())<<" settings)\n";
    if (mod.manager.settingsFunction) {
        std::cout<<"  RF_ApplySettings inputs\n";
        for (size_t i=0;i<mod.manager.first;++i) {
            const auto& f=mod.fields[i];
            const char* type=f.type==Control::Toggle ? "Boolean" : f.type==Control::Slider ? (f.decimal ? "Float" : "Integer") : "String";
            std::cout<<"    "<<winrt::to_string(f.id)<<"  "<<type<<"\n";
        }
    }
}
}

int wmain(int argc,wchar_t** argv) {
    const bool package=argc>1 && std::wstring_view(argv[1])==L"--package";
    const int first=package ? 2 : 1;
    if (first>=argc || std::wstring_view(argv[first])==L"--help") {
        std::cout<<"Usage: reFrameworkCheck [--package] <file or mod directory> [...]\n"
                 <<"Checks manifests and sibling configuration. --package also checks deployment files.\n";
        return first>=argc ? 2 : 0;
    }
    std::set<std::wstring> ids;
    int failures=0;
    for (int i=first;i<argc;++i) {
        AuthorReview review{package};
        try {
            Check(argv[i],review,ids);
            continue;
        } catch (const winrt::hresult_error& e) {
            std::cerr<<winrt::to_string(argv[i])<<" ["<<review.section<<"] invalid JSON, required property, or type. "
                     <<winrt::to_string(e.message())<<"\n";
        } catch (const std::exception& e) {
            std::cerr<<winrt::to_string(argv[i])<<" ["<<review.section<<"] "<<e.what()<<"\n";
        }
        ++failures;
    }
    return failures ? 1 : 0;
}
