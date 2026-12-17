#pragma once
#include <stdint.h>
#include <wchar.h>
#ifdef __cplusplus
extern "C" {
#endif

// Query on the game thread. Register from RF_Start. Each item ID is
// local to the owner and surface. All strings are copied during attach.
enum { RF_LISTS_V1=1, RF_LIST_MAX=256 };
enum { RF_EQUIPMENT_LIST=1, RF_PARTY_LIST=2, RF_APPEARANCE_LIST=3 };
enum { RF_ITEM_DISABLED=1, RF_ITEM_SELECTED=2, RF_ITEM_NEW=4 };
enum { RF_KEEP_OPEN=0, RF_SELECT_ITEM=1, RF_CLOSE_LIST=2 };
typedef struct RF_ListItem {
    const wchar_t* id;
    const wchar_t* title;
    const wchar_t* value;
    const wchar_t* help;
    uint32_t flags;
    uint32_t members; // zero for all members, otherwise bit N means member N
} RF_ListItem;

// The selection marker is local UI state. The owner applies gameplay changes.
// A select result clears only this provider's other selection for that member.
typedef int (*RF_ListPick)(void* user, int member, const wchar_t* id);
typedef struct RF_ListSpec {
    uint32_t size, surface;
    const RF_ListItem* items;
    uint32_t count;
    RF_ListPick pick;
    void* user;
} RF_ListSpec;

typedef struct RF_Lists {
    uint32_t version, size;
    uint64_t (*attach)(const RF_ListSpec* spec);
    int (*replace)(uint64_t token, const RF_ListItem* items, uint32_t count);
    int (*detach)(uint64_t token);
} RF_Lists;
typedef const RF_Lists* (*RF_ListsQuery)(uint32_t version);
const RF_Lists* RF_GetLists(uint32_t version);
#ifdef __cplusplus
}
#endif
