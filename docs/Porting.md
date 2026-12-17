# Port an existing mod to reFramework

| Your mod | Go straight to |
| --- | --- |
| Blueprint Actor | [Expose settings](BlueprintConfig.md#direct-actor-settings) · [Step-by-step port](#walk-through-one-blueprint-port) |
| Reunion plugin | [Check loader and client support](ReunionClients.md) |
| DLL | [Keep your existing loader](CppSDK.md#add-optional-support-to-an-existing-dll) · [Use reFramework as the host](CppSDK.md#build-a-managed-plugin) |
| PAK or IoStore | [Automatic discovery and optional metadata](AutomaticArchives.md) |
| INI or JSON settings | [Bind existing keys](Declarative.md#short-manifests) |

Start with a working release of **one mod**. Pick one visible behavior
to check before and after integration. Keep a copy of the original package,
its config, and the exact steps that reproduce that behavior.

## Choose the smallest change

| Existing mod | First step | What to verify |
| --- | --- | --- |
| PAK or IoStore replacement | Try the original [archive set](AutomaticArchives.md). Add a metadata sidecar only if needed. | The right asset appears. Disabling and restarting restores the original. |
| Mod with an INI or JSON reader | [Bind](Declarative.md#short-manifests) one existing key. See [QuickCamera](../examples/QuickCamera/reFramework.json) or [QuickHUD](../examples/QuickHUD/reFramework.json). | The mod reads the changed value. Unrelated keys survive. |
| DLL with its own loader | Keep that loader in charge. Use [OptionalClient](../examples/OptionalClient/OptionalClient.cpp) to read settings when available. | With reFramework absent, the original launch and defaults still work. |
| DLL that needs a host | Follow [LiveClient](../examples/LiveClient/LiveClient.cpp) and the [C++ SDK](CppSDK.md). Start with restart-only changes. | There is one initialization. Enable hot loading only after Stop undoes every registration. |
| Content plugin with an Actor you own | Follow the walkthrough below. | A change reaches the Actor and changes gameplay or UI. |
| Existing Reunion client | Check the [supported client versions and provider](ReunionClients.md) first. | The client actually registers and responds. Never install both providers of `/FF7RML` in one game tree. |

Discovery can supply a name without supplying a loader or editable settings.
An Actor that inherits from a Reunion class still needs that parent.
Adding a manifest alone cannot replace those dependencies.

## Walk through one Blueprint port

1. **Generate a draft.** From an extracted author kit run the commands
   below. In a framework checkout run `.\TestBatch.cmd` first and use
   `.\build\reFrameworkCheck.exe` for the checker. Use a fresh destination.

   ```powershell
   .\tools\New-Mod.ps1 -Template Blueprint -Id studio.camera -Name "Camera" -Destination .\CameraDraft
   .\reFrameworkCheck.exe .\CameraDraft
   ```

2. **Edit the manifest.** Replace `BP_RFSettings` with your concrete
   Actor asset name. Keep `management.settingsFunction` true. Start with
   one real setting. For example, keep only `Zoom` from
   [RFSettings](../examples/RFSettings/reFramework.json) if your camera
   supports an integer from 2 to 10. Match the default to your existing
   behavior. Keep IDs stable. Keep `page` to place Zoom under Camera >
   Framing or omit it to show Zoom at the root. Run the checker again to
   print the pin list.
3. **Wire the Actor.** In your existing editor add a public, impure function
   named `RF_ApplySettings`. For the one-setting example, give it one
   by-value Integer input named `Zoom`. Set the mod's zoom variable and
   run its existing camera update. If the camera is not ready, store the
   value and use it when the camera becomes available. A repeated call
   with the same value should have the same effect. BeginPlay can run
   before delivery. See [pin rules and lifecycle](BlueprintConfig.md#direct-actor-settings)
   for the optional Boolean result and restart-only settings.
4. **Cook as usual.** The starter produces JSON only. Put it beside
   the descriptor in your staged plugin. For a plugin named Camera,
   the layout is as follows.

   ```text
   End/Mods/Camera/
     Camera.uplugin
     reFramework.json
     Content/Paks/WindowsNoEditor/
       CameraEnd-WindowsNoEditor.pak
       CameraEnd-WindowsNoEditor.utoc
       CameraEnd-WindowsNoEditor.ucas
   ```

5. **Check the staged package.** Run
   `.\reFrameworkCheck.exe --package .\End\Mods\Camera` from the kit
   with the path to your staging folder. The checker validates structure.
   Only the game can verify the cooked function and behavior.

## Verify and hand off

Use an isolated Steam 1.005 install with copied saves. A named profile
shares some settings and cannot remove installed Unreal plugins. See
[profiles](Profiles.md) before reusing a test tree.

- Verify local native packages start on first launch in Default. For manual
  packages, enable the trusted mod in **Options → Mods** and restart if prompted.
  For an Actor, check `%TEMP%\reFramework-Settings-<pid>.log` for
  `Blueprint spawned` and `Blueprint settings` with the correct mod ID,
  expected input count, and `accepted=1`.
- Cancel one edit. Confirm a second edit. Check the visible effect, reset
  it, save a different value, and restart. Confirm the saved value and
  effect after reloading. Check a world change for a respawning Actor.
- Report the mod and game versions, package layout, changed settings,
  observed effects, fallback behavior, and untested paths. Share only
  relevant log lines with personal paths removed. Keep test data,
  approvals, and the author kit out of the player package.

## Prompt for a coding assistant

Copy this into the mod's own workspace with the path to this guide.
The full framework repository also has its own maintainer instructions.

> Read this porting guide and the mod's local instructions. Inspect the
> existing package, build steps, config reader, and initialization owner.
> Tell me which integration route fits and why. Preserve the current cook,
> stable IDs, existing user values, and standalone behavior where supported.
> Port one visible setting first. Keep the changes in this mod. Avoid
> adding a second loader or a new framework dependency without explaining
> why it is necessary. Validate the staged package where applicable.
> Give me exact editor steps for anything you cannot edit here. Report
> offline checks and observed game behavior separately.
