# Native settings in C++17

Copy [reFramework.hpp](../sdk/reFramework.hpp) into your Windows x64 project.
That one file contains the versioned settings API and the C++ helpers.
No import library, linker changes, or extra runtime are required. Use the
[short manifest](Declarative.md#short-manifests) to declare the page.

## Ship one DLL for standalone and managed use

Use [DualMode.h](../sdk/DualMode.h) with `Archives.h` and `SettingsPage.h`.
Include `windows.h` first. Put the DLL and `reFramework.json` together
in a dedicated folder such as `End/Mods/Example/`. Keep Unreal plugins in separate folders.

```json
{
  "schema": 2,
  "id": "example.dual",
  "name": "Example Loader",
  "description": "Prepares installed mod packs before mounting.",
  "management": {
    "type": "native", "phase": "preMount",
    "adapter": "dualMode", "binary": "D3DCompiler_43.dll"
  }
}
```

Keep the existing proxy exports and forwarding required for standalone
use. In the process attach branch of DllMain check `RF_IsStandalone(self)`.
Only start the standalone path beside the executable. A nested copy should
record its module handle and await the exported entry point. Avoid loading
other modules or waiting during process attach.

```cpp
#include <windows.h>
#include "DualMode.h"

// Implement this with your own static descriptors and callbacks.
bool StartManaged(const RF_Archives*, RF_RegisterPage);

extern "C" __declspec(dllexport) int RF_StartDual(const RF_DualHost* host) {
    if (!host || host->version != RF_DUAL_V1 || host->size < sizeof(*host))
        return 0;
    return StartManaged(host->archives, host->registerPage) ? 1 : 0;
}
```

An installed native package starts automatically in the Default profile. Set
`"autoStart": false` in `management` for manual activation and approval of
each changed build. See [startup and updates](Management.md#native-startup-and-updates).

The host checks the enabled package against this launch’s file snapshot and loads the
declared file by absolute path before the first archive mount. Use a single
filename with a 1–64 character ASCII stem (letters, digits, underscores, or
hyphens) and a .dll extension. Paths, device names, and hot activation are
unsupported. Use `host->module` for optional host exports. Looking up a DLL
by basename is ambiguous when both modules share a name.

The context is borrowed for the call. Register archive handlers with
`host->archives->add` during startup. The host already owns the mount routes.
Optionally call `host->registerPage` once with a static page whose ID matches
the manifest. Its settings appear separately from the activation entry.
This callback works during RF_StartDual even after initial discovery.
A failed start rolls back new pages and handlers. Undo any other partial
work before returning 0. The DLL remains resident until exit.

Test both placements with identical bytes. Ship the nested package without
the framework, approval state, or a second DLL. Users can extract the DLL
alone for standalone use. Never activate both modes in one process.

## Register a page from a process-lifetime module

Use [SettingsPage.h](../sdk/SettingsPage.h) when a native module already
owns its settings and needs to persist them itself. The host supplies the
editor, validates choice indices, and publishes successful changes through
the existing RF_API. Manifest pages and RF_GetAPI version 1 are unchanged.

Import RF_RegisterSettingsPage from the matched host or resolve that export
as RF_RegisterPage. Call once at startup before the first discovery pass.
Registration only checks and retains immutable static descriptors. It does
not call the read or save functions during registration. The module, its
strings, and callbacks must remain loaded until process exit. Use a manifest
for a hot-reloadable plugin. Registration returns zero for invalid, duplicate,
or late requests. Serialize registration with startup and discovery.

```cpp
#include "SettingsPage.h"

static const wchar_t* const states[] = {L"Off", L"On"};
static const RF_PageField fields[] = {
    {L"guide", L"Show Guide", L"Display the guide.", RF_PAGE_TOGGLE, states, 2, 1}
};
static int guide = 1; // Session-only example
static const RF_SettingsPage page = {
    sizeof(RF_SettingsPage), RF_SETTINGS_PAGE_V1, L"example.guide", L"Guide",
    L"Guide preferences.", L"Example", L"1.0", L"ui", fields, 1, 1,
    [](int* out, uint32_t) { out[0] = guide; return 1; },
    [](const int* before, const int* after, uint32_t) {
        if (guide != before[0]) return 0;
        guide = after[0];
        return 1;
    }
};
// During startup, check RF_RegisterSettingsPage(&page) for success.
```

The host prefixes page IDs with @. Read the example through RF_API as
`@example.guide` and `guide`. IDs use ASCII letters, digits, dots, underscores,
and hyphens, up to 40 characters. The framework and compatibility IDs are
reserved. Up to 64 pages can register. A page has 1 to 128 fields with 2 to 16
choices each. Choice labels are at most 24 UTF-16 units. All indices start at
zero. Use two choices for toggles. Dropdowns publish the selected string.

List preferences first. The read callback fills their saved indices at
discovery. The save callback receives the whole previous and proposed
preference arrays, including on Reset All. Validate stale values and commit
atomically. Return zero to reject without publishing. RF_PAGE_RESTART keeps
the prior active value until restart. Callbacks are synchronous. Never throw,
retain borrowed buffers, or reenter discovery.

Actions follow preferences and are excluded from resets and RF_API reads.
Their callback receives -1 for a query or the selected choice for an edit.
Return the displayed choice index or -1 on failure. Optionally write updated
help into the supplied buffer. Set bit i of folderMask to request a folder
before choice i, or immediateMask to skip its restart confirmation.
RF_PAGE_TITLE_LAST hides the final action choice outside the title menu.

## Add optional support to an existing DLL

Keep the mod's loader and call the helper from its game-thread startup
function outside `DllMain`. Use the mod ID and setting keys from the manifest.

```cpp
#include "reFramework.hpp"

void Configure() {
    rf::Mod mod("example.optional");
    int detail = mod.Get("detail", 3);
    // Pass detail to the mod's usual initialization code.
}
```

The [Optional Client](../examples/OptionalClient/OptionalClient.cpp) uses
this pattern in an existing `InitializeASI` entry point. Its fallback is 3.
With the [example manifest](../examples/OptionalClient/reFramework.json)
installed, the default is 6. A saved choice wins. The example writes the
result to the Windows debugger.

- The constructor checks already loaded `reFramework.dll` and
  `D3DCompiler_43.dll` beside the game, in that order. It never loads a
  provider. Construct after the provider has initialized. If you already
  have its handle, pass `rf::Connect(handle)` as the second argument.
- `Connected()` reports a compatible provider. It cannot tell whether the
  mod has a settings page. Missing providers, pages, keys, and mismatched
  types return your fallback. Use the mod's existing configuration value
  as the fallback to preserve standalone behavior.
- Use `bool` for toggles, checkboxes, and switches. Use `int` for integer
  ranges and `float` or `double` for fractional ranges. V1 transports
  decimals using invariant text in RF_STRING. The C++ wrapper validates
  the entire value. Read text and single selections with `std::string` (UTF-8)
  or `std::wstring`. String literal fallbacks return owned
  strings. The slider value is the actual number. Restart settings expose
  the running value until a fresh launch.
- Standalone mods keep their own loading mechanism. To try the sample
  using the framework's [optional ASI adapter](Compatibility.md), install
  the example manifest with `plugin.asi`. Omit the management block if
  your loader already starts the mod. Never load the same DLL twice.

## Build a managed plugin

[Live Client](../examples/LiveClient/LiveClient.cpp) uses the host passed
to it. Its [manifest](../examples/LiveClient/reFramework.json) declares a
live toggle and opts into hot activation.

```cpp
#include "reFramework.hpp"

class Hints {
    bool enabled{};
public:
    bool Start(rf::Mod& mod) {
        enabled = mod.Get("hints", false);
        return mod.Watch<bool>("hints", [this](bool on) { enabled = on; });
    }
    void Stop() noexcept { enabled = false; }
};

RF_PLUGIN("example.live", Hints)
```

Use the macro once in one source file. It supplies the existing `RF_Start`
and `RF_Stop` exports. Each activation creates a fresh client. Returning
false or throwing during Start rolls back subscriptions and calls Stop
before destroying the client. Keep Stop safe after partial initialization.
The framework may keep a stopped DLL mapped and may exit without calling Stop.

### Subscription lifetime

- Read the initial state with Get. Watch listens for subsequent live
  updates to the named key. It returns false for a missing or mistyped
  field or a failed subscription. A page can mix live and restart fields.
  Only fields marked `"apply": "live"` send notifications.
- Callbacks run synchronously on the game thread. Keep them short and
  avoid throwing. `mod.Clear()` unsubscribes all callbacks for this client,
  including when called inside a callback.
- Managed plugins retain the client until stop and remove subscriptions
  before calling the mod's Stop. Independent DLLs must own the Mod for
  as long as they want updates and destroy it on the game thread before
  unloading the DLL or provider. Avoid globals that run this cleanup
  during loader teardown.
- Existing `rf::Read`, the C API, and the [explicit plugin interface](Management.md#native-plugins)
  remain supported. Use those interfaces for custom lifecycle needs.
  The macro targets ordinary settings plugins. Early archive handlers
  and shared UI extensions have separate SDKs.

## Try the examples

Run `TestBatch.cmd` or compile from the repository root using an x64
Visual Studio developer prompt and a writable build directory.

```bat
cl /std:c++17 /EHsc /LD /Isdk examples\OptionalClient\OptionalClient.cpp /link /OUT:build\OptionalClient.asi
cl /std:c++17 /EHsc /LD /Isdk examples\LiveClient\LiveClient.cpp /link /OUT:build\LiveClient.dll
```

The batch produces the normal binaries under `build\SdkSamples`. Copy
`OptionalClient.asi` as `plugin.asi` and `LiveClient.dll` as
`reFrameworkPlugin.dll`, each in a separate folder with its own example
manifest under `End\Binaries\Win64\reFramework\Mods`. The batch also builds
instrumented test copies under the loader filenames. Use the normal
binaries for distribution. Never ship test state, approvals, or player data.

Check the installed examples in **Options → Mods**. ASI toggles need a restart.
Toggle Hints while Live Client is active, disable the plugin and enable it
again. Inspect the debugger for the initial value, each live change, and stop.

## Registered page controls

In [SettingsPage.h](../sdk/SettingsPage.h) combine RF_PAGE_TOGGLE with
RF_PAGE_CHECKBOX or RF_PAGE_SWITCH. Combine RF_PAGE_DROPDOWN with
RF_PAGE_RADIO for two to six mutually exclusive rows. Add
`RF_PAGE_CONFIRM_NONDEFAULT` to a preference to ask before saving a
different, nondefault value. Cancel leaves the original value intact.
Reset All keeps its single confirmation. For a one-press action, use
RF_PAGE_DROPDOWN | RF_PAGE_BUTTON on an action row with one label,
count 1, and initial 0. Return 0 on success. A query with -1 must have
no side effects. Perform the action only when invoked with 0. Reset All
does not run actions. Descriptor sizes and existing flags are unchanged.

## Dynamic pages

For a searchable dropdown with icons, create an `RF_IconSearchRow`.
Set `base.kind` to `RF_NODE_ICON_SEARCH` and fill the other base fields
as for `RF_NODE_SEARCH`. Supply one entry per choice in `icons`, either
a [native key](NativeIcons.md) such as `native:U_Icon_Materia_Green` or
`nullptr`. Call `emit(context, &row.base)`. The host copies labels and keys
and preserves their original indices when filtering. Use this extension
only with a host supporting it.

Keep your static V1 page. To add a branch, embed a copy as the first member of
[`RF_SettingsPageV2`](../sdk/SettingsPage.h), set the base size to
`sizeof(RF_SettingsPageV2)` and its version to `RF_SETTINGS_PAGE_V2`.
Pass `&descriptor.base` to your usual registration function. All descriptors
must live for the process. A client supporting older hosts may try its original
V1 page if V2 registration fails.

- `describe` receives an empty path at the branch root, then slash-separated
  row IDs. Emit links with zero choices. Give each sibling a unique stable
  ASCII ID of 1-64 letters, digits, dots, hyphens, or underscores. Each row
  is copied before emit returns. Stop if it returns zero. Limit the branch
  to eight levels including its root and 512 rows per page. Empty or invalid
  pages leave the previous page available.
- Emit a checkbox with two choices, a dropdown, slider, or searchable
  list with 2–512 choices. Pass the default, saved, and active
  zero-based indices. Labels and choices allow 64 characters, help allows 160.
  Return RF_TREE_OK and add RF_TREE_RESET only for pages supporting Reset All.
- `change` receives the path, field ID, and new index. Index -1 restores
  inheritance. A null ID requests a reset of just that subtree. Validate
  against the displayed options, save atomically, and return 1 on success.
  The editor asks for the page again. Keep IDs and choice ordering stable
  during an edit. The provider owns persistence and application.
- Omit `pending` for live changes. Otherwise it reports whether this branch
  has any saved changes awaiting restart, even after leaving the branch.
  Keep this callback cheap. Callbacks run synchronously on the menu thread
  and must not throw. Root Reset All still applies to V1 preferences only.
  Generated rows stay out of the V1 read and subscription interfaces.

### Native row icons and mixed live settings

Wrap the V2 page in `RF_StyledSettingsPage`, set `base.base.size` to
`sizeof(RF_StyledSettingsPage)`, and register `&page.base.base`. Keep the
V2 version. If the host declines, retry with the original V2 descriptor
and its original size.

The host calls `style(path, id, out)` during row emission. Set `out->icon`
to a native catalog key such as `L"native:U_Icon_PhysicalAttack"` for a
label icon. The string must survive until emission returns. Set
`RF_ROW_DIVIDER_BEFORE` in `out->flags` for a line above a row without
adding a navigation stop. Use `RF_ROW_SWITCH` on `RF_NODE_CHECK` for a
one-press On/Off switch. On a page with a `pending` callback, use
`RF_ROW_LIVE` for values your change callback applies immediately. Report
identical saved and active indices for those values, including after resets.
Leave link rows and restart-only values without the live flag.
