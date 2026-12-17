# Editable Blueprint settings

## Direct Actor settings

Use this path for a content plugin you author. Keep your existing Rebirth
project and cooking workflow. One function and a sibling JSON file are enough.
The player needs reFramework and your plugin. This path uses no editor module
at runtime, provider assets, native adapter, Reunion Mod Loader, or UE4SS.

1. Start with the [ordinary Actor layout](Blueprints.md#minimal-actor).
   Put [reFramework.json](../examples/RFSettings/reFramework.json) next to
   your .uplugin. Change the id, metadata, actor asset name, and settings.
   Keep `management.type` set to `blueprint` and `settingsFunction` set to true.
2. On the concrete Actor Blueprint create a public, impure **function**
   named `RF_ApplySettings`. Give it one by-value input per setting. Use
   each setting's **id**, independent of the display label and pin order.
   Use ASCII letters, digits, and underscores, without a leading digit.
   Names must be unique ignoring case. Reserve `None` and `Applied`.
3. Wire the execution pin through Set nodes for your own variables. Refresh
   any existing UI or gameplay state from these variables. Make the graph
   safe to call repeatedly. You may return one Boolean output named
   `Applied`. Set it true on success. Leave it out for a one-way update.
4. Cook normally. Ship the manifest and plugin together. Keep approvals,
   generated settings, and loadout state out of your distribution. Enable
   the trusted plugin in Options → Mods and restart.

| Example input | Blueprint type | Value delivered |
| --- | --- | --- |
| ShowHints | Boolean | Off or On as false or true |
| Zoom | Integer | Actual slider number, initially 6 |
| Theme | String | Selected choice, initially Blue |

[Control presentation](Declarative.md#setting-controls) does not add pins.
The RFSettings example puts Zoom under **Camera > Framing** with
`"page": "Camera/Framing"`. [Nested pages](Declarative.md#nested-settings)
change where a setting appears. Keep the pin order and setting IDs stable.
Checkboxes and switches use Boolean. Radio groups, searchable choices, and
editable text use String. Use a Float pin for a fractional minimum or
step and Integer otherwise. The checker prints the expected pin types.

Use scalar pins only. Omit management rows such as Enabled and Load Order.
A missing method, unknown pin, wrong type, extra output, or invalid layout
prevents activation. The function runs on the game thread **after spawn**
and before managed lifecycle callbacks. Unreal can run BeginPlay earlier.
Initialize dependent logic inside this function or a later callback.
With `followWorld`, each replacement actor receives the current snapshot.

The [standard settings store](Declarative.md) supplies defaults, saved
values, config bindings, and resets. A successful live edit or multi-field
reset delivers one complete snapshot. Live text inputs receive the
current string, including an empty string after clearing a field.
Restart-only settings keep their
process values until relaunch. A disabled actor receives no calls after
its disable has taken effect. A false `Applied` at startup stops activation.
A false result after a live edit is logged and the committed preference
remains saved. The next live change sends the complete snapshot again.

To build the example from source, use the optional
[RFSettings editor recipe](../tools/LegacyProvider/README.md). The actor
stores the three inputs and checks the stored zoom before acknowledging.

## Original Reunion clients

[Verified Reunion clients](ReunionClients.md) start automatically.
Open **Options → Mods** and select the client to see its settings
page. No hand-written manifest or exported assets are needed.

| Original client | Live controls |
| --- | --- |
| Modded Command Menu 1.0.0-Beta | SquareMenuTrigger, ActiveIsDefault |
| Party Mod Manager 1.1.0 | MemberControl, OverrideOptions, DebugOptions, BrokenOptions |
| Get Lei'd 1.0.1 | 13 Boolean settings for leis, alternate color, and crowns |

The page uses the labels and defaults in the client's DA_ModConfig.
Select an option and confirm to apply it. Use **Reset** for one option or
**Reset All** and confirm to restore all supported defaults on that page.
Reopening the page reads the current values from the provider. A successful
edit and its reset use the same verified readback and
[storage](Profiles.md) as other Blueprint adapters. Existing matching
preferences continue to work across the transition from manual exports.

During startup the host reads two named assets from the approved plugin's
v2 IoStore archive. It checks chunk hashes and parses tagged exports in
memory. Compressed chunks use the game's own decoder when its identity can
be verified. No new DLL is loaded for compression. A missing decoder,
invalid data, or unsupported layout leaves the client available without
automatic editing. Existing manual snapshots remain a fallback for the two
original adapters. A stale saved schema blocks editing until the conflicting
preference file is backed up and moved aside.

For extra reviewed clients the host offers Boolean keys only when the
provider can read every selected key. One unsupported or stale binding
can prevent the entire settings page from registering. The provider has
no generic setter for text or numbers. Supply a typed adapter for those
controls. An unknown client's archive is never opened for automatic
settings extraction just because it appears in the inventory.

## Existing plugins and adapters

A detected plugin normally shows its [inspected defaults](Blueprints.md#read-only-legacy-settings).
A trusted native adapter can expose live controls for the subset of settings
it actually reads and applies. An inspected asset alone cannot enable editing.
This interface does not instantiate an actor or replace a loader.

## Connect a provider

For an external SDK adapter, use the manual export workflow below.

1. Install the plugin as `End/Mods/<Name>/<Name>.uplugin` without a management
   manifest. Export the original `DA_ModConfig.uasset` to
   `Win64/reFramework/Blueprints/<Name>/`. Use the exact plugin stem. A provider
   connects to this existing inventory entry. The adapter itself can be a
   separately managed native plugin.
2. Include [sdk/BlueprintConfig.h](../sdk/BlueprintConfig.h) and resolve
   `RF_GetBlueprintConfig` from the active framework DLL. Request
   `RF_BLUEPRINT_CONFIG_V1` and check the returned pointer and table size.
   All operations run synchronously on the game thread outside DllMain.
3. Wait for the real config object to become available. Register only the
   fields supported by that plugin version. Register once per owner and
   plugin. Return 0 from a callback if the object becomes unavailable.
4. Open Options → Mods → the detected plugin. Editing replaces the preview
   rows with the provider's controls, in declaration order. Reopen Options
   after a provider starts, stops, or changes worlds.
5. Unregister the token **before** destroying the callback context or the
   world that owns it. Register again against a fresh object after travel.
   Failed starts and stops of managed modules also invalidate registrations.

The adapter supplies a full typed snapshot through `read`. Fill every value,
including its type. The `apply` callback must validate the whole request
before changing anything, apply all values together, and return 1 only on
success. Read the actual object on the following readback. Keep both
callbacks in the registering module. Callback arrays are borrowed for the
duration of the call. Do not call back into registration or editing while
handling them.

For an actor-backed provider, resolve the live object and validate its
class and reflected function signatures against the current game build.
Call the plugin's supported getter and setter on the game thread. Read
back the effective value after the setter, including any author-defined
normalization. If the setter only schedules asynchronous work, leave that
field out of v1. Never cache an unchecked actor address across maps.

### Example

The following C++ fragment uses an adapter's existing `Options` object.
Its `TryRead` and `TryApply` methods are plugin-specific. The key must exist
as a Boolean in the inspected data. Store the token with the owner.

```cpp
#include "BlueprintConfig.h"

uint64_t Connect(const RF_BlueprintConfig* api, Options& owner) {
    if (!api || api->size < sizeof(*api)) return 0;
    RF_BPField field{L"ShowHints", RF_BP_BOOL, 0, nullptr};
    RF_BPProvider provider{
        sizeof(RF_BPProvider), L"ExamplePlugin", 1, &field, &owner,
        [](void* context, RF_BPValue* values, uint32_t count) -> int {
            bool enabled{};
            if (count != 1 || !static_cast<Options*>(context)->TryRead(enabled))
                return 0;
            values[0] = RF_BPValue{RF_BP_BOOL, enabled ? 1 : 0};
            return 1;
        },
        [](void* context, const RF_BPValue* values, uint32_t count) -> int {
            if (count != 1 || values[0].type != RF_BP_BOOL) return 0;
            return static_cast<Options*>(context)->TryApply(values[0].number == 1);
        }
    };
    return api->registerProvider(&provider);
}
```

## Artwork from legacy clients

For an approved, active client with an automatic settings provider,
reFramework reads the Thumbnail texture already referenced by the loaded
metadata. It shows that texture on the mod page while the reference is
valid. The mod needs no new files. This does not extract arbitrary images
from archives or enable unapproved clients. Automatic writes through the
independent legacy provider remain limited to its Boolean contract.

## Controls and persistence

| Declared type | Native control | Provider supplies |
| --- | --- | --- |
| `RF_BP_BOOL` | Checkbox | No choices. Values are 0 or 1. |
| `RF_BP_INT` | Number | 2–11 increasing integers within ±100000. |
| `RF_BP_FLOAT` | Number | 2–6 finite single-precision numbers. |
| `RF_BP_STRING` | Dropdown | 2–6 distinct nonempty strings of at most 24 UTF-16 code units. |

Declare 1–128 unique keys. The key and type must match the snapshot.
Each set of choices must include the authored default and current value.
The framework never invents a range from a single default. Native Reset
uses the inspected default. Reset All applies one complete snapshot. The
general v1 settings API exposes float dropdowns as decimal strings, while
the provider always receives floats.

The first registration reads live values without forcing defaults. After a
successful edit, the framework stores the named typed values in
`Settings/bp-<plugin>/reFramework.values` in [player settings](Profiles.md).
A previous file beside the preview remains a seed. The file includes the plugin name
and the BLAKE3-160 digest of the inspected config. The next registration
replays that profile and verifies readback. These settings follow the plugin across saves
and profiles unless the player creates an override. The adapter must
opt in only when that scope is appropriate.

Stale pages, changed live values, changed snapshots, unsafe paths, and
Vortex-owned destinations block a write. A [verified client](ReunionClients.md#get-leid-101)
may read a Vortex deployment while writing only to framework storage.
Failed readback or file replacement
triggers rollback. If restoration cannot be verified, further edits stop.
A malformed or incompatible profile stays intact and registration fails.
After updating a plugin, back up that profile and regenerate the snapshot.
Move the incompatible profile away before registering against new defaults.
The framework never rewrites the source archive or a game save.

## Verification

The source checkout's `tests/BlueprintConfigTests.cpp` uses a
disposable game layout and test callbacks. It covers registration,
reset, failed writes, rollback, profile replay in a fresh process,
ownership changes, and stale pages. For optional local validation, run
the test executable in a **new disposable** End/Binaries/Win64 tree with
two snapshot paths as arguments, Party Mod Manager first and Modded
Command Menu second. This checks real authored defaults against test
providers. It does not verify a live PMM actor, guest selection, or loader
independence. Follow the [release checks](Blueprints.md#acceptance-checks)
before claiming those behaviors.
