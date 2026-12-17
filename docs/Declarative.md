# Declarative mod integration

Choose the smallest integration your mod needs. The framework supplies
Options → Mods, native controls, and persistence.
Your mod supplies the behavior. The examples exercise settings and client
state only. They do not modify the game's camera or map.

For optional enable/disable, load order, archive variants, and native plugin
activation, see [Mod management](Management.md). Ordinary PAK and IoStore mods
can use [automatic archive management](AutomaticArchives.md).

## Where to install

An [external library](ExternalLibrary.md) can supply both schema versions.
Place the manifest and package files in Library\Mods\MyMod. See [Profiles](Profiles.md)
for player-owned settings. The following layouts remain available.

| Location under the game folder | What reFramework does |
| --- | --- |
| `End\Binaries\Win64\reFramework\Mods\MyMod\reFramework.json` | One configurable page |
| `End\Mods\MyMod\reFramework.json` | One page beside an existing plugin or its configuration |
| `End\Mods\MyMod\MyMod.uplugin` alone | One read-only plugin entry |
| `End\Content\Paks\~mods\MyMod_P.pak` | One archive entry including matching IoStore companions, controllable when early startup and ownership checks pass |

Discovery is shallow. A plugin manifest takes precedence over the
inventory entry. Read-only rows describe files on disk, not runtime load
status. Nothing mounts, renames, enables, or disables those files. Discovery
skips linked mod directories and archive roots. No dependency on an
external loader is introduced. A plugin may still need its own loader.

Use one unique ID per mod, stable across updates. The original
`reFramework\Mods\MyMod\settings.json` remains supported. If both
manifests exist, `reFramework.json` wins. Keep the old ID, field IDs,
types, and choices when migrating. Without explicit bindings the new page
reads existing `values.json` as a seed and saves under [player settings](Profiles.md).
Move existing values deliberately if
switching to a different file. Never replace player configuration with
example data during an update.

## Short manifests

The development build accepts a shorter form of schema 2. Keep the same
`reFramework.json` filename and a stable mod ID. For a setting accessed
through the SDK, this is enough to create a native page and store a value.

```json
{ "id": "example.quickCamera", "settings": [{ "id": "showGuide", "default": true }] }
```

If your mod already reads an INI, put the manifest beside that file in a
supported mod folder. Declare the filename and common section once.

```json
{
  "id": "example.quickCamera",
  "icon": "camera",
  "config": { "file": "Camera.ini", "section": "Camera" },
  "settings": [
    { "id": "showGuide", "key": "Guide", "default": true },
    { "id": "zoom", "default": 5, "min": 0, "max": 10 },
    { "id": "lens", "default": "Standard", "choices": ["Standard", "Wide"] }
  ]
}
```

In [QuickCamera](../examples/QuickCamera), changing Show Guide updates
`Guide` under `[Camera]` and preserves the existing numeric boolean style.
The other settings use their IDs as keys. The mod continues reading its
file. A restart is the default. Use `"apply": "live"` on a field only if
the mod already handles changes at runtime.

