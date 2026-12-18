# Archive startup and ownership

[Automatic archive detection](AutomaticArchives.md) handles ordinary PAK
and IoStore sets. Use a manifest for explicit package rules. Use a native
handler only when a mod must inspect or prepare a file before the game
mounts it. The standalone framework requires no other mods. It does not
convert meshes or unload files already in use. [Data Object merging](Compatibility.md)
is a separate opt-in deployment step.

## Repeat plugin scans

For two builds named like `Example` and `Example1.004` in End/Mods, the
folder matching the plugin name takes precedence when both descriptors
are identical, the standard IoStore trios share a container ID, and the
matching folder is enabled. The alternate request goes through the same
handlers and integrity checks as the matching folder. Compatibility
shows a warning. Keep one version installed to avoid ambiguity.

The game chooses the initial plugin sequence. The framework preserves
incoming priorities unless the player changes archive order. During
startup, a second scan of a successfully mounted IoStore plugin at the
same normalized path, container ID, and priority skips preparation and
mounting. This keeps a reversed second scan from changing precedence.
Failed requests can retry. Runtime requests remain independent. The
report counts these repeats separately from identical copies.

When multiple loose IoStore sets share an automatic ID, the same root,
and identical PAK, UTOC, and UCAS contents, they share one switch and
rank. This applies only to plain loose sets without separate metadata.
The shortest path and then lexical order determine the menu representative.
The engine still supplies the first mount. Distinct builds and uncertain
ownership keep the existing conflict checks.

## Archive integrity before mounting

Open **Options → Mods → Compatibility** after an incomplete startup.
A **Blocked** row gives the original package name and the reason. A
replacement failure refers to the prepared copy. Update or disable the
affected mod and restart. A legacy **Index match** identifies a known
UTOC file. It cannot certify its UCAS data or override a blocked mount.

### Pass, warn, and block

The host checks the original before handlers run and checks a selected
replacement before handing it to Unreal. All routes use the same policy.

- **Pass** sends the archive through the normal loading process. For
  codecs such as Oodle, the log records the limited range check.
- **Warn** lets the game try the archive. Examples include unfamiliar
  layouts, unsupported inspection sizes, and Zlib decode or checksum
  failures. Compatibility and the bug report show the reason. A warning
  alone does not prevent a successful startup checkpoint. A native
  rejection still counts as a failure. An unreadable archive can crash
  the game even after the game accepts the mount.
- **Block** skips the affected archive for missing or empty files,
  truncated tables or blocks, impossible ranges or counts, and
  conflicting container identities. A failed mount releases its claim.
  The previous checkpoint stays intact after an incomplete startup.

Safe Mode, player choices, dependencies, required conversions, and
handler vetoes still apply. reLink never rewrites the original archive.
A shared name with distinct container IDs can warn when both sources
have separate destinations. Actual destination collisions remain blocked.
At startup, a failed managed package skips its dependents, a failed
patch leaves its base available, and a failed merge prevents remaining
members of that group from starting. Unrelated packages continue.
Changes to deployments still require a valid complete plan.

### Coverage

- Loose, managed, and plugin routes share the same check. Ordinary PAKs
  without IoStore companions pass through. Base game archives stay outside
  these routes.
- For single-part Rebirth IoStore v2 and v3 with 64 KiB blocks, check the
  index tables, container identity, and physical bounds of header blocks.
  Raw and Zlib headers also receive package table checks. Zlib decoding
  checks the stream, decoded size, and Adler-32 using the statically linked
  [puff decoder](../third_party/puff/README.md).
- Other codecs, including Oodle, receive block range checks only. Unknown
  layouts and records outside the supported limits (16 MiB of index
  tables or 8 MiB of container header) have limited coverage. The log
  records partial checks. They do not by themselves block the archive.
  This check does not verify asset payloads, gameplay compatibility, or
  dependent scripts.

## Register an observer

