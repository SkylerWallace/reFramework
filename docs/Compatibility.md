# Compatibility and shared content

Use **Options → Mods → Compatibility** for a read-only snapshot. Reopen
Options to refresh. The page appears when there is content to inspect. The number beside
**Compatibility** counts issue rows at the last scan. One mod can cause
several issues. Shared packages alone do not count as failures.

**Failed** means a mod could not start in this session. Highlight it for
the reason. Check its files and requirements before trying again. If a
dependency failed, fix that mod first. The saved switch stays on. A failed
start alone does not trigger a restart prompt. To keep playing without the
mod, turn it off. Reopen Options to refresh the snapshot.

**Skipped** means discovery excluded a package. Highlight Duplicate mod ID
to see which ID is shared. Keep one copy enabled across the game and
external directories. For Invalid package, inspect the named folder's
manifest and saved settings. The trace has more detail when available.
A rejected directory switch leaves the previous report in place.

**Blocked** means a managed mod is enabled in the saved plan but cannot
load. Highlight the mod to see the failed requirement. Check required
versions, missing providers, conflicts, and startup phases before changing
load order. Reordering alone cannot satisfy a version mismatch. The report
is limited to 128 rows, including merge and shared package details.

The scanner reads package IDs from UE4 IoStore v2 and single-partition
v3 export-bundle entries under End/Mods, ~mods, and ~reFramework. It ignores
hidden cache directories. The scan covers installed archives before any
runtime substitutions. An overlap can be intentional. A shared package ID
does not prove a gameplay conflict or tell you which property changed.
PAK-only and unsupported sources need manual inspection. The scan is
bounded to 20,000 filesystem entries and 200,000 chunks. If a directory cannot be read, reLink counts it under **Unscanned** and
continues with the remaining directories. When the list exceeds 128 rows,
the page description gives the total and the number shown. Sources use paths relative to End, so two archives
named Main.utoc in separate folders remain distinct. Consult the settings
trace for additional overlaps. The opt-in [party host](PartyPreview.md)
also rejects a second owner of its verified packages before activation.
Ordinary package overlaps remain informational.

## Local compatibility patches

Bundle optional archive sets with an archive package. Keep its normal
archive in Packages. Place each patch in a separate child of Patches,
using one PAK or matching .pak, .utoc, and .ucas files per folder.

```json
{
  "schema": 2,
  "id": "example.party",
  "name": "Party example",
  "description": "Demonstrates local archive patch selection.",
  "management": {
    "type": "archive",
    "patches": [
      {
        "id": "example.party.gear",
        "path": "Patches/Gear",
        "requires": ["example.gear"]
      },
      {
        "id": "example.party.combined",
        "path": "Patches/Combined",
        "requires": ["example.gear", "example.moves"],
        "versions": { "example.moves": "2.0.0" },
        "supersedes": ["example.party.gear"]
      }
    ],
    "contributions": [
      { "kind": "party", "id": "guest", "label": "Guest", "reference": "GuestAsset" }
    ]
  }
}
```

Enabling the owner opts into its local archive patches. Requirements
reference other enabled, planned archive IDs. Version strings compare
exactly. Use only supported keys. The host does not infer game versions
or download files. Supersedence is transitive among eligible rules.
Duplicate patch IDs and cycles block deployment. Eligible patches are
staged after normal archives in owner load order and manifest order,
using the same Vortex, rollback, container, and filename checks. This
sets deployment order. Verify actual engine precedence for your assets.
Use unique container IDs even for patches.

After replacing packages externally, use the normal archive disable,
deploy, replace, and enable workflow. Restart for changes. The page reports
the saved selection on opening Options, not proof of successful activation.

## Legacy discovery

See [legacy mod discovery](LegacyDiscovery.md) for read-only matches,
loader requirements, duplicate proxy names, and local JSON definitions.
Identification grants no permission to load, deploy, or edit a mod.

## Native adapters

