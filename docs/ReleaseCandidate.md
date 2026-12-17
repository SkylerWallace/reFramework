# reFramework 1.0.0-rc.1

Private Windows x64 candidate tested on December 16, 2026. This report
covers the ZIPs below. Repeat these checks for any release rebuild.

## 5.10 · Steam checks

Each test used a separate game tree, a portable profile, and copied saves.
The game executable hashes match the [Steam baseline](SteamCompatibility.md).
Every tree used the same matched pair extracted from the player ZIP.

| Profile | Steam 1.004 | Steam 1.005 |
| --- | --- | --- |
| Standalone with no other mods | Title, Mods, checkpoint, and field passed | Title, Mods, checkpoint, and field passed |
| Full loadout with the independent provider | 34 rows, both Blueprint clients, and field input ready. Managed retroFITS declined startup. | 34 rows, both Blueprint clients, and field input ready. Managed retroFITS active. |
| Original Reunion, its menu, FFVIIHook, and Dresscode | Untested | All three archives mounted once. Original game instance and Dresscode actor confirmed. Mods and Costa del Sol opened. |
| Interrupted startup rehearsal | Untested | Safe Mode, restore, companion restart, and Mods passed |

The full profiles each mounted the same 23 unique archives, including 14
external packages. Each rejected the tested StoryStepsCore archive once
for an invalid Zlib header. Both withheld a new checkpoint. Steam 1.004
also reported the inactive retroFITS client. Restarting cannot add support
to that client. The clean controls saved checkpoints on both game versions.

On 1.005, searching for **setting** reduced the mod list to Setting Controls.
In **Subject**, typing **ti** narrowed nine choices to five and then Tifa.
The search bar showed **1 / 9**. Clicking **×** restored all nine choices.

For recovery, seed an interruption marker only in a closed disposable
installation with a healthy checkpoint. This exercise used a marker instead
of crashing the game. The native title dialog offered **Restore Last Known
Good**. Confirming it created **Recovered 1**. The companion started a fresh
process in that profile with Safe Mode off, an empty marker, and a new checkpoint.

All seven processes detached cleanly. All 6,956 monitored source,
installation, configuration, and save files matched their pre-test hashes.

### Dresscode ownership

Use [the original Reunion setup](ReunionClients.md#dresscode-with-original-reunion).
The provider and menu reported 1.2.0, Dresscode reported 1.2.2, and the
test used FFVIIHook 2.2i with Reunion's game instance override. The trace
reported `Original Reunion clients=0` for the independent host. The native
Dresscode page reported **Active** and **Loaded** after checking the game
instance and the actor in the title world. A descriptor alone cannot produce
a positive runtime result.

A brief F1 + F2 chord did not open the original menu in free roam. Verify
the menu with a held shortcut, change an outfit, check its appearance in
the field, and reload a copied save. Actor startup alone does not verify
wardrobe use or persistence. Test the original provider separately from
the independent one. Both use the same Unreal package path.

## 5.11 · Package rehearsal

| File | SHA-256 |
| --- | --- |
| Standalone ZIP | `e3a4db5cace72a82ea3b8deb46a21ea67f95d6dbdd9b65376c40f3ac4eb1fc05` |
| D3DCompiler_43.dll | `31d20397a78429a3ce82b2ceaad2ad348355e165e2a1ebd29a5ef054de340917` |
| reFrameworkHost.exe | `a3f4e85f59185cbf5e931cd41997147ed56c0b12299fe8b9dac6645d7c6bb587` |
| AuthorKit ZIP | `c143d5325ce4525173bcd012fdb0153c64689e66dc969b124daebaf137909a7d` |

- The [package rehearsal](Release.md) passed installation, upgrade from
  the archived 0.3.0 player ZIP, rollback, and removal in a disposable tree.
  The player ZIP contains the matched pair and third-party notices.
- Extract the author kit separately. Its checker accepted the example
  manifests and archive sidecar. Pulse, SharedLists, ArchiveObserver,
  LiveClient, and OptionalClient compiled against the extracted SDK.
- The [update rehearsal](Regression.md#framework-updates) passed with
  disposable keys and fixtures, including Vortex rollback and profile
  conflicts. It preceded the Dresscode change. It did not exercise public
  downloads or modify a real Vortex deployment. The RC has no production
  update key.

## Before public release

Recheck the [controller and field follow-ups](SteamCompatibility.md#steam-1005-controller-results),
including the intermittent loss of field actions and reload stall after
party and booth changes. Verify the Dresscode wardrobe separately. Complete
[license and asset review](PublicReadiness.md), production signing, and
live distribution checks before publishing the [release](Release.md).
Keep test profiles, private history, traces, and third-party mods out of
the public source tree.
