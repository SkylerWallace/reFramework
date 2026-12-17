# Legacy mod discovery

Open **Options → Mods → Compatibility**. The **Legacy findings** section lists files found when Options opened. Select a row for the relative path and advice. Reopen Options after changing files or library settings. An external entry number counts active libraries in scan order.

This inventory is read-only. A [tested DLL adapter](#use-an-original-dll-or-asi) can add a separate managed page. It never loads a DLL, spawns a Blueprint, changes a manifest, deploys a file, or transfers ownership from Vortex. Keep using the original loader unless you have a tested adapter. Existing managed packages and [automatic archives](AutomaticArchives.md) keep their normal behavior.

For original Blueprint plugins see [Blueprint Compatibility](ReunionClients.md).
The independent host can offer one managed group for verified clients.
An entry in Legacy findings alone never starts an actor.
For [Dresscode with original Reunion](ReunionClients.md#dresscode-with-original-reunion),
check its Mods page in the field for the game instance and actor status.

## Vortex deployments

In **Legacy findings**, look for **Managed by Vortex**. A bundle such as
Chapter Select Plus has one heading with its DLL, script entry points, and
archive indexes beneath it. Select a component to see its relative path
and any build-specific warning. A single component uses one row. Its
details identify the package even when a compatibility warning takes
priority. The count covers matching components, so an IoStore index
and its companion PAK from the same package count once.

If several downloads have the same displayed title, a single unlisted
plugin can use its descriptor filename without the extension. For example,
two downloads named `Version 1.005` appear as **BahamutStaff** and
**BahamutBoomerang**. Their details retain the Vortex title and inferred
Nexus information. A file warning still takes priority.

reFramework checks Rebirth v1 hardlink receipts in recognized roots.
It compares the deployment destination and source against Windows link
names for files it found independently. It never follows a receipt to
open staging files. Links are checked once per inventory scan. Reopen
Options after changing deployments. A copied replacement, missing link,
conflicting claim, or unsupported method keeps the ordinary ownership
protections and receives no verified package attribution.

The package label comes from the staging folder name. Version and Nexus
number are estimates from recognizable download names. A hardlink shows
which files share storage. Only exact fingerprints identify known builds.
Metadata does not grant approval, change load order, or enable a loader.
Use Vortex to deploy or remove these packages. No Vortex database access,
extension, account, or network connection is needed.

## Reading a finding

| Result | Meaning |
| --- | --- |
| File match | The DLL or ASI filename and SHA-256 match one definition. This says nothing about approval or execution. |
| Adapter available | This exact build qualifies for a separate Mods entry. Check its Enabled setting and restart to apply changes. |
| Adapter blocked | Verify the package layout, ownership, and exported entry point. |
| Descriptor match or Index match | Only the .uplugin descriptor or .utoc index matched. Check the other files separately. |
| Unlisted or Unknown build | No rule for that name, or different bytes. No adapter is inferred. |
| Check requirements | At least one required definition has no matching file in the installed game folders. Library copies do not satisfy it. A mod might use a different provider or version. |
| Check conflict or Multiple copies | Review other matched files. A second file on disk does not prove two mods are running. |
| Proxy name clash | Two candidates use the same common proxy name. Keep them separate and check loader instructions before installing. |
| Ambiguous rules | Two or more definitions match the same file. None wins. Remove the duplicate definition. |
| Invalid, Not checked, or Incomplete | Review the indicated JSON file, path, size, or scan limits. |

The built-in database covers fingerprints for Reunion, the independent party provider, Modded Command Menu, Party Mod Manager, UE4SS and its proxy, the 1.005 fix, Kismet Debugger, FFVIIHook, the original Reunion menu, Dresscode, Party Fix and its optional components, StoryStepsCore, and Chapter Select Plus. See the [compatibility matrix in the source repository](https://github.com/SkylerWallace/reFramework/blob/main/docs/RealModValidation.md#legacy-compatibility-matrix) for the scope of the checks. They come from the Steam 1.005 test profiles. Matching provider descriptors cannot establish that the provider owns every package. Use the [independent party checks](PartyPreview.md) for that group.

## Add a local definition

Place one UTF-8 JSON file per fingerprint in `End/Binaries/Win64/reFramework/Compatibility`. Create the folder if needed. This file belongs to the framework installation and applies across profiles. No editor, compiler, or changes to the original download are required.

```json
{
  "schema": 1,
  "id": "example.canyonduds",
  "name": "Nanaki Canyon Duds",
  "file": "Nanaki_CanyonDuds.uplugin",
  "sha256": "97ed81595c5eeccd1395023faf837314776b8a82714b8f505de837f783e2d8e3",
  "version": "1.0.0",
  "note": "Outfit descriptor only. Keep the original plugin folder and archive set together."
}
```

Use PowerShell to calculate the SHA-256 of a known reference file.

```powershell
Get-FileHash -LiteralPath .\Nanaki_CanyonDuds.uplugin -Algorithm SHA256
```

- Required fields are `schema` (1), `id` (1–48 lowercase ASCII letters, digits, periods, underscores, or hyphens), `name` (1–28 characters), `file` (a basename up to 128 characters), `sha256` (64 hex digits), and `note` (1–120 characters). Use .dll, .asi, .uplugin, or .utoc. Filenames and hashes compare without case sensitivity.
- Optional `version` is a display string up to 24 characters. Use a separate fingerprint for a new build. Never treat a match as a guarantee that a mod works on the current game version.
- Optional `requires`, `oneOf`, and `conflicts` are arrays of up to eight distinct other IDs each. For example, `"requires": ["commands"], "oneOf": ["reunion", "party.provider"]` checks for the command menu plus either provider. These are indications from installed files only. They do not change the startup plan.
- Optional `sibling` names the ID of a second definition to match in the **same folder**. Use it for a read-only DLL rule when a loader ships a `main.dll` and a separate implementation DLL. For example, the Party Fix entry references `"sibling": "partyfix.chocobo"`. A helper in a different mod's folder cannot satisfy this condition. A self-reference or combining this field with an adapter is invalid.
- Unknown keys, empty text, control characters, angle brackets, and dollar signs are rejected. Rules cannot specify paths, commands, code, configuration writes, or launch options. The database accepts at most 128 local JSON files of 64 KiB each in a directory of up to 512 entries.

## Use an original DLL or ASI

This adapter is for trusted x64 mods whose documented startup function is
`extern "C" void InitializeASI()` and which support starting at Game Ready.
A compatibility maintainer can supply a small definition for a tested build.
The original author can keep the existing filename and distribution. A
matching definition makes a mod **available**. Only the player can turn it on.

1. Put the original file in its own folder under `reFramework/Mods` or an
   active external library's `Mods` folder. Keep it out of Win64 and other
   loaders' startup folders. Keep any ordinary text and INI files beside it.
2. Install the definition in `Win64/reFramework/Compatibility`. In Options →
   Mods → Compatibility look for **Adapter available**. Confirm the location.
3. Open its separate page under **Mods**, verify the name and hash prefix,
   then turn **Enabled** on. Use **Load Order → Game Ready** to set its
   position. Restart to apply. Disabling or reordering also takes a restart.
4. Check the startup trace for `MCM plugin id=legacy.<id> running=1`.
   This records a return from InitializeASI. Verify the mod's behavior separately.

### Definition example

This PowerShell example prints a rule for the test DLL produced by
`TestBatch.cmd`. Run from the repository root. Save the output as
`Counter.json` in the Compatibility folder. The example DLL only logs a
test message. Use real definitions only for builds with a verified startup
contract. A filename or export alone cannot verify the function signature.

```powershell
$client = Get-Item -LiteralPath .\build\AdapterCounter.dll
[ordered]@{
    schema = 1
    id = 'counter'
    name = 'Adapter Counter'
    file = $client.Name
    sha256 = (Get-FileHash -LiteralPath $client.FullName -Algorithm SHA256).Hash
    adapter = 'initializeASI'
    note = 'Test-only initialization counter.'
} | ConvertTo-Json
```

Use a stable ID across builds. The managed ID has a `legacy.` prefix.
Matching rules for different versions can share an ID, but only one installed
copy can be managed. An exact adapter match starts in Default unless you
turned it off. A different build needs a matching definition. Each profile
stores its own choices. Removing the binary or rule prevents the next start.

### Limits

- Only the fixed `initializeASI` adapter is accepted. No DLL loading during
  discovery. No arbitrary callbacks, proxy chaining, hot unload, or UE4SS
  emulation. A loaded native mod runs with game process privileges.
- The package folder must contain just one native module and up to 255
  supporting files, with no subfolders, other packages, links, or manifests.
  Vortex-owned, uncertain, and staging folders stay outside this adapter.
- Common proxy names, reserved runtime names, built-in fingerprints, foreign
  architectures, managed assemblies, and forwarded or missing exports are
  ineligible. Keep using the documented loader for unsupported mods.
- Missing requirements, conflicts, duplicate matching copies, ambiguous rules,
  or an incomplete scan prevent activation. Dependency checks use file
  presence. They cannot guarantee that another loader initialized a mod.
- The ten original built-in entries remain informational. The test DLL is a
  reproducible example. No third-party binary ships with this feature.

## Locations and limits

- The game Win64 folder includes ASIs, common proxy filenames, and files named by rules. The bootstrap names D3DCompiler_43.dll and reFramework.dll are reserved here. A generic DLL in Win64 needs a definition or a verified Vortex hardlink.
- The scanner checks Win64/ue4ss and its Mods folders including each mod's dlls subfolder. End/Mods includes plugin descriptors and native candidates. Under End/Content/Paks/~mods the scanner checks named .utoc indexes. Verified Vortex deployments also contribute other .utoc indexes, PAKs, and UE4SS Mods entry points at Scripts/main.lua.
- The dedicated reFramework/Mods folder and active external Mods directories include DLLs, ASIs, plugin descriptors, and named indexes. Files may be at the root, one directory down, or in a mod's dlls folder. Manifest-managed subfolders are excluded. Reparse points and hidden dot directories are skipped.
- A scan examines up to 4,096 entries, 512 regular candidates, and up to 512 additional Vortex components. Only files named in the catalog are hashed, up to 32 MiB per file and 64 MiB in total per scan. Existing compatibility rows take priority within the native 128-row limit. The log lists the findings even when the page fills.
