#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Windows x64, game thread only. The framework copies the declarations.
// Keep both callbacks in your own module and unregister before freeing context.
enum {
    RF_BLUEPRINT_CONFIG_V1 = 1,
    RF_BP_BOOL = 1, RF_BP_INT = 2, RF_BP_FLOAT = 3, RF_BP_STRING = 4
};

typedef struct RF_BPValue {
    uint32_t type;
    int32_t number;          // bool 0/1 or signed integer
    float decimal;           // finite single-precision float
    wchar_t text[25];        // terminated UTF-16 choice
} RF_BPValue;

typedef struct RF_BPField {
    const wchar_t* key;      // exact FName in DA_ModConfig
    uint32_t type;
    uint32_t count;          // bool 0, int 2..11, float/string 2..6
    const RF_BPValue* choices; // null for bool, include the authored default
} RF_BPField;

typedef struct RF_BPProvider {
    uint32_t size;
    const wchar_t* plugin;   // exact plugin stem, e.g. PartyModMenu
    uint32_t count;
    const RF_BPField* fields;
    void* context;
    // Arrays are borrowed in declared field order. Return 1 for success.
    // Read the live object, including each type. Apply all values or none.
    int (*read)(void* context, RF_BPValue* values, uint32_t count);
    int (*apply)(void* context, const RF_BPValue* values, uint32_t count);
} RF_BPProvider;

typedef struct RF_BlueprintConfig {
    uint32_t version;
    uint32_t size;
    // Registration reads live values and replays an existing profile before
    // returning a nonzero token. Never register in DllMain or a callback.
    uint64_t (*registerProvider)(const RF_BPProvider* provider);
    int (*unregisterProvider)(uint64_t token);
} RF_BlueprintConfig;

typedef const RF_BlueprintConfig* (*RF_BlueprintConfigQuery)(uint32_t version);
const RF_BlueprintConfig* RF_GetBlueprintConfig(uint32_t version);

#ifdef __cplusplus
}
#endif
