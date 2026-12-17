# External mod directories

Use this layout to keep downloaded packages and your own settings outside
the game. Vortex is optional. Use a dedicated folder separate from the
game, Vortex staging, and any shared retroFITS folders.

## Set up

1. Close Rebirth. Extract the external bundle to a permanent location.
   Move its Library folder to any local drive if desired. Each included
   example is optional. Remove duplicate examples before the first launch.
2. Copy the two files from Win64 into the game's End\Binaries\Win64.
   Preserve an unrelated D3DCompiler_43.dll if present. Resolve the proxy
   conflict before installing. Keep the DLL and companion on the same build.
3. Open **Options → Mods → reFramework Settings**.
   Select **Add External Mod Directory**. Choose a trusted empty folder or the
   library containing `Mods`. Select its parent if you are already inside
   `Mods`. Confirm to create missing folders and save the new selection.
   Cancel the browser or the in-game confirmation to leave the list alone.
4. Go back one level. Compatible pages appear immediately. Pulse starts automatically in Default.
   Its settings live under
   `Settings\mod-example.pulse`. Follow the restart prompt if shown.

## Switching loadouts

The list starts empty. The first directory starts enabled. Configure up
to 64 independent directories. With external mods on, choose **Add Disabled**
to park an alternate build or **Add and Enable** to scan and use it now.
While paused, additions are remembered for the next resume.
Select a numbered row to see the full path and choose an action.

| Action | Effect |
| --- | --- |
| Enable or Disable | Change just this directory. Keep the other directories as configured. |
| Use Only This Directory | Turn on external mods and select this directory alone. Local installations stay available. |
| Enable External Mods → Off | Pause all directories together, preserving each individual choice. |
| Change Directory | Replace the path in this slot and retain its on/off choice. |
| Remove Directory | Forget this entry. Leave the old folder and all player files intact. |

For example, enable Shared and Stable together. Add Experimental, disable
Stable, then enable Experimental. **Use Only This Directory**
also disables Shared. Directory order never sets mod priority. Use
**Options → Mods → Load Order** for the combined list.

Adding or enabling a folder rebuilds the MCM list and its native
scrollbar. Enabling a directory lets supported mods in it start by
default, including future updates. Hot plugins can start immediately
when their dependencies are active. Disabling a directory stops its hot
plugins in reverse dependency order. Do not edit managed state by hand
or use an untrusted directory. This is a plugin loader, not a sandbox.

A startup-only plugin or archive can be pending alongside live pages.
If a switch would remove an active startup-only plugin, a mounted archive,
or replace a running plugin with a different copy, the whole switch
waits for exit. Finish pending switches before editing package management.
Reverting to the current list cancels a staged switch. Allow the companion
to complete deployment before relaunching. Files dropped into a folder
later are not watched continuously.

Windows uses the system folder picker. On Wine/Proton the prototype tries
KDialog or Zenity and then the Wine shell picker when the native tool is
unavailable. Linux integration still needs a real Proton test. Use paths
as seen inside the game prefix for manual configuration.

## Optional pre-launch configuration

With the game closed, put one absolute UTF-8 library path on a single line
in `reFramework.library.txt` beside the executable. The existing PowerShell
helper can do this for an existing library. It preserves an existing file.
Default reads this seed until its first directory edit, then uses a
versioned list in the [loadout profile](Profiles.md). Further changes
to the seed have no effect once a profile list exists. Keep the DLL
and host together when updating.

```powershell
.\Set-Library.ps1 -Win64 'E:\Games\Rebirth\End\Binaries\Win64' -Library 'D:\Rebirth Library'
```

```text
D:\Rebirth Library\
  Mods\
    Pulse\
      reFramework.json
      reFrameworkPlugin.dll
  Settings\
    mod-example.pulse\
      reFramework.state.json  (legacy seed only)
      values.json             (legacy seed only)
```

Use separate, non-nested local folders outside the game installation. No relative
paths, environment-variable expansion, network shares, directory junctions,
or symlinks. A missing or invalid pointer leaves the existing in-game
layouts available. Discovery is one package folder deep. Both manifest
schemas work. [Automatic discovery](AutomaticArchives.md) also accepts
unpacked PAK and IoStore sets under Mods. They start enabled in Default. Use a
[manifest](Management.md) for dependencies and variants.

## Updates and ownership

- The library is additive. Existing local layouts retain their original
  package paths. Duplicate IDs in active roots are
  reported on the settings page and skipped together. A proposed switch
  with duplicate IDs is blocked. Disable one source before enabling the
  other. Each library keeps separate management settings and explicit
  file bindings. Automatic settings are shared by ID across libraries.
- External settings follow the normalized manifest ID, independent of the
  folder name. The package's INI or JSON is a seed until the first save.
  Once a player copy exists, edits and resets affect only that file. The
  package's management state is ignored, so a downloaded mod cannot enable
  itself by shipping a state file. Keep the Settings folder when updating.
- To migrate a local mod, disable it and finish any pending deployment
  before moving the package with the game closed. Retain its user config
  as the seed. Check saved switches in the MCM. Disable and apply
  archives before removing their package or changing the library pointer.
- Plugins can read active values through the SDK. A third-party mod that
  independently reads only a fixed game-side INI will not see an external
  override. Keep its existing layout unless it supports this location.
- Keep installation and updates in Vortex. A compatible deployment
  supplies the manifest in an external `Mods` package and leaves the
  sibling `Settings` tree to reFramework. The MCM can edit player
  settings and activate compatible packages when recognized receipts
  establish that separation. Other detected Vortex packages remain
  read-only. A second archive deployment or an uncertain claim blocks
  conflicting changes. Never select raw Vortex staging. Detection depends
  on receipts in known roots. No Vortex profile is edited or synced.

## What still appears in the game

Native reFramework plugins load directly from their package directories.
Manifests, artwork, and player state for external packages stay outside.
Archive changes take effect after the game exits. The companion creates
file hardlinks when supported, or verifies copies across volumes and on
filesystems that cannot link. The game still sees archive entries under
End\Content\Paks\~reFramework. Previous deployments can remain under End
for recovery. An in-place write to a hardlinked file changes every path
to that file. Disable and finish deployment before editing archive bytes.

New supported sets mount directly from the active library at startup.
Keep the source directory available until you close the game.
