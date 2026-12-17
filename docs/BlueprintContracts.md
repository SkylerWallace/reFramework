# Blueprint contracts for Batch 3.6

## What the archives establish

The Steam 1.005 compatibility fixtures use Reunion 1.2.0, Party Mod
Manager (PMM) 1.1.0, and Modded Command Menu 1.0.0-Beta. Here the term
**command menu** refers to FF7RModToolsAPI, separate from reFramework's
Options page. The data below is static evidence for those three versions.
It does not establish a callback sequence or a successful game run.

An unchanged PMM package imports a specific Blueprint parent and its
inherited functions. A new loader needs to resolve those exact objects
before creating the child. Reading the manifest, mounting an archive, or
presenting an Options entry alone cannot satisfy the contract.

## Interface declarations

The four interface packages are under `/FF7RML/Interfaces/`. The table
lists their 19 cooked UFunction exports. Arguments are in serialized field
order. An output here is a Blueprint out parameter. The package does
not mark it as a C++ return value.

| Interface | Functions | Inputs | Outputs |
| --- | --- | --- | --- |
| BPI_Mods | Activate, BindEvents, LoadData, PostGameInstanceInit, PostInit, Shutdown | None | None |
| BPI_Mods | OnNewChar | UObject* InBefore, UObject* InAfter, bool InNewCharacter | None |
| BPI_Mods | PrintToModLoader | FString Message | None |
| BPI_Mods | SaveData | EndSaveGame* InSave | None |
| BPI_Mods | SetConfig | BP_ModSaveGame_C* InConfig | None |
| BPI_Mods | GetConfig | None | BP_ModSaveGame_C* Config |
| BPI_Mods | IsDeactivated | None | bool Deactivated |
| BPI_Mods | OpenWidget | None | bool Success |
| BPI_ModConfigs | SetModExport | BP_ModExport_C* ModExport | None |
| BPI_ModObjects | PreInit, Init | None | None |
| BPI_ModObjects | DelayUntilNextTickCallback | int32 CallbackIndex | None |
| BPI_Modloaders | ReloadConfigs, RespawnMods | None | None |

`EndSaveGame` resolves to `/Script/EndDataBase.EndSaveGame`.
The two generated object types resolve to their assets in `/FF7RML/Classes`.
Keep the save and configuration object types distinct. Before dispatch,
check the live function owner, field types, flags, object classes, offsets,
parameter size, and instance lifetime. Never derive struct padding or the
dispatch order from this list.

## Imports that need compatible providers

Each of the seven packages below supplies at least one imported object
to both PMM and the command menu. Paths are relative to `/FF7RML`.

| Package | Why it matters |
| --- | --- |
| Classes/BP_ModActor | Parent, default scene root template, inherited callbacks |
| Classes/BP_ModExport | Runtime mod export type |
| FunctionLibs/BPFL_FF7RModLoader | Loader function library class |
| ModLoaders/BP_FF7RModLoader | Loader class |
| ModLoaders/Structs/PDA_ModConfig | Configuration asset type |
| ModLoaders/Structs/PDA_ModMetaData | Metadata asset type |
| ModLoaders/Structs/UDS_ModConfigOption | Typed option structure |

The command menu imports five additional Reunion packages directly.
These are `BP_EndGameInstance`, `Interfaces/BPI_Mods`,
`ModLoaders/BP_FF7RModLoader_Base`,
`ModLoaders/BP_FF7RModLoaderExtension_Base`, and
`ModLoaders/Structs/UDS_ModMetaData`. Check the extension and game
instance roles before claiming support for the command menu.

- PMM's `PartyModMenu_Singleton_C` derives from `BP_ModActor_C`.
  Its PostInit and IsDeactivated exports override the parent functions.
- The command menu's `BP_ModToolsAPISingleton_C` also derives from
  `BP_ModActor_C`. Its inherited function references include PostInit,
  PostGameInstanceInit, SaveData, LoadData, UserConstructionScript, and
  IsDeactivated. Its `BP_ModToolsAPIExtension_C` derives from
  `BP_FF7RModLoaderExtension_Base_C`.
- PMM directly references **21 separate command menu packages**, including
  the extension, singleton, menu interface, delegate, input enums, bitmasks,
  and rich text style. Replacing the command menu itself is a separate
  compatibility task from providing the Reunion imports.

These counts cover direct cross-package object references in the supplied
assets. Transitive references, soft paths, runtime lookups, and save data
can require more. The existence of a reference does not prove its
execution at any particular point in the game.

## Configuration defaults

Both plugins carry a `MetaData/DA_ModConfig` export with a
`ModConfiguration` map from names to tagged structures. Use stable keys
for persistence. Labels can change. Compare against the actual saved
state before displaying an active setting. The following values are
authored defaults, not observed player selections.

| Plugin | Key | Type | Default |
| --- | --- | --- | --- |
| PMM | MemberControl | Bool | Off |
| PMM | OverrideOptions | Bool | On |
| PMM | DebugOptions | Bool | Off |
| PMM | BrokenOptions | Bool | Off |
| PMM | CommandMenuName | String | Party Mod Manager |
| Command menu | SquareMenuTrigger | Bool | On |
| Command menu | ActiveIsDefault | Bool | Off |
| Command menu | DebugInputTimer | Float | 5.0 |

Test MemberControl in both states when investigating guest visibility.
The default alone cannot explain the missing guest list. The float
default does not define a slider range or step. Do not expose an editable
setting until the provider supports applying and reading back its value.

## Offline provider check

