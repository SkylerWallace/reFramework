# Party Compatibility preview for Steam 1.005

**Controller shortcut** • In free roam, hold LB, tap X, and release both
buttons when SquareMenuTrigger is enabled. Use A instead of X when it
is disabled. Choose Party Mod Manager, then Active Party. Back out with B
and repeat the shortcut to reopen the menu. The Steam 1.005 test profile
uses LB+X.

**Adding a guest** • Enable Member Control in Party Mod Manager's settings.
On foot in the Grasslands, open Active Party and use RB to reach Missing
Party. Hold A on the missing character to add them. A tap alone does not
add them. Check their party position before entering battle. Use a copied
save. The separate Party Members preset list in Materia & Equipment is a
UI example and never changes the roster.

This optional development build hosts the original **Modded Command Menu
1.0.0-Beta** and **Party Mod Manager 1.1.0** with the stock game instance.
Use an isolated copy with copied saves. Keep the regular installation
intact. This is a compatibility test for two exact clients. The tester added
Zack and fought as him on Steam 1.005 without Reunion. Other guests,
long-term saves, and parity with Party Fix's optional script behavior
remain unverified.

**Never combine this package with Reunion.** The original clients import
objects from /FF7RML. The independent provider uses the same package path
and descriptor name. If End/Mods/FF7RML already exists, stop. A second
provider may also be embedded in another plugin. Disabling the management
entry cannot unmount an Unreal plugin. Use a separate profile for Reunion.

## Choose one setup route

With the current framework DLL, use [Blueprint Compatibility](ReunionClients.md)
for automatic discovery. Follow steps 1 and 2 below, skip creating the
manifest in step 3 and skip step 4 for automatic settings. The instructions
below remain available for the explicit two-client manifest.

## Prepare the profile

1. Use a clean test installation of reFramework. Keep UE4SS, FFVIIHook,
   GameInstanceLoader, game instance overrides, and all original Reunion
   files out of this profile. Keep your own copies of Party Fix under
   End/Content/Paks/~mods and the two unchanged content plugins under
   End/Mods/FF7RModToolsAPI and End/Mods/PartyModMenu. Each plugin folder
   contains its own descriptor and Content/Paks/WindowsNoEditor archive
   trio. Keep the original client files and names intact.
2. Extract reFramework-PartyPreview.zip to a **separate empty directory**.
   Copy its End/Mods/FF7RML folder into the test End/Mods folder only
   after the above ownership check. Never merge or overwrite this folder.
3. From the extracted preview directory, run the following in PowerShell
   with Python 3.11 or later. Replace the path with your test End folder.
   The tool checks all twelve file digests and creates a new, disabled
   Party Compatibility entry. It refuses an existing group. The exact
   tested group needs no original loader, editor, or reference archive.

```powershell
$end = 'D:\TestGame\End'
python -B .\tools\prepare_party.py --end $end
```

   After changing your loadout, run the read-only check before launching.

```powershell
python -B .\tools\prepare_party.py --end $end --check-only
```

   Setup checks the three plugin indexes and looks for the same exported
   package IDs under End/Mods and End/Content/Paks, excluding stock global
   and numbered base containers. Unsupported indexes, links, or an exhausted
   scan budget block this preview. Startup and world changes repeat the
   ownership check before creating the provider. This does not unmount
   content, inspect PAK-only mods, or detect packages supplied later by
   another loader. Remove a conflicting provider before launching.

4. For a manual fallback only, export a separate copy of each client's authored
   defaults before enabling the group. Replace the codec variable with an
   absolute path to a trusted local Oodle library. Use a dash for raw
   archives. The exporter requires new output folders. The codec and
   Python are offline tools only. Neither is loaded by the game adapter.

```powershell
$codec = 'D:\LocalTools\oo2core_8_win64.dll'
foreach ($id in 'PartyModMenu','FF7RModToolsAPI') {
    $toc = Get-ChildItem "$end\Mods\$id\Content\Paks\WindowsNoEditor" -Filter *.utoc
    $dest = "$end\Binaries\Win64\reFramework\Blueprints\$id"
    .\tools\reFrameworkBlueprintExport.exe $toc.FullName $codec $dest
    if ($LASTEXITCODE) { throw "Snapshot export failed for $id" }
}
```

5. Open Options → Mods → Party Compatibility. Enable it and restart.
   The trace should show two ModActors, two ModActorClasses, two ModExports, extension PreInit
   and PostInit, and one activation of the client pair. Look for
   `Blueprint command lookup singleton=1 extension=1` at startup and
   after entering the field. With automatic extraction or valid snapshots,
   expect two command menu toggles and four PMM toggles. Registration
   reads back any stored reFramework.values before activation. Reopen
   Options to refresh the list. See [configuration](BlueprintConfig.md).
6. To remove the preview, disable the group, quit the game, and move the
   independent FF7RML folder and reFramework/Mods/PartyCompatibility out
   of the test tree. Back up reFramework/Blueprints before removing test
   profiles. Keep incompatible clients out of the next launch until their
   matching provider is in place.

## Scope

Only existing Boolean keys are bridged. The debug timer and menu name
are outside this adapter. Saving a setting persists the verified config
object value for this profile. Gameplay code that caches a value may need
to initialize again. Legacy game-instance replacements, SaveData, custom
save objects, arbitrary extensions, and other loader-specific services
are unsupported.

### Controller support

The opt-in provider reads the primary XInput controller through the game's
existing module while Rebirth has focus. It checks the client's live setting,
waits for release, and gives the original handler time to open the menu.
A hidden or detached menu can reopen. The adapter checks the current field,
pause, and battle state before calling the client's own menu action. Missing
support leaves the original input path intact. No keys are simulated and
the client still handles navigation. No extra controller DLL is needed.

### How the lookup works

The beta's Get Mod Tools API checks for a specific game-instance subclass
before asking for the loader. For the verified client the checked object
serves as a world context. The adapter changes only that class reference
in the loaded Blueprint expression to its stock parent. The game keeps
its own instance. Nothing rewrites the original client archives, game
executable, or engine configuration. The host restores its reference on
normal teardown if it still owns the same live script.

The adapter requires the inspected command menu content digest, package
identities, reflected parameter types, and one matching expression. Startup
fails if the actual lookup cannot return the registered actor and extension.
A new client cook needs review even if its interface checks pass. The
adapter is opt-in with Party Compatibility. Existing users of the tested
independent preview only need the updated framework DLL.

For a provider rebuild see [the editor module](../tools/LegacyProvider/README.md)
and [contract inventory](BlueprintContracts.md). Editor cooks produce new
digests. The optional developer-only --reference and --oodle arguments
compare a new trusted fixture with an original local reference offline.
Never override a failed contract check to force a user install.
