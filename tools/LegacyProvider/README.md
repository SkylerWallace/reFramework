# Legacy Blueprint provider

This is an experimental authoring tool for unmodified Party Mod Manager and
Modded Command Menu on Steam 1.005. The normal reFramework build and startup
do not depend on the editor, this module, RFEvents, or Reunion Mod Loader.

The editor generates original Blueprint assets from their public compatibility
contracts. It does not extract, modify, or include another loader's implementation.
The `FF7RML` package name is required by the client imports. Never mount two
providers for that namespace, including a copy embedded in another plugin.
Use an isolated test profile. The build scripts neither deploy nor launch a game.

## Build in a fresh project

Use Windows PowerShell 7, Visual Studio 2022 with MSVC x64 and a Windows SDK,
and matching RebirthEngineV5 Win64 Development editor and End.uproject
templates for UE 4.26.2. The editor needs PackagePlugin, PythonScriptPlugin,
and EditorScriptingUtilities enabled. The template needs its prebuilt project
binaries and plugins, source, build metadata, and configuration. Use a trusted
clean template with no legacy packages, game-instance overrides, or configured
deployment steps. Do not point the destination inside the template.

Run these commands from this directory, replacing the paths with local ones.
The Engine path contains Binaries, Build, Source, and Intermediate. The template
path contains End.uproject. Each destination must be new.

```powershell
$inputs = @{
    Engine   = 'D:\RebirthEngineV5\Windows\Engine'
    Template = 'D:\FF7R2UProj\FF7R2UProj'
    VcVars   = 'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
}
.\Build-Provider.ps1 @inputs -Package RFSettings -Destination D:\RFBuild\Settings
.\Build-Provider.ps1 @inputs -Package RFEvents -Destination D:\RFBuild\Events
.\Build-Provider.ps1 @inputs -Package FF7RML -Destination D:\RFBuild\Provider
```

The tested MSVC route uses the matching editor import libraries and generated
headers to compile an editor-only plugin. Its compiler defines belong to this
custom editor build. For a different build use UnrealBuildTool by omitting
`VcVars`. That path needs all UnrealBuildTool prerequisites including the
.NET Framework SDK. It has not been verified in this environment.

The script copies project scaffolding into a new tree without copying
Content, Mods, DerivedDataCache, or Saved. It creates an empty plugin, runs
the authoring commandlet, checks the asset count, and packages it. FF7RML
also runs a second commandlet to reload and exercise generated Blueprint
bytecode. Check Author.log, Check.log, Cook.log, and Saved/Logs/End.log
inside the new project. A cold shader cache can take several minutes.
The resulting ZIP is under Saved/ArchivedPlugins/<package>/. Use the
archive contract checker after every cook. Editor-generated GUIDs mean a
new ZIP need not be byte-identical.

## What the fixtures do

- RFSettings builds an independent settings Actor. Open the generated
  `Mods/RFSettings/Content/BP_RFSettings.uasset` in the matching editor.
  Extract the cooked ZIP into `End/Mods/RFSettings` and place the
  [example manifest](../../examples/RFSettings/reFramework.json) beside
  the descriptor. See [the pin contract](../../docs/BlueprintConfig.md#direct-actor-settings).
- RFEvents has one independent actor at `/RFEvents/BP_RFEvents.BP_RFEvents_C`.
  It exports six empty lifecycle methods for checking native dispatch.
- FF7RML creates 18 packages, including the parent actor, four interfaces,
  loader widget types, typed option and metadata records, data asset classes,
  an enum, mod export class, and function library. See
  [Blueprint contracts](../../docs/BlueprintContracts.md) for the ABI.
- RFProviderEditor.cpp builds the declarations and a world-scoped loader
  lookup. Registration.inl builds the registry and boolean access graphs.
  EditorChecks.inl invokes those graphs in a disposable commandlet world.

The native host creates exactly one instance of
`/FF7RML/ModLoaders/BP_FF7RModLoader.BP_FF7RModLoader_C` per world and retains
it. The widget has no visual content. GetModLoader searches that world and
returns no selection if two instances exist. No game instance replacement
is needed for this lookup.

After spawning an actor and before lifecycle callbacks, invoke
`RF_Register(Actor: AActor*, Config: UObject*, Meta: UObject*, Name: FName, ActorType: Class<BP_ModActor>)`.
All inputs are required. Supply the legacy actor subtype and the matching
PDA_ModConfig and PDA_ModMetaData assets. The host must provide unique
mod names, as the two maps use that name as their key. The graph rejects
invalid casts and repeated registration of an actor. It sets the actor's
ModLoader, ModName, and ModConfig, creates a BP_ModExport with ModObject
pointing to the actor via BPI_Mods, and populates ModActors, ModActorClasses, ModExports,
ModConfig, and ModMetaData. GetModExports returns the registered array. The host
supplies the actual class of the live actor. The classes and actors must
remain index-aligned for the original Get Mod Tools API lookup.

`RF_GetBool(Config: UObject*, Key: FName, out Value: bool, out Found: bool)`
reads the loaded option record. Only consume Value when Found is true.
`RF_SetBool(Config: UObject*, Key: FName, Value: bool)` updates an existing
boolean's DefaultBool field in memory. Other keys and other types are left
alone. Read back to confirm success. Retain authored defaults separately
before applying user values. Persistence belongs to the host. These graphs
do not rewrite any mod archive or save file.

## Limits and checks

The editor test covers registration rejection, ordered registration of two
actors, map keys, interface references, lookup ambiguity, both boolean write
directions, invalid keys, wrong types, and preservation of unrelated fields.
These checks do not exercise live command-menu input or party changes.

RF_AddExtension accepts the typed extension widget once, assigns ModLoader,
and retains it in Extensions. GetSubLoaders resolves that registry in the
current world. The editor checks invalid and repeated inputs and lookup.
The host creates the command menu extension explicitly and dispatches
PreInit and PostInit. General extension discovery and controller behavior
remain open. Several lifecycle parent methods and helper functions
are declarations with default behavior, including save/load,
Get Game State, and metadata/path helpers. A child can override them.
The presence of the declarations does not imply those services are working.
Float, string, and integer writes are unsupported. Keep gameplay, persistence,
shutdown, coexistence, and version coverage open until verified independently.

