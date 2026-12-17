#pragma once
#include <stdint.h>
#include <wchar.h>
#ifdef __cplusplus
extern "C" {
#endif

// Game-thread snapshot. Persist identity, never the presentation index.
// Registration is metadata. Only a surface's owner may create live objects.
enum { RF_CATALOG_V1 = 1 };
typedef struct RF_Contribution {
    wchar_t identity[130];      // owner:local
    wchar_t kind[24];
    wchar_t label[29];
    wchar_t reference[193];     // opaque, never executed by the host
} RF_Contribution;

typedef struct RF_Catalog {
    uint32_t version, size;
    int (*installed)(const wchar_t* id);
    int (*active)(const wchar_t* id);
    // Returns the total, even if capacity is smaller. Null kind selects all.
    uint32_t (*list)(const wchar_t* kind, RF_Contribution* output, uint32_t capacity);
} RF_Catalog;
typedef const RF_Catalog* (*RF_CatalogQuery)(uint32_t version);
const RF_Catalog* RF_GetCatalog(uint32_t version);
#ifdef __cplusplus
}
#endif