[QuickHUD](../examples/QuickHUD) shows JSON. Set `config.file` to a sibling
JSON filename. Omit `section` for root keys or specify one common object.
A field can override `section` or set `key`. INI always requires a section.
Use either this shorthand or the full per-field `binding` form on a page.
Both paths share the same [file rules](#file-bindings), including where
the player copy goes for external libraries.

| Default and options | Inferred control |
| --- | --- |
| Boolean | Toggle |
| Integer with `min` and `max` | Slider, step defaults to 1, up to ten intervals |
| String with 2–128 `choices` | Dropdown |

### Setting controls

The [Setting Controls example](../examples/SettingControls/reFramework.json)
is a standalone page. Copy its folder into reFramework/Mods for a trial.
The demo saves preferences only. To adapt a row, keep your current id and
binding. Choose a presentation with `control` and keep the stored type.

| Value | Optional control | Behavior |
| --- | --- | --- |
| Boolean | `checkbox`, `switch` | Confirm changes the value immediately or opens the existing restart prompt. Omit the control for the usual Off/On list. |
| String and 2–6 choices | `radio` | All options appear inline. Confirm a row to select it exclusively. Focus alone never changes it. |
| String and 2–128 choices | `search` | Filter by a case-insensitive substring or browse results. Save the original choice string. |
| Integer or decimal with min and max | `number` | Type a value or use Increase and Decrease, then Save. |
| Integer or decimal with min and max | `slider` | Move one step at a time. The ten-segment native gauge scales to the range. |
| String with no choices | `text` | Edit a single line of up to 24 characters, including an empty string. |

Use numeric values between -100000 and 100000, with up to four decimal
places. The positive step must divide the range exactly. The default must
lie on a step. Explicit numeric controls allow up to 1000 intervals.
Integer sliders without a control retain the legacy ten-interval limit.
Use a dot for decimals. Avoid line breaks, a leading dollar sign, angle
brackets, and surrogate pairs in editable text. For INI values, avoid
leading and trailing spaces, semicolons, and hash signs.

Physical typing is always available while editing. The first printable
key replaces the previous text. Backspace edits the current value.
**Steam Keyboard** requests the floating keyboard first. If Steam declines,
reFramework asks the Steam desktop client to open its keyboard. The draft
stays open for physical typing if neither opens. Mods need no Steam SDK.

For searchable lists the keyboard is a footer shortcut (right stick or F2).
For text and number fields it is an action in the editor. Search filters
choices as you type. The focused search bar above the dropdown shows the
query and match count. Close the keyboard, then choose a result or Save
to commit. Back cancels.

Long lists scroll inside the native dropdown. Left and Right jump six
choices at a time. Filtering preserves the original values and Back
returns to the setting without saving.

Give adjacent rows the same `group` label (up to 32 characters) for a
collapsible section. Reserve `section` for config bindings. To show a row
only with a particular earlier value, add
`"visibleWhen": { "cameraMode": "Custom" }`. Use one exact ID and a valid
Boolean, number, or fixed choice. Hidden parents hide their descendants.
Conditions use saved values, even when a restart is pending. Hiding and
folding preserve values. Reset All includes hidden settings.

### Nested settings

Set `page` on each setting to a slash-separated path. Settings sharing a
path share a submenu. Keep the same setting IDs and bindings when moving
rows. A Blueprint with `settingsFunction` receives the same pins in the
same order. See the [Blueprint example](../examples/RFSettings/reFramework.json).

```json
{
  "id": "example.camera",
  "settings": [
    {"id":"enabled","default":true},
    {"id":"zoom","page":"Camera/Framing","min":1,"max":10,"default":5},
    {"id":"invert","page":"Camera/Controls","default":false}
  ]
}
```

Use up to six nonempty segments of at most 32 characters each and 160
characters total. Links appear at the first eligible setting. Back cancels
an edit first, then returns one level at a time. Reset All includes hidden
and folded settings under the current path. At the root it covers the
whole manifest. Existing mod-wide limits still apply. The [native SDK](CppSDK.md#dynamic-pages)
can also generate a page when the player opens it.

### Artwork

Add `"banner": true` at page level and a sibling banner.png. For a
different image while a setting has focus, add `"preview": "zoom.png"`
to that row. Filenames support letters A–Z, digits, underscores, and
hyphens with a lowercase .png extension, up to 48 characters total.
Use an 8-bit RGB or RGBA PNG up to 512 KiB, either 512 × 160, 1024 × 320,
or square from 64 to 512 pixels. Missing previews fall back to the banner
or the ordinary text header. Run the author checker in package mode to
check declared files. No file paths, remote URLs, or executable actions
are accepted from the manifest.

### Stable IDs and labels

Keep the mod ID, field IDs, and defaults explicit. Names and labels derive
from IDs. The page description and field help have plain fallbacks.
Supply any of `name`, `description`, `author`, `version`, `icon`, `label`,
or `help` where useful. Field labels and help belong inside the setting.
For older releases use the full example below. Legacy schema 1 is unchanged.

For display details on a PAK alone, use [archive metadata](AutomaticArchives.md#optional-archive-metadata).
A folder-level manifest reserves the folder for explicit integration.

## A page without a DLL

Save this UTF-8 document as `reFramework.json` in your own mod folder.
The mod can continue reading its INI at startup.

```json
{
  "schema": 2,
  "id": "author.camera",
  "name": "Camera Guide",
  "description": "Choose whether to display framing guides.",
  "version": "1.0",
  "author": "Example",
  "icon": "camera",
  "capabilities": ["restart"],
  "settings": [
    {
      "id": "guide",
      "label": "Framing Guide",
      "help": "Show framing guides when the camera opens.",
      "type": "toggle",
      "default": true,
      "apply": "restart",
      "binding": {
        "format": "ini",
        "file": "Camera.ini",
        "section": "Camera",
        "key": "Guide"
      }
    }
  ]
}
```

Use the field limits, icons, optional banner, and control types in
[the registry guide](Registry.md). For a settings page, supply an ID and a nonempty
settings array. Include name and description for older builds.
Capabilities are inferred from settings. If listed, they must match the
policies used on the page. Unsupported policies and per-setting variant
declarations are rejected. Declare archive variants under management. Install or update manifests with the game closed.

### Policies

* `restart` is the default. A native prompt starts on Cancel. Save for Next
  Launch writes the configured file immediately. The MCM displays the
  pending value while the SDK keeps returning the running value. Selecting
  that running value again clears the pending change. The game is never
  closed automatically. Use this policy for settings the mod reads at startup.
* `live` writes immediately and notifies subscribed clients after success.
  Only choose this when the mod can act on a callback or independently
  reload its file. A file watcher can see all saved keys, including pending
  ones. It must respect per-setting policies.
* Restore Default and Restore All Defaults use the same policies. A mixed
  reset asks for confirmation and publishes the complete saved state before
  notifying listeners about changed live fields. Cancel and failed saves
  do not emit events.

### File bindings

A page owns **one configuration file** so a reset can replace it atomically.
Use a sibling filename in the manifest. For external packages that file
seeds the player's copy until its first save.
Use the same filename on every mapped field. Omit all bindings for flat
`values.json` keys named after field IDs. Absolute paths, subdirectories,
parent traversal, and manifest targets are unsupported. Keep manifests and
configuration files within 64 KiB each. Use valid UTF-8.

* INI uses a section and key, matched case-insensitively. Use plain
  `Key=Value` lines. Toggle values can be true/false or 1/0. Sliders use
  integer or dot-decimal values on an allowed step. For example, 0.50
  matches 0.5. An empty value such as `Key=` is valid for editable
  text. Dropdowns use unquoted labels. Avoid duplicate sections or
  keys. Comments and unrelated lines survive edits. This format is for
  ordinary mod INIs, not Unreal's layered array and override syntax.
* JSON uses a case-sensitive key at the root or inside one optional
  `section` object. Store booleans, numbers, and strings using the field's
  native type. Unknown members survive normal edits. The Windows JSON
  runtime reserializes the file and uses double-precision numbers. Avoid
  precision-sensitive data, comments, and duplicate properties.

A missing key starts at its manifest default. Invalid types, duplicate
targets, or conflicting IDs disable the affected page. A save rechecks the
field definitions and known on-disk values. If they changed, reopen Options.
Diagnostics are in `%TEMP%\reFramework-Settings-<pid>.log`.

## Native SDK

Start with the [single-header C++ guide](CppSDK.md) for optional detection,
fallback reads, live callbacks, and managed plugin lifecycle. The explicit
API below remains available.

Use the versioned table in `sdk/reFramework.h` or include the C++17 helper
`sdk/reFramework.hpp`. The framework exports `RF_GetAPI` from the prototype
DLL. Pass the already loaded provider handle. Detect absence gracefully.
Run on the game thread after startup, outside DllMain. Reads work before the
first Options visit.

```cpp
auto api = rf::Connect(GetModuleHandleW(L"D3DCompiler_43.dll"));
auto fov = rf::Read<int>(api, L"example.beacon", L"fov").value_or(90);
```

Read a bool, int, or std::wstring. A missing or mistyped value returns
an empty optional. The C interface copies into caller-owned storage.
Subscribe by mod ID and retain the token. A zero token means registration
failed. Call unsubscribe before unloading or destroying the callback
context. Callbacks run synchronously on the menu thread. Copy borrowed
arguments if needed and keep callbacks short.

The kit includes `examples/Native/BeaconClient.h` and the two headers.
The client reads before Options, accepts live changes, and disconnects.
It illustrates integration into an existing native mod. Standalone clients supply their own loader.
Managed native plugins can use RF_PLUGIN or implement the Plugin.h exports directly.

## Verification

1. Use the isolated Steam 1.005 title Options path. Install Beacon under
   the framework's Mods folder and Compass under End/Mods. Use only one
   copy of each. Keep the five schema 1 examples installed.
2. Turn Framing Guide off. Preview 95 from 90 and cancel. Check Guide=false
   and FOV=90 in Beacon.ini. Confirm 95 and reopen Options. Verify the
   pending label, the inline comment, and the unrelated Lens key.
3. Change Compass from Gold to White. Check markers.color and verify that
   markers.size and language survive.
4. Restart, return to Options, and check for 95 without a pending label.
   Restore defaults, check the restart warning, and return to stock Camera.
5. Run TestBatch.cmd for isolated archive/plugin fixtures, the SDK client,
   event delivery, malformed bindings, schema 1 compatibility, and a fresh
   process reading the built DLL before a menu visit.

### Steam 1.005 test record

The first title session used DLL `F261E2BF` (SHA-256 prefix). Seven pages
appeared. Cancelling preserved 90 and confirming saved 95. Reopening Options
kept 95 pending. Compass saved White while preserving size and language.

The restart used DLL `C0D81614C2687A5CE3D963F0F97E47F216F8AEE2ACBF9574D3C1B1C030134404`
with a length limit for inventory labels. The live toggle persisted,
95 was active, and the pending label cleared. A confirmed mixed reset
restored Guide=true and FOV=90. Compass restored Blue and preserved its
sibling data. The legacy sample cancelled an edit and stock Camera was
reachable afterward. No changes to the 52 tracked live save and config
files were detected in either session.

The Windows tests exercised loose archive sets, bare plugins, live SDK
callbacks, and a new client process reading the final DLL. The title runs
used example configurations. No third-party gameplay module or controller
was required. Steam 1.004 remains a finalization check.
