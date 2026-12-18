# Add reLink support to a Rebirth mod

reLink was previously called reFramework. Existing mods need no changes.
Keep using `reFramework.json`, the `REFRAMEWORK_MANIFEST` resource,
the original SDK header names, and the `RF_` exports. Existing native
clients can keep their compiled binaries.

| Your mod | Go straight to |
| --- | --- |
| Blueprint Actor | [Expose settings](docs/BlueprintConfig.md#direct-actor-settings) · [Step-by-step port](docs/Porting.md#walk-through-one-blueprint-port) |
| Reunion plugin | [Check loader and client support](docs/ReunionClients.md) |
| DLL | [Keep your existing loader](docs/CppSDK.md#add-optional-support-to-an-existing-dll) · [Use reLink as the host](docs/CppSDK.md#build-a-managed-plugin) |
| PAK or IoStore | [Automatic discovery and optional metadata](docs/AutomaticArchives.md) |
| INI or JSON settings | [Bind existing keys](docs/Declarative.md#short-manifests) |

For a first port, follow the [porting walkthrough](docs/Porting.md).
It includes a Blueprint example, a test checklist, and a prompt for an
assistant working in your mod's repository.

Start with your existing package. You can keep your normal cooking, build,
and distribution steps. The Windows x64 author kit is optional. Players
never need the checker, the starter script, an editor, or a compiler.

The kit includes offline guides, example source, and the RFSettings
editor recipe. Building the editor module and running framework tests
requires the source checkout. Keep the kit outside the game directory.

Use [nested pages](docs/Declarative.md#nested-settings) for settings known
at authoring time. For lists built from installed content, a native client
can [generate pages on demand](docs/CppSDK.md#dynamic-pages).

## Choose a mod icon

Extract the kit and open [the offline icon catalog](docs/IconBrowser.html)
to search all 1,192 keys. Select a tile and click **Copy JSON field**.
Check the artwork in Options > Mods with the mod installed.
See the [icon guide](docs/NativeIcons.md) for manifest and sidecar examples.

## Choose how much to integrate

| What your mod already does | What to add | Starter |
| --- | --- | --- |
| Replaces assets with a conventional PAK or IoStore set | Nothing for automatic detection. Optionally give it a display name with a [sidecar](docs/AutomaticArchives.md#optional-archive-metadata). | `-Pak MyOutfit_P.pak` |
| Needs a stable ID, dependencies, or variants | Use a [managed archive](docs/Management.md) with one archive set under Packages. | Archive |
| Reads its own INI or JSON | Map the keys in a sibling [manifest](docs/Declarative.md#short-manifests). Keep the mod's existing reader. | Ini or Json |
| Needs a settings page and will read values through an SDK | Declare settings. Connect them to your mod's behavior. | Settings |
| Already has a native DLL and its own loader | Use [optional discovery and fallbacks](docs/CppSDK.md) in your existing code. | Settings |
| Wants reLink to start and stop a C++ plugin | Build the generated source against [reFramework.hpp](sdk/reFramework.hpp). | Native |
| Already cooks an Actor Blueprint | Add one [RF_ApplySettings function](docs/BlueprintConfig.md#direct-actor-settings) to the Actor. | Blueprint |

Use one route per package. Keep the mod ID stable across releases. Setting
IDs are persistent keys. Change the display labels when renaming controls.

## Create a first page

From the extracted kit in PowerShell, run the following commands in a scratch
directory or change the destination to your own source folder.

```powershell
.\tools\New-Mod.ps1 -Template Ini -Id myname.camera -Name "Camera Guide" -Destination .\CameraGuide
.\reFrameworkCheck.exe .\CameraGuide
```

This creates only **reFramework.json**. The generator refuses to overwrite
files. It uses [QuickCamera](examples/QuickCamera) as a starting point.
You can also copy examples manually. For the INI starter, change the file,
section, defaults, and keys to match your existing configuration. Copy your
own sample INI into the folder to check it. A missing config uses defaults.
For JSON see [QuickHUD](examples/QuickHUD).

A Boolean default makes a toggle. An integer with min and max makes a
slider. A string with choices makes a dropdown. Use `"apply": "live"`
only when the mod already reacts to a change. Otherwise restart is the
default. A settings page alone cannot change a cooked asset or implement
gameplay behavior.

For a checkbox, add `"control": "checkbox"` beside the Boolean default.
See the [control reference](docs/Declarative.md#setting-controls) and
[working example](examples/SettingControls/reFramework.json) for switches,
radio choices, numbers, editable text, filtering, groups, and artwork.

## Fit the package to the mod

- For a loose archive, run
  `.\tools\New-Mod.ps1 -Pak MyOutfit_P.pak -Name "My Outfit" -Destination .\Outfits`.
  Place MyOutfit_P.reFramework.json beside MyOutfit_P.pak, keeping the
  complete matching stem. Supply the sidecar path directly to the checker.
- For managed archives see [Palette](examples/Palette) for two variants.
  A single archive uses Packages directly. Keep companions together.
- For Native, the generated LiveClient.cpp uses the same ID as the
  manifest. From an x64 Visual Studio developer shell in the kit root,
  build with `cl /std:c++17 /EHsc /LD /Isdk .\MyMod\LiveClient.cpp /link /OUT:MyMod\reFrameworkPlugin.dll`.
  Replace the example behavior. Keep hot activation only if Stop reverses
  all registered behavior. Existing DLLs can use [OptionalClient](examples/OptionalClient).
- For Blueprint, replace BP_RFSettings with your concrete Actor asset name.
  Run the checker to print the exact input names and types. Cook with your
  existing project. The descriptor must match the plugin folder name.
  The starter generates a manifest only.

## Validate the distribution

```powershell
.\reFrameworkCheck.exe --package .\CameraGuide
.\reFrameworkCheck.exe --package .\Outfits\MyOutfit_P.reFramework.json
```

Supply one or more mod directories or explicit manifest paths. Directory
mode selects reFramework.json first, then legacy settings.json. Checking
several together detects duplicate IDs. Exit codes are 0 for success,
1 for invalid input, and 2 for missing arguments. The tool continues after
a bad file. In diagnostics, settings[0] refers to the first control.

The checker shares the game's parser and checks sibling configuration
values, binding rules, control ranges, and management options. It flags
unknown properties more strictly than the game. Package mode also checks
declared banners, required filenames, archive companions, and variants.
It checks file layout only. It cannot verify DLL exports, cooked Blueprint
signatures, actual asset compatibility, installed dependencies, or live
callbacks. It never runs mod code. Use the game for those checks.

## Test and ship

1. Use an isolated game profile. Install configurable and managed packages
   under `End\Binaries\Win64\reFramework\Mods\MyMod`. Native DLLs with
   a native manifest can also use `End\Mods\MyMod`. Give each Blueprint
   plugin its own folder under `End\Mods`. Place automatic archives in
   `End\Content\Paks\~mods`. See [external libraries](docs/ExternalLibrary.md)
   for other supported layouts.
2. Verify [local native startup](docs/Management.md#native-startup-and-updates)
   in Default. Check Options → Mods and enable any manual packages.
   Check the page, preview and cancel, save one edit, and reset it. Confirm
   live changes reach the mod and deferred changes survive a fresh launch.
3. Ship your original assets, required binaries, and the manifest or sidecar.
   Exclude loadout approvals, generated player values, development binaries,
   test saves, and the author kit itself. Preserve existing player config on
   updates. See [profiles and portable mode](docs/Profiles.md).
