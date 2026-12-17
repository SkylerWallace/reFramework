# DLL-only installation for Windows x64

The standalone build runs inside Rebirth. It uses the installed game
executable for an explicit restart. It ships no companion program, starts no
updater, and requires no mod manager or extension. ThirdPartyNotices.txt is
license information. The only runtime component is D3DCompiler_43.dll.

## Installing and reverting

1. Close Rebirth. Keep the current installation and your profile data backed up.
   Disable an existing framework package in its original manager first. Avoid
   overwriting a managed hard link or a different mod's proxy DLL.
2. Check End/Content/Paks/~reFramework. If present, move that previous
   deployment outside the game's Paks directory while the game is closed.
   Keep the original mod sources available. Do not move ~mods. An old deployment
   can still be scanned by Unreal and blocks new direct mounts.
3. Extract reFramework.zip into the game root. Confirm the DLL
   and third-party notices are in End/Binaries/Win64 beside ff7rebirth_.exe.
   Use the normal Steam launch. See [optional updates](Updates.md) to enable update offers.
4. To revert, close the game, remove the package through the same method
   used to install it, and restore the previous package and deployment together.
   The existing profile format is shared. Back up settings before changing them.

## Behavior

- Save a loadout change and choose Later to keep playing. On the next launch,
  the DLL validates a pending profile or library switch before selecting it.
  A failed validation retains the old selector and withholds a new recovery
  checkpoint. Review Compatibility and cancel or correct the pending change.
- Managed archives, variants, and selected patches mount directly from source
  or from the verified merge cache. Ordinary loose archives retain their native
  route. Never remove or edit the currently mounted files during gameplay.
  A rejected mount can leave a partial loadout until exit. Review Compatibility
  before continuing and relaunch after correcting the error.
- Folder selection uses the Windows shell dialog in a separate thread inside
  the game. The companion's Wine desktop chooser is unavailable.
- Save game progress before choosing Restart Game Now. An explicit confirmation
  requests a normal window close. The DLL waits for that window's destruction
  for up to 30 seconds before the request expires. It starts only the current
  ff7rebirth_.exe with its existing arguments. The replacement waits up to
  30 seconds at the first framework startup phase for its predecessor to exit.
  It skips managed startup if it cannot verify completion. No delay or process
  launch runs in DllMain. No scheduled tasks, startup entries, or scripts are used.
- Steam or the game's single-instance behavior may reject a second process
  before mod initialization. If the game stays closed, relaunch manually after
  Steam shows Play. There is no automatic retry. A regular quit never arms a
  restart. If the window is ambiguous, restart manually.

## Building from source

Use a clean checkout with Windows x64, Visual Studio C++ Build Tools, the
Windows SDK, PowerShell, and Python 3 on PATH. From the project root run

    python -B tools/package_release.py 1.1.0

This runs TestBatch.cmd, including the standard regression fixtures and the
DLL-only checks, builds the player DLL, verifies its imports and version, and
checks the player ZIP against the tested files. It expects a fresh output
path. Preserve an earlier ZIP elsewhere before rebuilding. The player ZIP is in
`build/packages/reFramework-1.1.0`. Legacy host fixtures and the optional
updater stay out of this ZIP even for [signed releases](Release.md).

## Live validation checklist

Use an isolated profile on Steam 1.005, then repeat on 1.004. Check the
standalone game first and repeat with the paired retroFITS client.

1. Open Options → Mods. Choose and cancel both directory and profile dialogs.
   Confirm input returns to the game. Verify live settings, pending choices,
   and the Back button with a controller.
2. Enable a PAK, an IoStore trio, a variant, and a dependent patch. Reorder
   them against a loose mod. Check asset precedence, the merge cache, no
   duplicate mounts, and no new ~reFramework deployment.
3. Change profiles, choose Later, and quit normally. Confirm the game stays
   closed. Reopen it and verify the pending profile and all active choices.
4. At the title screen, confirm Restart Game Now once. Check that Steam returns
   to one game process, the original arguments survive, and the new profile
   activates. Compare the two reFramework-Settings-*.log files in the temporary
   folder. Repeat after losing focus. Cancel another prompt and quit normally.
5. Test an unavailable library, a rejected archive, Retry Loadout, Restore Last
   Known Good, and reverting to the previous package. Record failures separately
   from the synthetic Windows tests.
