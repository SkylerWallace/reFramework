#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>
#include "UpdateChannel.h"
#include "Management.h"
#include <winver.h>
#pragma comment(lib,"version.lib")
#include "Vortex.h"
#include <array>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <charconv>
#pragma comment(lib,"winhttp.lib")

namespace settings::mcm::updates {
namespace {
constexpr size_t limit = 64 * 1024 * 1024;
constexpr const wchar_t* files[] = {L"D3DCompiler_43.dll", L"ThirdPartyNotices.txt"};

void Require(bool ok) {
    if (!ok) throw std::runtime_error("update rejected");
}

std::wstring Wide(const std::string& value) { return {value.begin(),value.end()}; }
template<size_t N> std::array<unsigned char,N> Hex(std::string_view s) {
    Require(s.size() == 2*N);
    std::array<unsigned char,N> out{};
    for (auto& b : out) {
        const auto p = s.data();
        auto r = std::from_chars(p,p+2,b,16);
        Require(r.ec == std::errc{} && r.ptr == p+2);
        s.remove_prefix(2);
    }
    return out;
}

std::array<unsigned char,32> Hash(std::string_view s) {
    std::array<unsigned char,32> result{};
    Require(s.size() <= limit && !BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
        (PUCHAR)s.data(),ULONG(s.size()),result.data(),32));
    return result;
}

void Verify(std::string_view message, std::string_view signature) {
    auto sig = Hex<64>(signature);
    auto digest = Hash(message);
    struct PublicKey {
        BCRYPT_ECCKEY_BLOB header{BCRYPT_ECDSA_PUBLIC_P256_MAGIC,32};
        std::array<unsigned char,64> xy = Hex<64>(RF_UPDATE_KEY);
    } blob;
    BCRYPT_KEY_HANDLE key{};
    Require(!BCryptImportKeyPair(BCRYPT_ECDSA_P256_ALG_HANDLE,nullptr,BCRYPT_ECCPUBLIC_BLOB,
                                 &key,(PUCHAR)&blob,sizeof blob,0));
    auto status = BCryptVerifySignature(key,nullptr,digest.data(),32,sig.data(),64,0);
    BCryptDestroyKey(key);
    Require(!status);
}

using Version = std::array<unsigned,3>;
Version Parse(const std::string& text) {
    Version v{};
    auto p = text.data(), end = p+text.size();
    for (auto& part : v) {
        auto value = std::from_chars(p,end,part);
        Require(value.ec == std::errc{} && value.ptr-p <= 5 && (value.ptr-p==1 || *p!='0'));
        p = value.ptr;
        if (&part != &v.back()) Require(p != end && *p++ == '.');
    }
    Require(p == end);
    return v;
}

// The updater survives DLL upgrades. Always check the installed DLL's version.
std::string InstalledVersion(const fs::path& bin) {
    const auto dll = bin/files[0];
    const auto size = GetFileVersionInfoSizeW(dll.c_str(),nullptr);
    Require(size && size<=1024*1024);
    std::vector<unsigned char> data(size);
    Require(GetFileVersionInfoW(dll.c_str(),0,size,data.data())!=0);
    void* value{};
    UINT length{};
    Require(VerQueryValueW(data.data(),L"\\StringFileInfo\\040904B0\\FileVersion",&value,&length)
            && length>1 && length<=24);
    std::wstring text(static_cast<const wchar_t*>(value),length-1);
    Require(text.find_first_not_of(L"0123456789.")==text.npos);
    std::string version(text.begin(),text.end());
    Parse(version);
    return version;
}

struct Entry { std::string hash; size_t offset{}, size{}; };
struct Release {
    std::string text, version, zipHash;
    Entry payload[std::size(files)];
    explicit Release(const std::string& bytes) : text(bytes) {
        Require(bytes.size()>129 && bytes.size()<=1024 && bytes.back()=='\n');
        auto body = bytes.substr(0,bytes.size()-129);
        Verify(body,bytes.substr(body.size(),128));
        std::istringstream in(body);
        std::string magic;
        in >> magic >> version >> zipHash;
        Require(magic=="rfw2");
        Parse(version);
        Hex<32>(zipHash);
        for (auto& entry : payload) {
            in >> entry.hash >> entry.offset >> entry.size;
            Hex<32>(entry.hash);
            Require(in && entry.offset < limit && entry.size && entry.size <= limit-entry.offset);
        }
        Require((in >> std::ws).eof());
    }
    // Vortex needs distinct local filenames when importing consecutive versions.
    std::string VortexArchive() const { return "reFramework-"+version+"-Standalone.zip"; }
};

#ifdef RF_TEST_FEED
// Offline rehearsal only. A normal release never looks for local metadata.
std::string Fetch(const fs::path& bin, const std::string& tag, const std::string& name, size_t maxBytes) {
    auto file = bin / "UpdateFixture" / tag / name;
    Require(fs::file_size(file)<=maxBytes);
    std::ifstream in(file,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),{}};
}
#else
struct Web {
    HINTERNET h;
    explicit Web(HINTERNET value) : h(value) { Require(h!=nullptr); }
    ~Web() { WinHttpCloseHandle(h); }
};
std::string Fetch(const fs::path&, const std::string& tag, const std::string& name, size_t maxBytes) {
    Web session(WinHttpOpen(L"reFramework updater/1",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                            WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    Require(WinHttpSetTimeouts(session.h,5000,5000,10000,15000)!=0);
    Web github(WinHttpConnect(session.h,L"github.com",INTERNET_DEFAULT_HTTPS_PORT,0));
    auto path = L"/SkylerWallace/reFramework/releases/" +
        (tag=="latest" ? std::wstring(L"latest/download/") : L"download/"+Wide(tag)+L"/") + Wide(name);
    Web request(WinHttpOpenRequest(github.h,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH));
    DWORD off = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    Require(WinHttpSetOption(request.h,WINHTTP_OPTION_DISABLE_FEATURE,&off,sizeof off)!=0);
    Require(WinHttpSendRequest(request.h,nullptr,0,nullptr,0,0,0) && WinHttpReceiveResponse(request.h,nullptr));
    DWORD code{}, size=sizeof code;
    Require(WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        nullptr,&code,&size,nullptr) && code==200);
    std::string data;
    char block[32768];
    auto deadline = GetTickCount64()+90000;
    for (;;) {
        DWORD count{};
        Require(GetTickCount64() < deadline && WinHttpReadData(request.h,block,sizeof block,&count));
        if (!count) break;
        Require(data.size()+count<=maxBytes);
        data.append(block,count);
    }
    return data;
}
#endif

void SaveNew(const fs::path& path, std::string_view bytes) {
    auto h = CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    Require(h!=INVALID_HANDLE_VALUE);
    DWORD count{};
    bool ok = WriteFile(h,bytes.data(),DWORD(bytes.size()),&count,nullptr) &&
              count==bytes.size() && FlushFileBuffers(h);
    CloseHandle(h);
    Require(ok);
}

enum class Owner { Manual, Vortex };
Owner Inspect(const fs::path& bin, const Release& from) {
    CheckDataPath(bin,false);
    Vortex receipt(bin);
    Require(receipt.complete);
    const auto* package = receipt.Identify(bin/files[0]);
    for (size_t i=0; i<std::size(files); ++i) {
        auto path = bin/files[i];
        // A manual DLL-only install need not include the license beside the game.
        if (i+1==std::size(files) && !package && !fs::exists(path) && !receipt.Owns(path)) continue;
        Require(!receipt.Uncertain(path) && !receipt.Staged(path));
        Require(receipt.Owns(path)==bool(package) && receipt.Identify(path)==package);
        Require(fs::hard_link_count(path)==(package ? 2u : 1u));
        Require(Digest(path)==Wide(from.payload[i].hash));
    }
    return package ? Owner::Vortex : Owner::Manual;
}

void MoveNew(const fs::path& from,const fs::path& to) {
    Require(MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_WRITE_THROUGH)!=0);
}