Standard DLLs keep using RF_Start and RF_Stop. A tested
[InitializeASI rule](LegacyDiscovery.md#use-an-original-dll-or-asi) allows an
original DLL or ASI in its own folder without a manifest or rename.

The existing manifest workflow also remains supported. For an x64 module
that explicitly documents a no-argument void InitializeASI export, use
`"management": {"type":"native","adapter":"initializeASI"}` and place
a copy named plugin.asi next to reFramework.json. Only install trusted
packages. Default starts compatible adapters automatically. It launches
at gameReady and remains resident until exit. No automatic DLL search,
arbitrary export selection, hot loading, or proxy emulation. DllMain can
execute when a trusted module loads, even if the export is missing.

UE4SS mods still use their own loader. reLink can run without UE4SS.
The menu calls ProcessEvent through the game entry even when another mod has already hooked it. reLink leaves that hook in place. Early verification locates the entry point
before optional loaders start. Live widget, signature, and receiver checks
are still required.

## Content declarations

Query RF_GetCatalog(RF_CATALOG_V1) from the host on the game thread after
startup. See sdk/Catalog.h. The installed query covers discoverable,
writable manifest packages. The active query covers enabled, active managed
packages. list returns the total and fills up to the supplied capacity.
Use a null kind for all entries. Copy results and refresh after changes.
The owner ID plus local ID forms a stable key, such as example.party:guest.
Display order follows active dependencies, load order, and declaration order.
Duplicate local IDs are rejected. References are opaque strings.

Supported kinds are ui, party, equipment, appearance, ability, dataobject,
and blueprint. Declarations appear in Compatibility. A surface owner still
needs to implement gameplay, persistence, and the actual destination UI.
Use the existing equipment API for live equipment pages where available.
No declarations modify saves, assign native player slots, or execute assets.

## Automatic Data Object merging

[Configure a merge profile](CookedMerge.md) for managed trios and their
matching vanilla tables. Open Options to recheck changed inputs. The
Compatibility page shows deployed groups, pending refreshes, and blocked
edits. A shared package ID can remain after successful merging. Unmanaged
overlaps and unrelated patches still require review.

## Offline Data Object merge

Use tools/reFrameworkMerge.exe on Windows with full UTF-8 CSV exports
from a known compatible editor. Column one must contain unique stable
row IDs. The following example combines two independent edits.

```powershell
.\tools\reFrameworkMerge.exe vanilla.csv merged.csv baseA.csv modA.csv baseB.csv modB.csv
```

Supply the baseline each author actually edited. The tool compares both
baselines to vanilla and refuses mismatches, schema changes, missing rows,
reordered base rows, duplicate IDs, and conflicting edits to one cell.
Identical edits coalesce. New rows must be appended. Array cells are opaque.
If two authors changed the same cell differently, resolve it explicitly
in a separate copy. Exit codes are 0 for success, 1 for invalid input or
output failure, and 2 for conflicts. Output must be a new .csv file.

CSV mode requires a known baseline and manual repacking. Review
the result, reimport, and repack it with the appropriate authoring tools,
then distribute the archive with a conditional rule. Never replace originals.

For supported raw IoStore sets see [Cooked Data Objects](CookedMerge.md).
The opt-in offline command creates verified archive copies. It does not
change the installed loadout or resolve arbitrary gameplay conflicts.

## Reunion and title Options

The native menu recognizes the stock title game instance and the
Blueprint game instance observed with Reunion. The [independent actor host](Blueprints.md)
uses a separate opt-in declaration. Verify the outer in the trace if
Mods is missing. Reunion needs its own startup configuration. For
the Party Fix profile, the game mounted the plugin PAKs without using
Reunion's game instance until the matching FFVIIHook loaded Engine.ini.
Neither is required by the standalone framework.

## Blueprint compatibility

See [the independent host](Blueprints.md) and [observed contracts](BlueprintContracts.md).
Existing RML plugins remain under their original loader's control. The
blueprint catalog kind still advertises references without creating actors.
The new managed actor entry point is separate from that catalog.

The optional UE4SS coexistence test exercised Chapter Select Plus and
StoryStepsCore. It did not load Party Fix, RML, or Party Mod Manager.
