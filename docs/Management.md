# Manage a mod with reFramework

Install the standalone `D3DCompiler_43.dll` and matching `reFrameworkHost.exe` in
`End\Binaries\Win64` with the game closed. Preserve any existing proxy DLL.
Use a separate test install if that filename is already taken. Keep Steam
running. The framework runs standalone.

The [external library](ExternalLibrary.md) keeps opted-in packages and
player settings outside the install. Existing installations can use both
locations with distinct package IDs.

The [native UI example](NativeUI.md) registers an equipment entry from a
hot plugin. Directory changes can start previously enabled hot plugins and
stop them again without a relaunch. Plan for
a restart when switching copies or removing a startup-only dependency.

See [Compatibility](Compatibility.md) for conditional patches, the shared
package report, legacy InitializeASI adapter, and Data Object merging.

In **Options → Mods**, managed mods show an **Enabled** switch first.
A divider separates it from any settings below. A loader and its registered
settings page share one entry when their IDs match. Verified Blueprint
support starts automatically and has no separate switch.

## Reporting a bug

Choose **reFramework Settings → Create Bug Report**. Your default text
editor opens a file under the framework data folder in `Reports`. Fill in
the chapter, location, and steps. Review the file before attaching it to
your report. The current loadout can differ from the crashed session.
Crash details depend on whether the game wrote a recent crash record.
The report leaves out saves, dumps, and raw configuration files.

## Live mod settings

In free roam, hold the game's **Pause** action for 550 ms. The default
buttons are **Start** and **Esc**. A tap still pauses the game. The shortcut opens
the native Mods browser over gameplay. The world keeps moving, and Back
from the mod list returns directly to the field. The shortcut is unavailable
in combat or when the game disallows the field menu.

Rebirth decides when to accept Pause, including controller input while
another window has focus. While Mods is open, reFramework takes over
navigation on the first XInput controller and the focused game window.
Release the opening button before navigating. If reFramework cannot
verify the native action or controller input path, use **Options → Mods**.

- **Live Only** starts each visit with mods that have an editable live
  preference. A mod with a mix of live and restart settings keeps its full
  page. Restart changes still require confirmation.
- Choose **View Settings** and change **Filter** to **All Mods** to see
  other packages. Y or R switches between the two views from the list.
  The filter never changes which packages load.
- The field browser uses the running mod list and reads current settings
  from connected providers each time it opens. Open regular Options to
  rescan packages on disk.
- Use the D-pad or arrows to move, A or Enter to select and confirm, and
  B or Esc to cancel a draft or go back. In this overlay, the wheel changes
  the highlighted row, left-click confirms the highlighted selection, and
  right-click goes back. Start closes the overlay directly.
- Use the regular Options menu for profiles, load order, and library changes.
  A Blueprint needs a [live settings provider](BlueprintConfig.md) to appear
  in Live Only. Installing the original Reunion loader alone does not register
  a provider with reFramework.

## Player controls

Open **Options → Mods**. The framework tools sit above a divider. The
list below it includes installed mods and read-only entries. Press **G**,
**X** on Xbox, or **Square** on PlayStation in the list to toggle a
favorite. This also works in the field
browser. Starred entries come first, with each group in alphabetical order.
The lower-left description explains the selection. The lower-right strip
shows available actions with the game's current button icons. A read-only
page shows **Information** and has no edit or reset shortcuts.
Open **Search & Filter** or **View Settings**. Start typing in the first row
to filter the Mods list by name, author, or ID. The bar shows the number of
matches. Select × to clear the text. Back returns to the filtered list.
Choose **Filter** below the divider for Enabled, Disabled, Conflicts, or Pending
Restart. The live menu also offers Live Only.
**Clear Search & Filters** restores the full list. These controls only
change which mods appear in the browser.

Both mod search and searchable dropdowns such as Materia slots focus the
search bar automatically. Type directly or press the **right stick** or **F2**
for Steam Keyboard. Use Backspace to remove one character. Select the **×**
with the mouse, press Delete or use **X** on an Xbox controller to clear
the query without leaving search.
If needed, **Xbox button + X** also opens Steam’s desktop keyboard with
the default Steam chord. Close the keyboard before confirming the
highlighted result. Back cancels
the edit. Steam Keyboard never occupies a choice in the list.

