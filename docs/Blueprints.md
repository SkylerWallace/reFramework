# Blueprint hosting and the MVP release gate

A standalone Actor can start under the stock game instance. For Modded
Command Menu and Party Mod Manager, check [supported versions and the
independent provider](ReunionClients.md). Other clients can still require
Reunion. Keep separate installs for providers that share `/FF7RML`.
The [acceptance checks](#acceptance-checks) track the remaining release work.

For configurable Actors, see [direct Blueprint settings](BlueprintConfig.md#direct-actor-settings)
and the [RFSettings manifest](../examples/RFSettings/reFramework.json).

## Minimal actor

Build a trusted, content-only Rebirth plugin with an Actor Blueprint at
the root of its Content folder. This example uses the plugin name RFProbe.
Place its descriptor and one matching archive trio in the game layout.

```text
End/Mods/RFProbe/
  RFProbe.uplugin
  reFramework.json
  Content/Paks/WindowsNoEditor/
    RFProbeEnd-WindowsNoEditor.pak
    RFProbeEnd-WindowsNoEditor.utoc
    RFProbeEnd-WindowsNoEditor.ucas
```

The example manifest is a sibling of the descriptor.

```json
{
  "schema": 2,
  "id": "example.probe",
  "name": "Blueprint Probe",
  "description": "Starts an empty actor at the title screen.",
  "management": {
    "type": "blueprint",
    "actor": "BP_RFProbe"
  }
}
```

The class path is `/RFProbe/BP_RFProbe.BP_RFProbe_C`. Use only letters,
digits, and underscores in the plugin folder and actor name. Neither can
exceed 64 characters. Use a self-contained plugin with no native modules
or dependencies. Only enable code and assets you trust. A content plugin
can run game logic. The digest detects changes and cannot authenticate an
author or make arbitrary Unreal packages safe.

1. Launch with the plugin installed. Default starts eligible actors automatically.
2. Check the trace for the exact class and one `Blueprint spawned` line.
   A mount alone only means Unreal saw the archive.
3. Disable the actor and restart. Unreal can still mount the plugin files.
   The toggle governs reFramework's creation of the actor.
4. Close the game before replacing content. Updates keep your switch.
   Packages declaring `"autoStart": false` require manual activation and
   a new digest after an update. Toggle these off and back on to refresh it.

The host runs on the game thread at the first title setup, in managed
startup order. It checks the reflected operations and requires the expected
package, generated class, and Actor ancestry. Unreal owns the actor after
spawn. The host checks each retained identity against the live registry,
class, and generated instance name before dispatch.

### Lifecycle

Add the following fields inside management to opt in.

```json
{
  "type": "blueprint",
  "actor": "BP_RFProbe",
  "followWorld": true,
  "callbacks": ["PostInit", "Activate", "OnNewChar", "Shutdown"]
}
```

Implement the listed methods on the actor. Use the exact signatures in
[Blueprint contracts](BlueprintContracts.md). Unknown or repeated names
are rejected. IsDeactivated runs first when requested. The startup events
PostGameInstanceInit, PostInit, LoadData, BindEvents, and Activate run in
declaration order. OpenWidget exposes an action under Materia & Equipment
→ Party Members. Its Boolean output controls whether the list closes.
Shutdown is best effort on observed quit or replacement of a live actor.
No callbacks run from DLL detach.

With followWorld, observed title, command, and party menu events trigger a
game-state check. A changed identity requires a matching package digest
before respawn. OnNewChar observes the current pawn at startup and during
these checks. These are sampled events. Transient pawn changes between
checks can be missed. SaveData, custom save objects, and automatic migration
of arbitrary per-world state are unsupported.

For supported original plugins see [automatic discovery and registration](ReunionClients.md).
See [Party Preview](PartyPreview.md) for the independent, opt-in two-client
host and [Blueprint configuration](BlueprintConfig.md) for editable fields.

Do not use this declaration to wrap arbitrary existing Reunion plugins.
In particular, a synchronous asset load can hang or crash on malformed
content or unresolved imports before Unreal returns control.

## Independent parent experiment

The experimental `management.provider` names one explicitly enabled sibling
dependency in the plugin's descriptor. It is restricted to a raw v2
IoStore pair with a single package per plugin, a leaf provider, and one
direct child-to-parent dependency. The validator checks the package ID
and every source and destination bundle index in the child's graph before
requesting a class. Both bundles enter the consent digest. Compressed or
multi-package provider pairs are unsupported. This test path does not
verify general Blueprint behavior, identity of all incoming imports, or
safety of arbitrary archives.

Never install the empty test parent in a player profile. Its path collides
with Reunion. Keep it confined to a separate lab. No parent binary,
third-party loader, game asset, or codec ships in the framework package.

## Read-only legacy settings

Approved [Reunion clients](BlueprintConfig.md#original-reunion-clients)
can supply settings automatically. Without an active configuration adapter,
a detected unmanaged plugin stays read-only.
Installed and Missing indicate descriptor presence. For inspected
defaults, run the optional offline export tool on the original plugin.
Supply the absolute path to a trusted Oodle library for compressed assets
or a dash for uncompressed assets. The output directory must be new.

```powershell
.\build\reFrameworkBlueprintExport.exe $toc $trustedCodec $newDirectory
```

Copy the resulting DA_ModConfig.uasset and DA_ModMetaData.uasset files
when available into `Win64/reFramework/Blueprints/<PluginName>/`. Match
the exact descriptor stem. Regenerate these local snapshots after updates.
Remove that directory to remove the preview. The page shows authored
defaults. It neither reads nor writes the player's current save values.

## Acceptance checks

Keep two isolated profiles. For the independent run, verify the stock
game instance, remove original RML, UE4SS, FFVIIHook, and GameInstanceLoader
and inspect mounted packages for bundled RML implementations. Use a separate
profile with RML present to confirm coexistence and single ownership.

- Validate [the contract inventory](BlueprintContracts.md) including parents,
  typed interfaces, configuration objects, extensions, and event order.
- Load unchanged Modded Command Menu and Party Mod Manager with Party Fix.
  Verify a single registration and menu, controller input, PMM guest selection,
  field movement, battle, return to title, and map reentry.
- Read back live configuration. Change a setting, cancel, reset one, reset
  all, restart, and compare the saved values. Test both MemberControl states.
- Verify shutdown, missing dependencies, and duplicate ownership. Confirm
  original saves, mod archives, and stock Options navigation are intact.
- Retain Steam 1.005 as the iteration target. Repeat on 1.004 at finalization.
  Document additional compatibility limits per plugin and version.