Use [the verifier](../tools/check_blueprint_provider.py) before any isolated
experiment with a new provider. This development tool reads local UE4.26
IoStore v2 mod archives. Keep the original Reunion 1.2.0 reference outside
the independent profile. The tool compares data in memory and leaves all
assets untouched. Python, the reference, and the codec are unnecessary
for framework startup.

Supply paths to the original reference, the independently built candidate,
and both unchanged consumer `.utoc` files. Each needs its matching `.ucas`
beside it. For compressed fixtures use 64-bit Windows Python and the
absolute path to a trusted local Oodle DLL. Keep the DLL outside any
untrusted mod directory. Omit `--oodle` for raw blocks.

```powershell
python -B tools/check_blueprint_provider.py --reference $originalToc --provider $candidateToc --consumer $pmmToc --consumer $commandToc --oodle $trustedCodec
if ($LASTEXITCODE -ne 0) { throw 'Stop the provider experiment' }
```

Exit 0 means the selected static checks passed. Exit 1 reports mismatches.
Exit 2 reports invalid inputs or an incomplete comparison. Use `--json` to
inspect package IDs, object IDs, ownership, and individual consumer counts.
Treat any nonzero result as a blocker. Check the reference identity and
expected counts independently when updating a fixture.

| Original consumer | Direct Reunion packages | Distinct imported objects |
| --- | ---: | ---: |
| Party Mod Manager | 7 | 16 |
| Modded Command Menu | 12 | 31 |
| Both | 12 | 31 |

The combined case also checks 17 related exports. These cover the 13
`BPI_Mods` methods, `GetModLoader`, `GetModExports`, `UDS_Dependencies`, and
`UDE_ModConfigType`. The two loader functions are included because their
names occur in clients importing the respective classes. A name match
alone does not prove a call. The verifier checks parent, class, outer,
template, selected function flags, and parameters, data asset fields,
structure GUIDs, field names and types, and configuration enum values.

The checker reports a difference in `FUNC_HasDefaults` separately when
the function has local variables. The UE4.26 Kismet compiler sets this
flag while initializing non-parameter properties. In the independent
`GetModLoader` implementation a temporary widget array accounts for it.
All parameter comparisons and other function flag checks still apply.
See `Editor/KismetCompiler/Private/KismetCompiler.cpp` where the compiler
sets `FirstPropertyToInit` and `FUNC_HasDefaults`.

As controls, compare the original reference to itself with both clients,
then substitute the independent candidate. For the cleaned retroFITS
preview, pass its single `--consumer` in place of the pair. The original
one-bundle empty parent resolves all three imports but fails the graph
check. Its child requests source bundle 1, and only bundle 0 exists. The
corrected two-bundle control passes. Keep the invalid case offline.
A source of -1 in the paired clients is a sentinel, so this index check
cannot establish the timing of their dependencies.

The verifier checks store metadata, bundle commands, and graph endpoints
within the supplied set. It only attributes imports known to the reference.
It cannot validate arbitrary game dependencies, executable code, script
behavior, dynamically accessed properties, callback timing, world lifetime,
or save compatibility. A passing report does not enable a plugin or verify
independence. Use the [runtime acceptance checks](Blueprints.md#acceptance-checks)
separately.

## Evidence and repeatability

REA archive evidence
`ev_36b030bd6469f4c83f2bfd4c77d784a58aae50f4e05ba5bf87824c85a4d83207`
identified the Reunion ZIP and verified the container entries. For all
three mods the lab UTOC and UCAS files matched the respective source ZIP
contents byte for byte. The following SHA-256 values identify the UCAS
payloads for future checks.

| Archive | SHA-256 |
| --- | --- |
| FF7RML | `6774872fd7456f23b2e437f7230ac0cd07ef18dc277eb1eba00a0867cfa0758a` |
| PartyModMenu | `f129cec09c393ea1b8f1321cbea91c2bc674f19baea96a126338722ec47438af` |
| FF7RModToolsAPI | `6f7722a5208cfef5ea90c82cdaf30c737f9976cae1d866c62f1c40c2d9d3bbd4` |

1. With a UE4.26 IoStore and Zen reader, enumerate the 77, 71, and 44
   named uasset packages respectively. Match the import IDs to exported
   global object IDs across the three sets. Check the superclass indices
   separately. Exclude null IDs. Count distinct source packages.
2. Resolve native script object IDs through Steam 1.005's global script
   object table and name batch. Find interface exports of class
   `/Script/CoreUObject.Function`. Walk payloads from the end of the Zen
   graph using serialized export sizes. The original uncooked offsets do
   not locate payloads in these containers.
3. Read the serialized property records. Resolve property names, types,
   and object class references through the package tables. Input fields
   had flags `0x94`, output fields `0x180`. The decoded property list
   ended with exactly 23 bytes of function trailer for every interface
   function in this sample. Treat this as an observation for rechecking
   these assets, never as a game-wide layout constant.
4. Decode the two tagged config maps and verify that all entries end at
   the declared map boundary. The observed enum suffixes 0, 2, and 3
   select Boolean, floating point, and string defaults. Recheck unfamiliar
   enum values against the schema.
5. Record separate runtime results for startup, world changes, repeated
   menu entry, save and reload, shutdown, and coexistence. Check both
   missing providers and duplicate ownership before enabling a new path.

## Field lookup in the command menu beta

The cooked Get Mod Tools API function references GetModLoader,
ModActorClasses, ModActors, and Extension. Populating the two export
arrays alone leaves an incomplete lookup. Register the actual actor
class in the same position as each ModActors entry. Verify class
identity, the singleton's Extension field, and the provider's Extensions
array before interpreting input behavior. Check the in-field command
actor diagnostics separately from initialization callbacks.
