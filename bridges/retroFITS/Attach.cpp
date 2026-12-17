// Linked into a RebirthUI-aware build of retroFITS only. A regular DLL
// import brings the framework in before Unreal registers its menus.
// The notification records ownership without touching any game object.
extern "C" __declspec(dllimport) void RF_RetroFITSAttached();
namespace {
struct Owner {
    Owner() { RF_RetroFITSAttached(); }
} owner;
}
