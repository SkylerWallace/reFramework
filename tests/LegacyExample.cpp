// Stand-in for a startup-only plugin. No framework imports.
static unsigned starts{};
extern "C" __declspec(dllexport) void InitializeASI() {
    ++starts;
#ifdef RF_SAMPLE_LOG
    RF_SAMPLE_LOG(L"AdapterCounter initialized\n");
#endif
}
extern "C" __declspec(dllexport) unsigned StartCount() { return starts; }
