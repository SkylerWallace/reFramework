# Install, upgrade, or remove reFramework

From [GitHub Releases](https://github.com/SkylerWallace/reFramework/releases/latest),
download **reFramework.zip** under Assets. GitHub's
source archives contain the project files. The standalone ZIP includes
the two compiled files needed to run the mod. For a source checkout,
follow the [development build instructions](../README.md#test-the-development-build).

Close the game and wait for reFrameworkHost to exit. Use a copied Steam
installation and backed-up saves while testing. Keep the release ZIP and
compare its SHA-256 with the published checksums. Use trusted packages
only. The helper checks file identity, not publisher authenticity.

If another mod uses `D3DCompiler_43.dll`, [check its folder first](#another-mod-uses-d3dcompiler_43dll).

**Vortex**

On Nexus, choose **Mod Manager Download**, enable reFramework, and deploy.

**Manual**

Extract `reFramework.zip` into your `FINAL FANTASY VII REBIRTH` game folder.
Merge the `End` folders when prompted. You should see `D3DCompiler_43.dll`
and `reFrameworkHost.exe` beside `ff7rebirth_.exe` in `End\Binaries\Win64`.

Launch Rebirth and open **Options → Mods**.

![Mods highlighted at the bottom of the title screen Options menu](screenshots/mods.png)

See [Using Mods](UsingMods.md) for load order, profiles, and examples.
**Dresscode** users should keep [original Reunion and its menu](ReunionClients.md#dresscode-with-original-reunion).

To check a download in PowerShell, run
`Get-FileHash -Algorithm SHA256 .\reFramework.zip` in its
folder. Compare the result with the matching filename in the release's
`SHA256SUMS.txt`. Stop if they differ. Keep the AuthorKit ZIP outside the game.

Keep the DLL and EXE from the same ZIP. The companion must acknowledge
the framework's protocol before it can schedule deployment or restart.
If those actions are unavailable after upgrading, close the game and
replace both files together.

## Another mod uses D3DCompiler_43.dll

Keep reFramework's DLL beside `ff7rebirth_.exe`. For a compatible mod,
create a folder named after it in either location and put its DLL and
`reFramework.json` together inside. For example, managed retroFITS on Steam
1.004 or 1.005 can use any one of these folders.

- **In game** — `End\Mods\retroFITS`
- **Previous layout** — `End\Binaries\Win64\reFramework\Mods\retroFITS`
- **External** — `Mods\retroFITS` inside an [enabled external mod directory](ExternalLibrary.md)

When upgrading, move the old copy outside the game first or uninstall it
through the manager that installed it. Duplicate IDs are skipped. Keep the
framework DLL and retroFITS.ini next to the executable.

If the other mod only ships a standalone DLL, check its author's install
instructions before moving it. Keep just one active copy.

## Automatic startup and upgrades

Signed builds [check for reFramework updates](Updates.md) automatically.
For a Vortex install, **Open Nexus Mods** takes you to the
[Files tab](https://www.nexusmods.com/finalfantasy7rebirth/mods/2635?tab=files).
Close Rebirth before updating through Vortex. Manual installs and connected
Vortex bridges offer **Update on Exit**. The first upgrade from 0.3.0
still uses the installation steps above.

**Upgrading from 0.2.0**

Review your local mods and enabled external directories before starting
the game. The Default profile now starts eligible packages automatically.
Explicitly disabled packages stay off.

[Local PAK and IoStore sets](AutomaticArchives.md) load on first launch.
Install only trusted packages and updates. Native mods in their own
`End/Mods/<package>/` or `End/Binaries/Win64/reFramework/Mods/<package>/` folder with a native
manifest [start automatically](Management.md#native-startup-and-updates)
in Default. Close the game before replacing files. A saved Off setting
survives updates. Check **Options → Mods** to change it.

## Scripted installation and rollback

Use [Manage-Install.ps1](../tools/Manage-Install.ps1) from the checkout.
Run these commands in PowerShell from the folder containing the script
and the ZIPs, or substitute their actual paths. Point `$game` at the directory
containing End and Engine.

```powershell
$game = 'E:\SteamLibrary\steamapps\common\FINAL FANTASY VII REBIRTH'
$old = '.\reFramework-0.3.0-Standalone.zip'
$new = '.\reFramework.zip'
```

Choose **one** command for the operation you want.

```powershell
# Clean install
.\Manage-Install.ps1 -GameRoot $game -Package $new

# Upgrade an existing 0.3.0 install
.\Manage-Install.ps1 -GameRoot $game -InstalledPackage $old -Package $new

# Remove 1.0.0
.\Manage-Install.ps1 -GameRoot $game -InstalledPackage $new -Remove

# Undo an operation using its printed recovery ID
.\Manage-Install.ps1 -GameRoot $game -Rollback 'replace-with-the-32-character-id'
```

For older External or retroFITS installs, use the corresponding installed ZIP. Supply the exact
installed ZIP when upgrading or removing. The helper also handles manual
installs if every loader file matches. It refuses unknown or mixed files.
Resolve any existing proxy conflict independently.

The helper installs only the two standalone binaries or three paired
binaries in End/Binaries/Win64. It leaves example mods, external directories,
saves, settings, priorities, and retroFITS.ini alone. Add optional examples
separately. Before removing retroFITS, disable any legacy packs that rely
on its conversion. Check original mods in End/Mods and any other loaders
separately. Removing reFramework does not disable those.

## Startup recovery

If the game is still on **Press Any Button to Continue**, bring its
window to the foreground. Press a button if the prompt remains. Wait
until you see the title menu with **Options** before closing the game.

If the previous launch ended before the title menu finished loading,
reFramework enters Safe Mode automatically. An early exit, a forced close,
and a crash can all leave the same marker. The framework skips managed
plugins, the Mods editor, routed IoStore packs in `End/Mods`, and
routed archives in `~reFramework` and `~mods`
before Rebirth reads them. Once the title menu is ready, use the game's
**Startup Recovery** window.

- **Continue in Safe Mode** returns to the title menu. Back does the same.
  The original files and saved choices stay in place. Recovery appears
  again on the next launch.
- **Restore Last Known Good** creates a separate `Recovered N` profile
  after you confirm Restart. The companion switches profiles on exit and
  relaunches Rebirth. The original profile remains available.
- **Retry Loadout** restarts with the current choices after confirmation.
  Use this after fixing a problem or closing the game early on purpose.
- **Open Diagnostics** saves a UTF-8 text report in
  `Recovery/Startup-<process>-<tick>.txt` under the profile home and opens
  the default text editor. Return to the game to choose a recovery action.
  If the editor cannot open, the game displays the report location.

The report includes the last recorded step and, when available, the
previous log filename and up to 12 KB of recent entries. If the temporary
folder cannot hold the log, startup continues and the report marks the
log unavailable. For a small local Rebirth
crash record matching the process and startup time, it includes the error
and stack hash. An early exit can leave no crash record. The last recorded
mod may be unrelated to a delayed failure. The report omits path-bearing
log lines, raw crash XML, and memory dumps. Review mod names and messages
before sharing. reFramework never uploads the report.

Both restart choices default to Cancel. Follow the in-game instructions
if you need to exit and relaunch manually. Rebirth may still show its own
fatal error at the time of a crash. The companion can report deployment
or launch errors after the game has exited.

If **Options → Mods → Compatibility** shows **Startup Incomplete**,
reFramework kept the previous checkpoint. Check for blocked mods,
missing dependencies, and unavailable external directories. Correct the
problem and restart. Reaching the title clears the interrupted-startup
marker even when some mods could not start. A [blocked archive](Archives.md#archive-integrity-before-mounting)
is skipped for this launch. Update or disable it through your mod manager.
Features that depend on the archive may be unavailable.

The checkpoint records the directory list, managed activation, order, and
archive variants when the title menu initializes successfully. It depends
on the original packages and approvals. It cannot roll back changed mod
files, private INIs, individual mod settings, or game saves. Profile-specific
settings stay with the original profile. Back up your saves before using a
different mod list and avoid saving gameplay in Safe Mode.

The installation's [profile home](Profiles.md#storage) contains
`Recovery/startup.txt` and `Recovery/last-good.txt`. A missing checkpoint
hides Restore. If validation fails, check that the original libraries
are connected and the matching reFrameworkHost.exe is installed.

Independent proxies, native End/Mods content, other loaders, and failures
before the framework's first startup callback can still prevent recovery.
If the game cannot reach the dialog, use the offline steps below.

## Recovery

The old loader files and transaction record stay under
End/reFramework-recovery/<id>. The proxy is installed last. If a swap
fails, the helper attempts to restore the original set. After an
interruption, close the game and use the printed ID before relaunching.
Undo the latest operation first. Keep recovery folders until satisfied
that rollback is no longer needed. Use only records created on your own
installation.

If archives appeared or changed after a clean install, use `-Remove` with
the exact installed ZIP. Undoing the install would leave those archives
active without their loader. For older recovery records, use `-Remove`
whenever a deployment is present. A new clean install records any existing
validated deployment so undo can leave that same deployment in place.

Removal checks the RF1 receipt and file hashes in End/Content/Paks/~reFramework,
including the optional `merged.txt` report from Data Object merging.
It moves the complete matching deployment outside Paks for rollback.
Unknown or changed files block removal. Compare them with the mod manager
or restore a known-good deployment before retrying. Undo removal to recover
the previous deployment together with its loaders. A fresh installation
does not automatically restore parked archives.

Back up [profile data](Profiles.md) before upgrading or rolling back.
Keep both the game DLL and companion on the same build. Versions predating
profile storage cannot see edits saved in Local AppData or portable Data.

If a mod disappears, check the reFramework settings log for a skipped
package. With the game closed, back up the affected mod folder and its
settings. Restore a known-good values.json or reFramework.state.json, or
move the damaged file out of the folder and reopen Options to use defaults.
Check the library’s Settings folder for external file bindings and legacy seeds. A reset management
file loses saved rank and activation, so prefer restoring the backup.
The framework never guesses which DLL to trust from corrupt state.

If a plugin returns failure from RF_Start, reFramework drops its startup
settings subscriptions. Repair the plugin before re-enabling. Authors
remain responsible for unsubscribing later registrations, undoing their
own changes, and releasing resources. A native crash in a plugin can
still terminate the game.