void Install(const fs::path& bin, const fs::path& work, const Release& from,
             const Release& to, std::string_view zip) {
    const auto backup = work/"previous";
    Require(fs::create_directory(backup));
    const size_t count = fs::exists(bin/files[1]) ? 2 : 1;
    for (size_t i=0; i<count; ++i) {
        const auto& file = to.payload[i];
        Require(file.offset+file.size<=zip.size());
        SaveNew(work/files[i],zip.substr(file.offset,file.size));
        Require(Digest(work/files[i])==Wide(file.hash));
    }
    Require(Inspect(bin,from)==Owner::Manual);
    size_t moved=0, placed=0;
    try {
        for (;moved<count;++moved) MoveNew(bin/files[moved],backup/files[moved]);
        for (;placed<count;++placed) {
#ifdef RF_TEST_FEED
            if (placed==1 && fs::exists(bin/"UpdateFixture"/"fail-after-dll"))
                throw std::runtime_error("simulated replacement failure");
#endif
            MoveNew(work/files[placed],bin/files[placed]);
        }
        Require(Inspect(bin,to)==Owner::Manual);
    } catch (...) {
        // Never overwrite an unexpected file, even during rollback.
        while (placed) {
            --placed;
            MoveNew(bin/files[placed],work/files[placed]);
        }
        while (moved) {
            --moved;
            MoveNew(backup/files[moved],bin/files[moved]);
        }
        throw;
    }
}

