#pragma once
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
