# Using original Reunion Blueprint plugins

The independent V8 provider and **Modded Command Menu 1.0.0-Beta** can
host **Party Mod Manager 1.1.0** and **Get Lei'd 1.0.1**. Keep the original
downloads intact. No reFramework manifest, recook, or original Reunion
installation is required. Get Lei'd support starts in reFramework 0.3.0.
The standalone ZIP excludes the optional provider and client mods.

## Dresscode with original Reunion

For Dresscode, keep the original Reunion Mod Loader and Reunion Mod Menu
installed with their normal startup requirements. Use a single provider
for `End/Mods/FF7RML`. The independent provider lacks the FF7RDataLibrary
extension used by Dresscode. Keep independent and original installs separate.

1. Install original Reunion, its menu, and Dresscode following their authors'
   instructions. Keep each plugin in its own folder under `End/Mods`.
2. Install the matched reFramework DLL and companion as usual. Leave
   Reunion's game instance and startup files in place.
3. Load a save, then open **System → Options → Mods → Dresscode**.
   **Reunion → Active** indicates that the game is using Reunion's game
   instance. **Dresscode → Loaded** indicates its actor exists in the
   current world. If either is missing, check the original installation
   and game instance configuration. The title screen can precede actor startup.
4. Change costumes in Reunion Mod Menu. Reunion owns the actor, wardrobe,
   and settings. reFramework keeps its own Options menu and reads status
   without loading a second copy. The standalone download includes no
   Reunion or Dresscode files.

This route covers the known Dresscode descriptor reporting 1.2.2, also
shipped in the 1.2.3 download. Importing compatible outfits through
[retroFITS](retroFITS.md) is a separate feature.

## Set up a test profile

1. Use a separate game tree and copied saves. The independent provider
   and Reunion both supply `/FF7RML`. **Never install both in one tree.**
   Keep game instance overrides and external loaders out of this test.
   Switching a named loadout does not remove installed Unreal plugins.
2. Install the independent preview's `End/Mods/FF7RML` in an empty
   location with that exact name. Install the original command menu in
   `End/Mods/FF7RModToolsAPI` and optionally PMM in `End/Mods/PartyModMenu`.
   For the guest test use Party Fix as described in [Party Preview](PartyPreview.md).
   Skip the manifest creation step. An existing
   `reFramework/Mods/PartyCompatibility` directory reserves the old route
   even when disabled. The host never replaces it.
3. Check **Options → Mods → Compatibility → Reunion clients**. Review
   the ordered client names and classes. A descriptor match alone cannot
   authorize startup. Unrecognized clients remain inventory entries.
4. Verified clients start automatically in every profile. Open the
   individual Modded Command Menu or Party Mod Manager page. The host [reads the controls automatically](BlueprintConfig.md#original-reunion-clients).
   Two command menu toggles and four PMM toggles are supported.
   The snapshot export in [Party Preview](PartyPreview.md) is optional.

The host rechecks the ordered file hashes, actor identities, and ownership
before activation. The original provider and client directories receive no
settings or state files. The automatic route hosts installed plugins
in `End/Mods`. It does not deploy external libraries.

## Get Lei'd 1.0.1

If you use original Reunion 1.2.0 for Dresscode, leave it installed.
With the verified Get Lei'd 1.0.1 package, reFramework can read and
edit the same 13 Boolean options without starting a second actor.
Open **Options → Mods → Get Lei'd**. Changes made here are stored in
your reFramework profile. Reunion's own menu uses separate persistence.
Use one menu consistently to avoid conflicting changes. Other builds
remain in inventory when the package or option schema cannot be verified.

For the independent route, use the setup above with the independent provider and command menu.
PMM is optional. Enable Get Lei'd in Vortex and deploy it to
`End/Mods/GetLeid`. Verify that Vortex installed the descriptor, PAK,
UTOC, and UCAS. Keep the descriptor intact even though it reports 1.0.0
and omits the Plugins array. No local compatibility definition is needed.
Restart the game and open **Options → Mods → Get Lei'd**
(`GetLeid` for a manual install). The 13 switches cover six flower leis,
Cloud's alternate lei color, and six crowns.

Vortex retains ownership. Only additional reviewed clients can use the
read-only Vortex source exception. The four files must be verified
hardlinks to one staging package. Missing, mixed, or ambiguous claims
fail verification. The normal `__folder_managed_by_vortex` marker may
accompany a verified trio. Keep the provider, command menu, and PMM unmanaged.
The host stores settings separately and rechecks source ownership on
edits. Copy deployment is unsupported for this route.

## Review another singleton

A maintainer can add one local [compatibility definition](LegacyDiscovery.md)
per additional **reviewed** client in
`End/Binaries/Win64/reFramework/Compatibility`. Never infer a class from
a filename. A fingerprint verifies identity, not the safety or behavior of
a Blueprint. Test the actual cook separately before distributing a rule.

- The plugin folder and descriptor stem must match. The content plugin
  normally enables FF7RML. Its only other allowed enabled dependency is
  FF7RModToolsAPI. When the entire Plugins array is absent, an approved
  and fingerprinted actor must import `/FF7RML/Classes/BP_ModActor` in
  its cooked package graph. The game decoder runs before
  any group actor starts. An empty array, disabled dependency, missing
  import, or unreadable graph cannot substitute for that proof.
  No Modules, Binaries, reFramework.json, or reparse points.
  Use exactly one matching trio in
  `Content/Paks/WindowsNoEditor`, with stem `<Plugin>End-WindowsNoEditor`.
  Each file is limited to 64 MiB and the descriptor to 64 KiB.
- Check `/<Plugin>/<Actor>.<Actor>_C`, the BP_ModActor_C base,
  `MetaData/DA_ModConfig`, `MetaData/DA_ModMetaData`, and the six
  callbacks below. This route supports no extra extensions or custom
  dependency graphs. The command client remains required.
- Use `sha256` for the exact descriptor. For `bundleSha256`, concatenate
  the lowercase SHA-256 hex strings for descriptor, UTOC, PAK, and UCAS,
  in that order, with no separators or newline. Hash those 256 ASCII bytes
  with SHA-256. Replace both placeholders in this example before use.

```json
{
  "schema": 1,
  "id": "example.extra",
  "name": "Extra",
  "file": "Extra.uplugin",
  "sha256": "replace-with-descriptor-hash",
  "bundleSha256": "replace-with-bundle-hash",
  "note": "Requires the independent command group.",
  "adapter": "reunionActor",
  "actor": "BP_Extra"
}
```

The host registers commands, optional PMM, then up to eight extra clients
in rule ID order. It registers the command extension and verifies the
lookup before dispatching PostGameInstanceInit, PostInit, LoadData,
BindEvents, and Activate. Each phase completes for all clients before the
next begins. A failed phase stops startup. Teardown disconnects settings
and stops live clients in reverse order using Shutdown. On a detected
world change the host verifies the approved files and ownership again
before rebuilding. Generic save migration and arbitrary RML interfaces
remain unsupported.