std::string BridgeToken(const fs::path& bin) {
    auto folder = bin / L"reFramework/Updates";
    CheckDataPath(folder,false);
    auto path = folder/L"vortex.ready";
    if (GetFileAttributesW(path.c_str()) & (FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) return {};
    auto age = fs::file_time_type::clock::now()-fs::last_write_time(path);
    if (age < std::chrono::seconds(-1) || age > std::chrono::seconds(15) || fs::file_size(path)!=32) return {};
    std::ifstream in(path,std::ios::binary);
    std::string token(32,' ');
    in.read(token.data(),32);
    if (token.find_first_not_of("0123456789abcdef")!=token.npos) return {};
    return token;
}

struct Shared {
    HANDLE mapping{};
    Channel* channel{};
    ~Shared() {
        if (channel) UnmapViewOfFile(channel);
        if (mapping) CloseHandle(mapping);
    }
    void Publish(State state) { InterlockedExchange(&channel->state,state); }
};

struct Pending {
    Release from, to;
    std::string zip, token;
    void Apply(const fs::path& bin) const {
        auto root = bin / "reFramework/Updates";
        CheckDataPath(root,true);
        auto id = std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64());
        const auto work = root/id;
        Require(fs::create_directory(work));
        if (token.empty()) {
            Install(bin,work,from,to,zip);
            return;
        }
        Require(BridgeToken(bin)==token && Inspect(bin,from)==Owner::Vortex);
        SaveNew(work/"current.update",from.text);
        SaveNew(work/"reFramework.update",to.text);
        SaveNew(work/to.VortexArchive(),zip);
        SaveNew(work/"request",token+"\n"+id);
        MoveNew(work/"request",root/"vortex.pending");
    }
};

// This runs in the companion, never on the Unreal thread. No download
// until a compare-and-exchange in the native menu accepts this exact offer.
std::optional<Pending> Prepare(const fs::path& bin, HANDLE game, DWORD pid, Shared& shared) {
    shared.mapping = CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Channel),
                                        ChannelName(pid).c_str());
    Require(shared.mapping && GetLastError()!=ERROR_ALREADY_EXISTS);
    shared.channel = static_cast<Channel*>(MapViewOfFile(shared.mapping,FILE_MAP_WRITE,0,0,sizeof(Channel)));
    Require(shared.channel!=nullptr);
    const auto current = InstalledVersion(bin);
    Release next(Fetch(bin,"latest","reFramework.update",1024));
    if (Parse(next.version)<=Parse(current)) return {};
    Release old(Fetch(bin,std::string("v")+current,"reFramework.update",1024));
    Require(old.version==current);
    auto channel=shared.channel;
    wcscpy_s(channel->version,Wide(next.version).c_str());
    try {
        channel->managed=Inspect(bin,old)==Owner::Vortex;
    } catch (...) {
        shared.Publish(Conflict);
        return {};
    }
    auto token = channel->managed ? BridgeToken(bin) : std::string{};
    if (channel->managed && token.empty()) {
        shared.Publish(ManagedOffline);
        return {};
    }
    shared.Publish(Available);
    while (WaitForSingleObject(game,250)==WAIT_TIMEOUT && channel->state==Available) {}
    if (InterlockedCompareExchange(&channel->state,Downloading,Requested)!=Requested) return {};
    try {
        auto zip = Fetch(bin,"v"+next.version,"reFramework.zip",limit);
        Require(Hash(zip)==Hex<32>(next.zipHash));
        shared.Publish(Staged);
        return Pending{old,next,std::move(zip),token};
    } catch (...) {
        shared.Publish(Failed);
        return {};
    }
}
} // namespace

bool WaitAndFinish(const fs::path& bin, HANDLE game, DWORD pid) {
    Shared shared;
    std::optional<Pending> pending;
    try { pending = Prepare(bin,game,pid,shared); }
    catch (...) { /* Offline, unsigned, or missing releases never interrupt gameplay. */ }
    if (WaitForSingleObject(game,INFINITE)!=WAIT_OBJECT_0) return false;
    DWORD code{};
    if (pending && GetExitCodeProcess(game,&code) && code==0) {
        try {
            pending->Apply(bin);
        } catch (...) {
#ifdef RF_TEST_FEED
            SaveNew(bin/"UpdateFixture"/"apply-failed","failed");
#else
            MessageBoxW(nullptr,L"Update could not finish. Check your installation and the backup in reFramework\\Updates before restarting.",
                        L"reFramework",MB_ICONWARNING);
#endif
            return false;
        }
    }
    return true;
}
}

namespace settings { void Trace(const char*, ...) {} }

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR args, int) {
    try {
        wchar_t* end{};
        const DWORD pid = wcstoul(args,&end,10);
        if (!pid || *end) return 1;
        wchar_t file[MAX_PATH]{};
        DWORD length = GetModuleFileNameW(nullptr,file,MAX_PATH);
        if (!length || length>=MAX_PATH) return 2;
        const auto bin = std::filesystem::path(file).parent_path();
        HANDLE game = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        length = MAX_PATH;
        if (!game || !QueryFullProcessImageNameW(game,0,file,&length) ||
            _wcsicmp(file,(bin/L"ff7rebirth_.exe").c_str())) return 3;
        return settings::mcm::updates::WaitAndFinish(bin,game,pid) ? 0 : 4;
    } catch (...) { return 5; }
}