Default starts supported mods from local installations and active external
directories, including [native plugins](#native-startup-and-updates),
Blueprints, compatible adapters, and archive sets. A saved Off takes
precedence on later launches and updates. See [automatic detection](AutomaticArchives.md)
for supported layouts and ownership checks. Highlight a mod and use R (Y / Triangle)
to toggle it. Middle-click toggles the mod under the pointer.
Enable dependencies first and disable their dependants first.
Dimmed **[Off]** rows are disabled. **[Blocked]** indicates a conflict or
missing requirement. **[Pending]** marks a change waiting for restart. Open a mod for its own settings, followed
by Enabled and any Variant selection.

### Load Order

1. Open **Load Order** to see enabled, unblocked managed mods in planned
   order, including mods hidden by search. Numbering restarts at 1 in
   each phase. The fixed sections appear in startup order, skipping empty
   phases. A single phase appears in the title. **Before Archives** runs
   first, followed by **Archives**, **After Archives**, **Game Ready**, and
   **UI Ready**. Blueprint actors and Game Ready DLLs share a section.
   Dependencies take precedence. Automatic patches follow regular
   archives. A fixed archive filename can affect asset priority.
2. With no row held, press G (X / Square) to toggle the highlighted mod
   or middle-click the mod you want to toggle. Disabled and blocked mods
   appear under **Inactive**
   without a rank. Enable dependencies first. Changes follow the same
   activation and restart rules as the Mods list. Apply or discard any
   outstanding moves before toggling.
3. **Pick Up** lifts a mod and fades the surrounding rows. A mod alone
   in its phase has no other position. Move within the range shown at the
   lower left. Use **Jump 10** for longer moves or **Position** for an exact
   rank within the phase. Locked rows show dependency limits.
   **Place** stages the move. **Undo** returns the row to its original rank.
   Drag a row with the mouse or click to lift and click again to place.
   Repeat to stage several moves.
4. With no row held, R (Y / Triangle) previews the authors' default order.
   **Review** opens a confirmation. **Cancel** keeps editing, **Discard** drops
   the draft, and **Apply Order** saves it for the next launch. Check the
   highlight before confirming. Changing archive order can change which
   assets win. Review Compatibility when mods overlap.

### Reset and restart

**Reset** (R or Y / Triangle) affects the highlighted mod setting.
**Reset All** (G or X / Square) asks before replacing
the open mod's settings. Neither changes Enabled, Load Order, or Variant.
Use the visible Cancel button to dismiss a message. On the tested
Steam 1.005 profile, Esc alone left the native message open. If a game
update prevents verification of EndMenuAPI, confirmations fall back to
the native Options selector. Reset actions stay out of the value lists.
Both use the same defaults and file checks as normal settings edits.

Restart-only edits ask before saving. **Restart pending** applies across
all MCM pages. Returning every pending value to its active value clears it.
On leaving MCM, **Later** returns to Options. **Restart Game Now** requests
a normal game close. Save progress first. The companion waits for that
process to exit, applies any requested archive deployment, and starts the
same executable with its original arguments. It never forces termination.
Without the companion, restart the game manually for settings or native
plugin changes. Archive edits need the companion.

## Author contract

Use [schema 2](Declarative.md) in a dedicated folder under the external
library's Mods directory or `End\Binaries\Win64\reFramework\Mods`.
Native packages can also use `End\Mods\MyMod`. Add a management object to
opt in. The settings array is optional on managed packages. A page can
have at most 128 rows including management controls. Keep your mod ID
stable. Do not distribute the user-generated `reFramework.state.json`.
The [active profile](Profiles.md) owns this record per source and mod ID.

```json
{
  "schema": 2,
  "id": "example.client",
  "name": "Pulse Client",
  "description": "Example plugin requiring Pulse.",
  "management": {
    "type": "native",
    "order": 5,
    "hot": true,
    "requires": ["example.pulse"],
    "conflicts": ["example.other"]
  }
}
```

References use managed IDs. The manifest priority (0–9, default 5) seeds
the order. Saved player ranks can exceed 9. Ties use the normalized ID.
Dependencies override priority. Missing prerequisites, cycles,
and conflicts block affected packages. An archive cannot require a
native plugin because game archives mount earlier. There is no automatic
activation of dependencies. Changes to order take effect at next startup.

### Optional dependency versions

If a client only supports a specific release, put the version next to
`requires` in its `management` object.

```json
{
  "type": "native",
  "requires": ["example.pulse"],
  "versions": { "example.pulse": "1.0" }
}
```

Each key must identify one required mod. Versions match the provider's
manifest string exactly, including case. A missing version or a different
value blocks the client and its dependants. Omit the key for providers
whose versions are interchangeable. Ranges and wildcards have no special
meaning. Use **Mods → Compatibility** to check blocked entries.

### Native plugins

For a proxy that also works standalone, follow the [dual-mode SDK guide](CppSDK.md#ship-one-dll-for-standalone-and-managed-use).
Use an explicit binary filename and `RF_StartDual`. Only DLLs built for
this interface can opt in.

For ordinary managed plugins, build an x64 DLL named `reFrameworkPlugin.dll` in the package folder.
For C++17, see the [single-header SDK](CppSDK.md) and [Live Client](../examples/LiveClient/LiveClient.cpp).
For direct control, use [Plugin.h](../sdk/Plugin.h) and the [Pulse example](../examples/Pulse/Pulse.cpp).
The SDK passes a versioned function table to RF_Start on the game thread.
Return 1 on success. On failure undo any partial setup and return 0.
Use RF_Stop to unsubscribe and release resources on live disable.
Keep DllMain minimal. Do not depend on a stop callback during process
shutdown. The game retains mapped modules until exit. Use distinct names
for any private dependencies shared through the Windows loader.

Only set hot to true if start, stop, and repeated activation are safe.
Otherwise omit hot and require a restart. By default startup uses the native title
list setup callback, with an Options fallback if that callback changes.
Activation order controls initialization. See [startup phases](Archives.md)
for preMount, postMount, gameReady, and uiReady plugins. Early handlers
require restarting even when the manifest requests hot loading.

### Native startup and updates

**Only install packages you trust.** Native code runs with the game's
privileges. With the game closed, install a package containing
`reFramework.json` and its declared native binary directly under
either `End/Mods/<package>/` or `End/Binaries/Win64/reFramework/Mods/<package>/`.
Use a separate folder without a .uplugin descriptor for native code
in End/Mods. A bare DLL never opts into native startup there.
Moving a native package between these two locations preserves the switch
and load order by ID. Keep only one copy.
In the Default profile the next launch
starts it automatically. Replace the package while the game is closed to
update it. Keep the same mod ID to preserve the player's switch and order.
An explicit Off stays off across updates. Other profiles start empty.

The loader resolves declared dependencies and phases before startup. Missing
requirements, conflicts, and cycles block affected entries. Safe Mode skips
managed plugins. A file check at load time guards against a change during
startup. It does not authenticate publishers. A new build can keep the same
SDK contract without being listed in a framework release.

Set `"autoStart": false` inside native or Blueprint `management` to require manual
activation and per-build review.
For those packages, check the source after an update, then disable and
re-enable the mod. Legacy discovery keeps its own compatibility rules.
A DLL filename alone never authorizes a new plugin.

Vortex can deploy a management-only loader and its manifest as hard links
from the same package. The framework verifies both links and writes the
switch to the player profile. Partial or ambiguous deployments stay read-only.

### Archive packages

See [Palette](../examples/Palette/reFramework.json). Supply your own
assets. For a single package place one PAK, optionally accompanied by
matching .utoc and .ucas files, in `Packages`. With variants supply
2–6 lowercase IDs of up to 24 letters, digits, underscores, or hyphens.
Each subfolder contains one complete set.

```text
Palette/
  reFramework.json
  Packages/
    dawn/Palette.pak
    dusk/Palette.pak
```

The Default profile loads new local packages directly on the first launch.
The first variant is the initial selection. The game mounts each deployed
archive once. Changing a variant requires restarting. The companion stages hardlinks or verified copies under
End outside the game's scan path and replaces only its own checked
`End\Content\Paks\~reFramework` directory after exit. Previous deployments
remain under `End\reFramework-backup-*` for recovery and can consume disk
space. Disable a package and allow deployment to complete before removing
its manifest. A failed deployment requires checking the original packages
and previous deployment before restarting.

The manager rejects redirected directories and symbolic links, duplicate stems, or IoStore
container IDs in managed and existing Paks or End/Mods content, incomplete
sets, and unexpected files in its deployment. It leaves retroFITS ownership
and existing external loaders alone. [Data Object profiles](CookedMerge.md) merge selected tables before
deployment. Other asset-level conflicts can still require manual patches. Staged names encode planned order.
Use management.preserveName for archives that need their original filenames
within the deployment folder. Keep packs that require a specific directory
in their native location and avoid deploying a second copy. Load order alone
cannot merge changes to the same Data Object. External loose PAK and plugin inventory remains read-only.