Build the [example](../examples/ArchiveObserver/ArchiveObserver.cpp) with
TestBatch.cmd. Place its manifest and reFrameworkPlugin.dll together in
one Win64/reFramework/Mods/ArchiveObserver directory. Launch with the
Default profile for [automatic startup](Management.md#native-startup-and-updates).
The example counts
requests and mount results in memory. It does not change any archive.

```json
{
  "schema": 2,
  "id": "example.archiveobserver",
  "name": "Archive Observer",
  "description": "Counts native mount results at startup. Toggle changes require a restart.",
  "management": { "type": "native", "phase": "preMount", "order": 2 }
}
```

Use [Archives.h](../sdk/Archives.h) for the versioned C interface.
Export RF_PreMount and return 1 after registering successfully. The host
discards registrations made by a failing entry point. Keep the handler ID,
user data, and functions valid until process exit. The host copies the
handler struct. Keep DllMain minimal. Avoid calling game UI or trying to
mount files from prepare or completed.

| management.phase | When the host calls the plugin |
| --- | --- |
| preMount | RF_PreMount at the first verified native mount route, before forwarding the request |
| postMount | RF_Start during title setup, before the native equipment provider starts |
| gameReady | RF_Start at normal startup after provider setup, the default |
| uiReady | RF_Start after gameReady plugins, during menu initialization |

PreMount and postMount changes require restarting. A dependency cannot
start later than its consumer. Runtime begins after uiReady. PostMount is
a startup milestone. The game can still load other archives later. If a
verified route never runs, the host skips preMount. Check the log before
relying on early interception after a game update.

## One owner for each request

The host recognizes plugin archives in End/Mods and loose or managed
archives in End/Content/Paks/~mods and ~reFramework. It passes through
unrelated game paths. Two independently verified native routes share a
registry. Initialization requires both routes to validate. Only the host
calls the game loader. Mount points stay intact. The host snapshots
profile choices before scanning and skips disabled in-place archives
before dispatch to handlers. Installing a local or external archive alone preserves
the incoming priority of each in-place archive. With an
explicit order and in-place archives, the host adds the resolved archive
rank to native priority for eligible in-place and generated names.
Fixed deployment names and unrelated paths keep native priority.
This does not guarantee precedence across different native priority tiers.

Handlers run in ascending priority order with case-insensitive ID as the
tie breaker. The request includes the deployed path, original filename,
priority, origin, and available IoStore container ID. Managed archives
normally have generated filenames. Set management.preserveName to true
to retain the original filename within ~reFramework. This gives up the
ordering prefix. For a loader that expects a specific ~mods path, keep
that copy in place and avoid duplicating it in the external library.

- Return RF_PASS to ignore a file or RF_OBSERVE to receive the outcome.
- Return RF_REPLACE with the absolute path to a separately prepared .pak.
  IoStore replacements also require the .utoc and .ucas siblings.
- Return RF_SKIP to suppress an unsafe original. Two exclusive requests
  conflict and the host blocks the mount. An invalid replacement, required
  handler error, or rejected replacement never retries the original.
- Keep replacement storage valid until completed returns. Use choice.ticket
  for per-request state, release it in completed on every outcome, and
  publish registrations only on RF_MOUNTED. Never retain borrowed paths.
- Avoid recursive loads. The registry reserves known container IDs during
  mounting and releases failed claims. It blocks a second path claiming a
  mounted container. It compares the UTOC, PAK, and UCAS on collision.
  Identical copies count as skips. Different or unverifiable copies
  appear under **Compatibility** and in **Create Bug Report**. The first
  accepted file stays mounted. Choose one version and restart.

### Partial startup

In the standalone DLL, an independent library archive can still start
when another archive fails. An accepted mount stays active. A rejected
base package prevents its dependents and patches from starting. The
framework keeps the previous recovery checkpoint if startup is incomplete.

Some checks still apply to the whole deployment. These include unverified
ownership, an old ~reFramework deployment, and ambiguous managed archives.
An existing reFramework/Merges directory keeps preparation strict.
Profile changes and load order edits still require a valid plan.

**Create Bug Report** includes a bounded current-session archive summary
before the log excerpts. The summary counts accepted requests and duplicate
copies and lists startup issues without absolute paths. Use the profile
inventory to check what the player selected. A saved switch alone does
not establish that the engine accepted a file.

The host accepts compatible 1.x implementations of [ArchiveCore.hpp](../sdk/ArchiveCore.hpp)
through RF_GetArchives(1)->offer during bootstrap. Highest version wins,
with the incumbent kept on ties. Selection freezes at first use. This
covers the archive dispatcher only. It requires a shared host and does
not elect between unrelated proxy DLLs.

## Dual-mode retroFITS

Install reLink separately. The [retroFITS package](retroFITS.md)
uses the [dual-mode SDK](CppSDK.md#ship-one-dll-for-standalone-and-managed-use).
The managed client registers an archive handler during preMount. The host
owns the two routes. The standalone proxy handles both routes itself.
Each mode registers prepared appearances only after a successful mount.

Build reLink with TestBatch.cmd. Run
`.\bridges\retroFITS\BuildModern.ps1 -RetroFits ..\retroFITS` to build and
check the client package. The ZIP is in the retroFITS build folder.
Compare the host handler count and mount outcomes against retroFITS.log.
Check the resulting appearances separately in the game.
