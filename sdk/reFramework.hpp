#pragma once
// Copy this file by itself. The guarded V1 declarations match reFramework.h.
// Windows x64, C++17. Create and destroy clients on the game thread outside DllMain.
#ifndef RF_SETTINGS_V1_DEFINED
#define RF_SETTINGS_V1_DEFINED
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Windows x64. Use from the game thread outside DllMain. All strings are
// UTF-16. The caller owns read results. Callback arguments are borrowed.
enum { RF_V1 = 1, RF_BOOL = 1, RF_INT = 2, RF_STRING = 3 };
typedef struct RF_Value {
    uint32_t type;
    int32_t number;      // boolean 0/1 or actual slider value
    wchar_t text[25];    // dropdown, text, or invariant decimal (RF_STRING)
} RF_Value;
typedef void (*RF_Change)(const wchar_t* key, const RF_Value* value, void* context);

typedef struct RF_API {
    uint32_t version;
    uint32_t size;
    int (*read)(const wchar_t* mod, const wchar_t* key, RF_Value* out);
    uint64_t (*subscribe)(const wchar_t* mod, RF_Change handler, void* context);
    void (*unsubscribe)(uint64_t token);
} RF_API;

typedef const RF_API* (*RF_Query)(uint32_t version);
const RF_API* RF_GetAPI(uint32_t version);

#ifdef __cplusplus
}
#endif
#endif // RF_SETTINGS_V1_DEFINED

#include <windows.h>
#include <cwchar>
#include <charconv>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace rf {
namespace detail {
inline bool Compatible(const RF_API* api) {
    return api && api->version == RF_V1 && api->size >= sizeof(RF_API) &&
           api->read && api->subscribe && api->unsubscribe;
}

// Narrow literals are UTF-8. Invalid identifiers cannot alias another key.
inline std::wstring Wide(const char* text) {
    if (!text || !*text) return {};
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, nullptr, 0);
    if (count < 2) return {};
    std::wstring result(count, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, result.data(), count)) return {};
    result.pop_back();
    return result;
}

template<class T>
std::optional<T> Decode(const RF_Value& value) {
    if constexpr (std::is_same_v<T, bool>) {
        if (value.type == RF_BOOL) return value.number != 0;
    } else if constexpr (std::is_same_v<T, int>) {
        if (value.type == RF_INT) return value.number;
    } else if constexpr (std::is_same_v<T, float> || std::is_same_v<T, double>) {
        if (value.type==RF_INT) return static_cast<T>(value.number);
        if (value.type!=RF_STRING) return {};
        char ascii[25]{};
        size_t n=0;
        while (n<25 && value.text[n]) {
            if (value.text[n]>127) return {};
            ascii[n]=static_cast<char>(value.text[n]);
            ++n;
        }
        if (!n || n==25) return {};
        T result{};
        auto parsed=std::from_chars(ascii,ascii+n,result);
        if (parsed.ec==std::errc{} && parsed.ptr==ascii+n && std::isfinite(result)) return result;
    } else if constexpr (std::is_same_v<T, std::wstring>) {
        if (value.type == RF_STRING && wmemchr(value.text, L'\0', 25)) return std::wstring(value.text);
    } else if constexpr (std::is_same_v<T, std::string>) {
        if (auto wide = Decode<std::wstring>(value)) {
            int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide->c_str(), -1, nullptr, 0, nullptr, nullptr);
            if (bytes <= 0) return {};
            std::string result(bytes, '\0');
            if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide->c_str(), -1, result.data(), bytes, nullptr, nullptr))
                return {};
            result.pop_back();
            return result;
        }
    }
    return {};
}
}

inline const RF_API* Connect(HMODULE provider) {
    if (!provider) return nullptr;
    auto query = reinterpret_cast<RF_Query>(GetProcAddress(provider, "RF_GetAPI"));
    const auto* api = query ? query(RF_V1) : nullptr;
    return detail::Compatible(api) ? api : nullptr;
}

// Use only providers already resident beside the game. The dedicated module
// is used by paired installations. Never load a DLL to probe for support.
inline const RF_API* Connect() {
    wchar_t exe[MAX_PATH]{};
    DWORD count = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!count || count >= MAX_PATH) return nullptr;
    std::wstring path(exe, count);
    auto slash = path.rfind(L'\\');
    if (slash == path.npos) return nullptr;
    path.resize(slash + 1);
    for (auto file : {L"reFramework.dll", L"D3DCompiler_43.dll"})
        if (auto api = Connect(GetModuleHandleW((path + file).c_str()))) return api;
    return nullptr;
}

template<typename T>
std::optional<T> Read(const RF_API* api, const wchar_t* mod, const wchar_t* key) {
    RF_Value value{};
    if (!api || !api->read || !mod || !key || !api->read(mod, key, &value)) return {};
    return detail::Decode<T>(value);
}

