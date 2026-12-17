# Cooked Data Object merging

Use a local merge profile or the offline author tool when two Rebirth mods replace a supported
resident table. It reads the original IoStore sets and creates new copies.
Only the managed workflow schedules deployment on exit. The
Compatibility page still reports package overlaps even when their bytes
agree. The [CSV workflow](Compatibility.md) remains available.

## Automatic merging in the manager

This is opt-in per group. Use managed **archive** packages in the game
or an external library. A normal package contains a reFramework.json
manifest and one original trio in Packages. Leave DLL and Blueprint
dependencies in their required locations. The merger itself is standalone.
Do not deploy the same archive twice through Vortex and reFramework.

For the tested group, give Party Fix the manifest below. Use a separate
package with ID `streamguardsword` for ZCBusterSplit_Data_P and one with
ID `guardianblade` for its visual companion. Only the first two share
CharaSpec. The internal Nail Bat identifiers in the data are used for
Zack’s sword. Test the visual change on Zack. Enable the companion alongside the sword.

```json
{
  "schema": 2,
  "id": "partyfix",
  "name": "Party Fix",
  "description": "Party Fix main archive",
  "management": { "type": "archive", "preserveName": true }
}
```

Under End/Binaries/Win64/reFramework create the following local files.
Supply the original raw tables described below and keep them private.

```text
Merges/
  party.txt
  partyfix/
    BattlePlayerParameter.uasset
    CharaSpec.uasset
    PlayerParameter.uasset
    PlayerTable.uasset
  streamguardsword/
    CharaSpec.uasset
```

From the matching Win64 directory, after confirming the baseline belongs
to this game build, create the new profile once. This example assumes the
folder exists. Do not repin a changed executable without verifying the
originals and checking the author baselines first.

```powershell
$gameHash = (Get-FileHash .\ff7rebirth_.exe -Algorithm SHA256).Hash.ToLowerInvariant()
@($gameHash, 'partyfix', 'streamguardsword') |
  Out-File .\reFramework\Merges\party.txt -Encoding ascii -NoClobber
```

The file contains the lowercase executable SHA-256 followed by two to
eight lowercase manifest IDs. Put the primary first. Use separate .txt
files for independent groups, up to 32. A participating archive can only
belong to one active group. Two enabled secondaries require the primary.
A single enabled member uses its original files. Adding or disabling a
member changes which inputs are merged. Disable managed archives before
uninstalling their manifests.

1. Open Options → Mods and enable the packages. Reopen Options after
   replacing a source or changing profiles outside the game.
2. Check Compatibility. A blocked row explains the rejected edit,
   including the row and property for a conflicting cell. A deployed row
   describes the previous successful deployment until the game exits.
   A shared ID can still appear because each copy carries the same table.
3. Restart when prompted. The host rechecks the plan after exit. A failed
   merge leaves the previous deployment intact. Fix the inputs before
   retrying. Reopen Options after restart to check the deployed group.

The cache lives under End/reFramework-merge-cache, outside the mount
paths. The key covers the writer revision, pinned build, active IDs,
filenames, source trios, and baseline contents. Cache hits require matching
output hashes. Archive deployment uses verified copies for merged sets.
A damaged cache blocks deployment. Move its affected directory out of
the cache with the game closed, then reopen Options to regenerate.
Old entries can occupy disk space. The framework does not automatically
delete them. Changing unrelated unmanaged files does not trigger a merge.

The first check can take time on large profiles. Rechecks run on managed
archive changes and when Options builds the compatibility snapshot.
Verify the results before using a real save. No baseline is inferred from
an archive's date or name.

## Party Fix offline example

1. Extract the main Party Fix 1.01 trio and keep each mod's matching
   .pak, .utoc, and .ucas together. Leave Vortex staging and game files alone.
2. Get raw Zen packages from the unmodified game archives with an IoStore
   extractor that preserves original export bytes. The target folder needs
   BattlePlayerParameter.uasset, CharaSpec.uasset, PlayerParameter.uasset,
   and PlayerTable.uasset from DataObject/Resident on Steam 1.005.
   Converted legacy .uasset/.uexp pairs and JSON dumps cannot be used.
3. For StreamGuardSword's ZCBusterSplit_Data_P version tested here, use
   CharaSpec.uasset from Steam 1.004 as the author baseline. Confirm the
   provenance of every baseline. Matching serialization alone cannot
   establish a game build or detect every incorrect baseline.
4. Choose a new, empty destination **name** outside any managed game or
   mod folder. Run the following from the unpacked SDK.

```powershell
.\tools\reFrameworkMerge.exe --cooked .\Base105 .\Combined `
  .\PartyFix\PartyFix_P.utoc .\Base104\CharaSpec.uasset `
  .\StreamGuardSword\ZCBusterSplit_Data_P.utoc
```

The first argument after the switch is the target game's baseline folder,
then the new output path, and the primary archive. Each subsequent pair
is an author's baseline folder or single table file and a secondary
archive. Use the mod with row additions as primary. Keep its serialization
compatible with the target. Use one primary and up to seven secondaries.

For each table present in the primary, supply its matching vanilla file.
Each secondary must overlap the primary on at least one supported table.
Compare each changed field with both its own vanilla value and the target.
Identical values coalesce. Diverging changes to the same field or changing
a field the game itself revised cause a conflict. Treat an array as one
value. The tool reports the table, row, and field. Resolve conflicts with
an explicit author patch. Never infer intent from load order.

The output contains replacement archive sets with their original names
and container IDs. Each copy of a shared table contains identical merged
bytes. Keep the sets together and **do not mount the source sets alongside
them**. Rebuild from originals if any participant or game build changes.
Test only in an isolated profile. Companion assets and mod dependencies
still need their own compatibility checks. Legacy meshes stay within the
responsibility of retroFITS.

## Scope and limits

- Only the four resident tables above, single-export UE4 Zen images, and
  tightly packed, raw, unsigned single-part v2 IoStore sets with 64 KiB
  blocks. Input UCAS total is limited to 256 MiB. The new package must
  fit the same number of virtual blocks as each original.
- The primary supplies the row map, names, references, and added rows.
  Secondary edits can change byte, integer, float, and frozen string
  fields and arrays of these types. Secondary row additions, deletions,
  FName rewrites, and unsupported overlaps require manual work.
- Checks include package identity, schema, row keys, dependencies, array
  bounds, table hashes, on-disk readback, and a fresh parse. They cannot
  validate gameplay meaning, arbitrary companion files, or PAK-only conflicts.
  These are tools for trusted local authoring inputs.
- A successful run exits 0. Invalid input or write failure exits 1.
  A conflicting cell exits 2. No result is published on failure. A failed
  disk write can leave a sibling .partial folder for manual inspection.
  Keep it outside the load path.
- The implementation checks field layouts and package names against the
  baseline. No executable addresses, runtime hooks, UE4SS, or Python are
  required by the merger.

## Validation boundary

Offline readback of Party Fix 1.01 and StreamGuardSword retained eight
character edits, added two Nail Bat effect and sound edits, and retained
eleven 1.005 differences from 1.004. Both copies matched all 120,394
CharaSpec cells. The other 1,564 named packages and both PAKs were
unchanged. This includes the primary's 198 added PlayerParameter rows
and two added BattlePlayerParameter rows. The managed deployment matched this result. Secondary edits on the
other three real tables remain open. See the regression plan for live checks.
