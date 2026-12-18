# reLink

[![Download for Windows](https://img.shields.io/badge/Download-Windows%20x64-0078D4?style=for-the-badge&logo=windows&logoColor=white)](https://github.com/SkylerWallace/reFramework/releases/latest/download/reFramework.zip)

A standalone mod manager and native UI framework for Final Fantasy VII
Rebirth on Windows x64. Open **Options → Mods** from the title screen
or **System → Options → Mods** in game.
**Hold Pause in free roam** (Menu / Start on controller, Esc on keyboard)
to open [live mod settings](docs/Management.md#live-mod-settings). Tap Pause for the normal menu.

**Reporting a bug?** Open **Mods → reLink Settings → Create Bug Report**.
Add the chapter, location, and steps, then review the text file before sharing it.

**Mod authors** · [Blueprint](docs/BlueprintConfig.md#direct-actor-settings) · [Reunion](docs/ReunionClients.md) · [DLL](docs/CppSDK.md) · [PAK / IoStore](docs/AutomaticArchives.md) · [INI / JSON](docs/Declarative.md#short-manifests)

**Upgrading from reFramework?** The project is now called reLink. Keep
your existing mods, manifests, profiles, and settings in place. The download
button uses the compatible `reFramework.zip` name so it works across releases.
Install only one copy.

The Windows download, `reLink.zip`, contains only `D3DCompiler_43.dll`.
The DLL embeds the license notices. Install with Vortex or extract the ZIP into your
`FINAL FANTASY VII REBIRTH` game folder, merging `End`. The DLL handles
[archive mounting, settings, and automatic restarts](docs/DllOnly.md).
For in-game update offers, install the [optional updater](docs/Updates.md)
beside the DLL. Without it, reLink makes no update checks.

The separate [Author Kit](https://github.com/SkylerWallace/reFramework/releases/latest) includes the SDK, templates, checker, and
offline icon catalog. Extract it outside the game.
The development [icon catalog](docs/NativeIcons.md) uses a searchable
list of keys and dimensions with artwork displayed by the installed game.

![Load Order with retroFITS in Before Archives and outfit packs in Archives](docs/screenshots/load-order.png)

[Using Mods with screenshots](docs/UsingMods.md) | [Steam compatibility checks](docs/SteamCompatibility.md)

The [installation guide](docs/Installation.md) covers upgrades and removal.
Reunion is optional for reLink. Keep the original loader for
[Dresscode](docs/ReunionClients.md#dresscode-with-original-reunion).
See the [distribution decision](docs/SingleDll.md) for details.

| Goal | Start here |
| --- | --- |
| Port an existing mod | [Porting walkthrough and assistant prompt](docs/Porting.md) |
| Make a new mod | [Author guide, templates, and validation](AuthorGuide.md) |
| Work on the framework | [Maintainer instructions](AGENTS.md), [roadmap](docs/Roadmap.md), and [regression checks](docs/Regression.md) |
| Install or troubleshoot | [Installation, rollback, and startup recovery](docs/Installation.md) |
| Set up a loadout | [Mod management](docs/Management.md), [profiles](docs/Profiles.md), and [external libraries](docs/ExternalLibrary.md) |

## Test the development build

Use Windows x64 with Visual Studio C++ build tools, the Windows SDK,
PowerShell, and Python 3 available as `python`. From the checkout root run
`.\TestBatch.cmd` to build and run the Python and native suites.

Use a separate Steam 1.005 installation and copied saves. Close the game
and check for existing loaders. If a proxy already occupies the destination,
back it up and check [compiler chainloading](docs/LegacyDiscovery.md#compiler-chainloading)
before installing. Use a clean test tree for standalone checks. Copy `build\DllOnly\D3DCompiler_43.dll` beside
`ff7rebirth_.exe` in `End\Binaries\Win64`. The legacy host and prototype
are regression fixtures.

Launch the game and open **Options → Mods** before adding test mods.
A separate install can still share player settings. Check
[portable mode and profile storage](docs/Profiles.md) before experimenting.
See the [Steam 1.004 and 1.005 results](docs/SteamCompatibility.md) for the tested loadout and limitations.

Standalone embeds [RebirthUI](third_party/RebirthUI/LICENSE.txt) and uses
[rebirth_addr](third_party/rebirth_addr/LICENSE) and [puff](third_party/puff/README.md).
See [third-party notices](ThirdPartyNotices.txt). It runs without an
installed RebirthUI, UE4SS, Reunion Mod Loader, or retroFITS. The optional
[retroFITS pair](docs/retroFITS.md) has its own loader layout and requires
the separate retroFITS sources to build.

## Prepare local release packages

Follow [the release checklist](docs/Release.md) to build and verify the
player and author ZIPs, generate checksums, and rehearse an upgrade using
a previous release. Packaging stays local.

## Choose an integration

- Try [ordinary archives](docs/AutomaticArchives.md) before adding a manifest.
  Use [configuration bindings](docs/Declarative.md#short-manifests) for INI or JSON readers.
- See [C++ clients](docs/CppSDK.md), [shared native UI](docs/NativeUI.md),
  and [archive ownership](docs/Archives.md) for programmatic integration.
- For a new Actor, use [direct Blueprint settings](docs/BlueprintConfig.md#direct-actor-settings).
  For an existing plugin, check [Reunion clients](docs/ReunionClients.md)
  or [legacy DLL support](docs/LegacyDiscovery.md) for the supported versions.
- Review [compatibility and patches](docs/Compatibility.md) and
  [Data Object merging limits](docs/CookedMerge.md) before combining mods.

After the build, use `.\build\reFrameworkCheck.exe` for local author checks.
To share the optional author tools, run the following with an unused ZIP
filename. Keep the author kit separate from the player package.

```powershell
.\tools\Build-AuthorKit.ps1 -OutputFile .\build\reLink-AuthorKit.zip
```

## License

The framework, SDK, and examples use the [MIT License](LICENSE).
Keep the copyright and license notices with distributed copies.
See [Third-party notices](ThirdPartyNotices.txt) for bundled dependencies.
The license does not cover game assets or third-party mods.