class Mod {
    using Handler = std::function<void(const RF_Value&)>;
    struct Listener {
        std::wstring key;
        std::shared_ptr<Handler> handler;
        uint64_t token{};
    };
    const RF_API* api_;
    std::wstring id_;
    std::vector<std::unique_ptr<Listener>> listeners_;

    static void Changed(const wchar_t* key, const RF_Value* value, void* context) noexcept {
        auto& listener = *static_cast<Listener*>(context);
        if (!key || !value || listener.key != key) return;
        // The callback may clear its own subscriptions. Keep this invocation alive.
        auto handler = listener.handler;
        try { (*handler)(*value); }
        catch (...) { OutputDebugStringW(L"reFramework SDK: setting callback threw\n"); }
    }
public:
    explicit Mod(std::wstring id, const RF_API* api = Connect())
        : api_(!id.empty() && detail::Compatible(api) ? api : nullptr), id_(std::move(id)) {}
    explicit Mod(const char* id, const RF_API* api = Connect()) : Mod(detail::Wide(id), api) {}
    Mod(const Mod&) = delete;
    Mod& operator=(const Mod&) = delete;
    ~Mod() { Clear(); }

    bool Connected() const noexcept { return api_ != nullptr; }

    template<class T>
    T Get(const wchar_t* key, T fallback) const {
        static_assert(std::is_same_v<T, bool> || std::is_same_v<T, int> ||
                      std::is_same_v<T, float> || std::is_same_v<T, double> ||
                      std::is_same_v<T, std::string> || std::is_same_v<T, std::wstring>,
                      "Use bool, int, float, double, or a string fallback");
        return Read<T>(api_, id_.c_str(), key).value_or(std::move(fallback));
    }
    std::string Get(const wchar_t* key, const char* fallback) const {
        return Get(key, std::string(fallback ? fallback : ""));
    }
    std::wstring Get(const wchar_t* key, const wchar_t* fallback) const {
        return Get(key, std::wstring(fallback ? fallback : L""));
    }
    template<class T>
    auto Get(const char* key, T fallback) const {
        return Get(detail::Wide(key).c_str(), std::move(fallback));
    }

    // Watch receives future live changes only. Read initial state with Get.
    template<class T, class Fn>
    bool Watch(const wchar_t* key, Fn callback) {
        if (!api_ || !Read<T>(api_, id_.c_str(), key)) return false;
        auto entry = std::make_unique<Listener>();
        entry->key = key;
        entry->handler = std::make_shared<Handler>(
            [fn = std::move(callback)](const RF_Value& value) mutable {
                if (auto result = detail::Decode<T>(value)) fn(*result);
            });
        // Finish all allocating operations before handing out a context pointer.
        listeners_.push_back(std::move(entry));
        auto& current = *listeners_.back();
        current.token = api_->subscribe(id_.c_str(), Changed, &current);
        if (current.token) return true;
        listeners_.pop_back();
        return false;
    }
    template<class T, class Fn>
    bool Watch(const char* key, Fn callback) {
        return Watch<T>(detail::Wide(key).c_str(), std::move(callback));
    }
    void Clear() noexcept {
        for (auto& listener : listeners_) api_->unsubscribe(listener->token);
        listeners_.clear();
    }
};

namespace detail {
// A managed DLL can be hot-disabled and started again. A raw slot keeps CRT
// teardown from calling the provider during process detach under loader lock.
template<class Client>
class Plugin {
    struct Instance {
        Mod settings;
        Client client{};
        Instance(const char* id, const RF_API* api) : settings(id, api) {}
        ~Instance() noexcept {
            settings.Clear();
            try { client.Stop(); }
            catch (...) { OutputDebugStringW(L"reFramework SDK: plugin stop threw\n"); }
        }
    };
    Instance* running_{};
public:
    int Start(const char* id, const RF_API* api) noexcept {
        if (running_ || !Compatible(api)) return 0;
        try {
            auto instance = std::make_unique<Instance>(id, api);
            if (!instance->settings.Connected() || !instance->client.Start(instance->settings)) return 0;
            running_ = instance.release();
            return 1;
        } catch (...) { return 0; }
    }
    void Stop() noexcept { delete std::exchange(running_, nullptr); }
};
}
}

// Use once in a managed plugin source file. Stop must tolerate partial Start.
#define RF_PLUGIN(id, client_type)                                                     \
    namespace { ::rf::detail::Plugin<client_type> rfPluginInstance; }                    \
    extern "C" __declspec(dllexport) int RF_Start(const RF_API* host) {                \
        return rfPluginInstance.Start(id, host);                                       \
    }                                                                                  \
    extern "C" __declspec(dllexport) void RF_Stop() { rfPluginInstance.Stop(); }
