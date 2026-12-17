# Settings and loadout profiles

Open **Options → Mods → reFramework Settings → Loadout Profile**. The game
starts on **Default**. Choose **Testing** for a clean managed loadout, or
choose **New or browse...** to create a folder such as **Party Fix** in
the Profiles directory that opens. Select the new folder, confirm Apply,
and restart. The picker also lists profiles beyond the first seven.

Use 1–24 English letters, digits, spaces, hyphens, or underscores. Avoid
leading and trailing spaces and Windows device names. A profile is a
direct child of Profiles. Keep mod packages in their original locations.
Only open profiles you trust.

Each profile keeps its own external directories, enabled state, plugin
digests, load order, and archive variants. Default starts installed
[supported packages](Management.md#native-startup-and-updates)
automatically and respects saved switches. New profiles start with
no external directories and managed mods off. Verified [Blueprint clients](ReunionClients.md)
start automatically in every profile. Locally installed packages
remain discoverable. Loose unmanaged PAKs, independent loaders, Vortex
deployments, game saves, and a mod's private files stay outside this system.

## Switching

- Finish pending directory changes before switching. Install the matching
  reFrameworkHost.exe beside the game. The framework validates the proposed
  loadout without starting its plugins. The current one stays active.
- To undo a pending switch, select the current profile again before exiting.
  Canceling a dialog leaves the selection unchanged. A newly created empty
  folder remains available.
- On normal exit the companion checks the packages again and changes the
  active profile as part of archive deployment. A failed deployment keeps
  the previous selection. Check for unavailable libraries, conflicting IDs,
  stale permissions, or foreign deployment files. Correct the problem and
  exit normally to retry, or cancel the pending switch.
- Only modify or back up the files below with the game and companion closed.
  Keep a backup of the whole data directory. Do not delete the active profile.

## Storage

By default, open `%LOCALAPPDATA%\reFramework\FF7Rebirth` in Explorer.
Under Proton, use Local AppData inside the game's prefix.

```text
Settings/
  mod-example.pulse/values.json
  bp-Demo/reFramework.values
Installations/<game path hash>/
  profile.txt
  favorites.json
  Profiles/
    Default/
      reFramework.library.txt
      Local/mod-example.pulse/reFramework.state.json
    Testing/
      Settings/mod-example.pulse/values.json
```

Automatic settings use the mod ID and are shared across saves, profiles,
and installations using the same data root. For a profile-specific override,
copy the mod's existing Settings subfolder under the profile's Settings
directory. This is a whole-file override. Move it out to resume sharing.
Explicit INI and JSON bindings keep their original locations. An external
binding still uses the library's Settings folder. retroFITS keeps its own INI.

The installation key comes from the Win64 directory. Moving the game to a
different path creates a separate loadout scope. Managed state uses Local,
End, or a library path hash within the profile to separate source approvals.
The profile selector records the current and requested names. Use the menu
to change it so the previous archive deployment can be retired safely.

## Portable mode

With the game closed, create an empty file named `reFramework.portable`
beside `ff7rebirth_.exe` in End\Binaries\Win64. The framework then uses
`Win64\reFramework\Data` for Settings, Profiles, and profile.txt. The
portable root already belongs to one installation, so it omits Installations
and the game path hash. Remove the marker while closed to return to Local
AppData. The two stores remain independent. External paths are absolute.
Disable managed archives and finish deployment before changing modes.
Check that Win64 is writable and back up Data before updating a portable copy.

## Upgrading older installations

Migration happens on save. Missing automatic preferences read the previous
values.json or Blueprint reFramework.values as a starting point. Default
also reads the previous library pointer and per-package management records
until the respective new files exist. External management records come only
from the library's Settings tree. A state file shipped inside an external
package cannot grant activation. Edits write to the new store and leave
the original files intact. Keep the originals until you have saved the
settings you want to retain. Removing a new file can expose its older seed.
Invalid files are rejected. Back up and repair them before retrying.
