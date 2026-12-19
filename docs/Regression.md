# Regression plan

These are acceptance criteria. A listed behavior is a target until a test or recorded
game run verifies it. Keep the scenarios when replacing an implementation.

[Batch 5.7 Steam compatibility results](SteamCompatibility.md) cover
the packaged pair on 1.004 and 1.005 with controls for startup failures.

[Batches 5.10 and 5.11](ReleaseCandidate.md) record the candidate hashes,
original Reunion coexistence, field entry, and native recovery results.

### Optional compiler chain

Run CompilerChainTests in a fresh directory per case. Only the approved
test proxy should receive the probe call. Exercise missing files, safe
mode, absent or malformed approval, changed content, a different ABI,
a copy of reLink, and a preloaded module. Keep the standalone DLL tests.

In an isolated Steam 1.005 installation with portable mode, copy the
test CompilerProxy.dll as reLink.next.dll and put its SHA-256 in
reFramework/Data/reLink.next.sha256. Confirm the load trace precedes
archive pre-mount, the process contains both modules, and title startup
completes. Test actual loader releases separately before claiming support.

### Loader coexistence and All Mods ordering

- Run the preloaded CompatibilityTests fixture. The external owner starts
  the approved ASI once. Boot, rescan, and disable it in reLink. Expect one
  initialization, a useful ownership message, and no restart prompt for the
  original failure. The regular fixture must start two separate plugin.asi
  files from different folders exactly once each.
- Check discovery in scripts, plugins, and asi with LegacyDiscoveryTests and
  LegacyAdapterTests. A duplicate must block adapter eligibility. Removing it
  restores the original entry without starting code during discovery.
- On a disposable Steam 1.005 copy with FFVIIHook and UE4SS, check each
  proxy path, the UE4SS log, and title Options. Use a favorite, a failing
  startup client, and a healthy mod whose name sorts before the failure.
  Check the order, pin and unpin the failed mod, and return to Options.
  Compare the saved order and the Conflicts filter separately.

In the Steam 1.005 test with FFVIIHook, UE4SS, and UE4SS1005Fix, the
title Options parent was GameInstance_2147482461. The first run showed
only the seven stock rows. After recognizing this numbered parent with
the same callback, frame, and list checks, Mods appeared as the eighth
row. All Mods showed the starred Sample Mod, Startup Test [Failed], and
Quick HUD in order. Pinning and unpinning Startup Test kept focus on one
row, preserved Sample Mod in favorites.json, and allowed a normal return
to Options. This check covers the title menu with the loaders together.

### Failed activation and compatibility scanning

- Use CompatibilityTests to verify that a changed DLL stays inactive with
  its saved switch on. Check the failure reason after rediscovery, turn it
  off, and explicitly enable it again. Only the new request should be pending.
  Replace a scan directory with a file in the fixture. Other roots must still
  contribute results and the unreadable entry must count as unscanned.
- Run ManagerTests with a failed startup callback and a changed dependency.
  Check both clients in Conflicts and keep the saved dependency order.
- On a disposable Steam 1.005 profile, open Options with a known failing
  test client. Check the issue count, failure help, Load Order, Conflicts,
  and the local bug report. Back out without a restart prompt. Stage a real
  change, cancel the restart, reopen Options, and confirm that the change
  remains pending. Restore the working client and verify a clean launch.

### Shader Injector baseline

For startup and menu changes, compare the same isolated Steam 1.005
loadout with Shader Injector absent and enabled. Keep the profile,
outfits, and other loaders fixed. Record the injector version, a fresh
ShaderInjector.log showing D3D12 hooks and shader replacement, and
the matching RebirthUI and reFramework logs. Check the title screen,
Options → Mods, the retroFITS settings page, and Back. Compare archive
decisions. Record ReShade separately when present. A visible overlay
alone does not establish that replacement shaders or the menu work.

Run InspectBuild against a local Steam executable to check a preexisting
ProcessEvent jump on a private image. In a disposable launch with a
forwarding mod loaded first, verify the hooked dispatcher log, open
Options → Mods, and return to stock Options. Confirm the earlier hook
receives calls. If early dispatcher verification fails, check the title and Options
retry diagnostics. Only validated results can enable UI dispatch.
An unresolved dispatcher must leave the stock menu usable.

### Repeat scans and loose header exceptions

Run IntegrityTests and compare two fresh launches of the same copied
loadout against standalone retroFITS. Compare accepted archive names,
priorities where available, repeated requests, appearance counts, and
the same save in the field. Check the first plugin sequence separately
from repeated scans. Include a reversed second scan, an identical copy,
and distinct versions with one container ID. Check the game without
a handler as well. Do not infer asset precedence from counts.

Test loose, managed, and plugin requests with unreadable Zlib streams
and incorrect checksums. Verify one native attempt per distinct archive,
a Compatibility warning, and a normal checkpoint on success. Test a
native rejection separately. Confirm a later truncated block overrides an
earlier warning, and a blocked replacement never falls back to the original.
Repeat with a broken external index, duplicate IDs, an unavailable patch,
and a failing merge alongside an independent archive.

On Steam 1.005 test Gameplay Enhancement Enemy Density 1.0 standalone
and with retroFITS. Compare encounters on the same save with the mod
disabled. Retest StoryStepsCore separately because of the historical
crash investigation below. Keep live compatibility open until verified.

### Existing archive compatibility

1. Use a portable Steam 1.005 copy and a separate user directory. Start
   with several known working loose archives, including one with visible
   title text. Record the text and file hashes before adding the DLL.
2. Install only the standalone DLL. Check the same text, the native
   priorities, and the title Options menu. Repeat with a library archive
   and managed retroFITS. Check the original files again after exit.
3. Run DllOnlyTests with independent, dependent, and patched archives.
   A rejected package must leave prior successes active and allow later
   independent mounts. Check a colliding name and an orphan companion.
   Verify explicit reordering still works in AutoArchiveTests.
4. In IntegrityTests, distinguish an identical trio from two differing
   versions with the same ID. Confirm the latter appears in Compatibility.
   In StartupTests, verify the report lists a blocked file without leaking
   private paths. Keep the invalid header and recovery checks.

### Native packages in End/Mods

- `ArchiveTests` moves a disabled dual-mode package from the Win64
  library to End/Mods. Its order and Off switch must survive. A duplicate
  ID or a mixed Unreal descriptor must prevent native activation. Re-enable
  the package and check the next process starts it before mounting.
- `VortexTests` exercises both locations with disposable hardlinks.
  A partial deployment must stay read-only. With a verified DLL and
  manifest, startup and profile edits leave the installed files intact.
  Repeat with an embedded `REFRAMEWORK_MANIFEST` resource and no sidecar.
  Require discovery without code execution, explicit sidecar precedence,
  rejection of mixed Unreal packages, and a persistent Off switch.
- On December 17, 2026 the same retroFITS ZIP was installed in both Steam
  game trees using existing loadouts and copied saves. Both processes
  loaded the client from End/Mods/retroFITS once before the first archive
  result and opened the ten-field retroFITS page. Steam 1.004 registered
  106 outfits and two weapon appearances. Steam 1.005 registered 291 and
  31. Original Reunion reported 13 live Get Lei'd settings on 1.005.
- The 1.005 trace contained a repeat pass over 68 archives. The archive
  names, outcome counts, and repeats matched an earlier run using the
  Win64 layout. The invalid StoryStepsCore archive and duplicate GuardianBlade
  and CloudSalvation containers were still blocked. These checks cover
  startup and the menu, not new field or wardrobe interactions.

### Search, radio choices, outfit settings, and reports

- In Search & Filter, type part of a name and delete a character. The mod list
  updates on each edit. Navigation skips the View Options divider.
- Choose between visible radio options. Check that only one is selected, that
  dependent rows follow the saved choice, and that Reset restores the default.
- In retroFITS, open Unlock All Modded Outfits. Expect a dropdown with Off,
  Appearance Only, and Appearance & Stats. Cancel the prompt and verify the
  previous value. Confirm each mode and check both appearance and equipment
  eligibility on an otherwise locked outfit. Turning it off needs no prompt.
- Filter a long Materia list. The icon follows the original option on scroll
  and search. Empty rows and subsequent plain lists have no stale icons.
- Create a bug report in reLink Settings. Check that it opens locally,
  excludes paths and text settings, and keeps crash details on a large profile.

### Dresscode ownership regression

Run `ReunionTests.exe --original` under a disposable `End/Binaries/Win64`
with the known original FF7RML, FF7RModMenu, and Dresscode plugins under
`End/Mods`. Expect one read-only wardrobe, no managed group, and no second
actor startup. Run `--reference` in a different tree with the independent
provider, Modded Command Menu, and Party Mod Manager. Both clients must
remain available. Keep both sets of original files unchanged.

In game, check **Options → Mods → Dresscode** against the current world.
The correct descriptor with no Reunion game instance must never report
**Active**. A missing actor must never report **Loaded**. Confirm the
original menu can change an outfit and verify it after loading a save
before claiming wardrobe support. See the [setup](ReunionClients.md#dresscode-with-original-reunion).

## 1.1.0 single-DLL packages

On Steam 1.005 (build 23447986), the reissued reFramework and retroFITS
2.0.0 DLLs reached the title screen together. The client directory contained
only its DLL. Both versions were present in the game process and the startup
log confirmed one retroFITS activation. This run covered discovery and
startup only. The existing loadout still reported duplicate archive
containers and an invalid Zlib header. Steam 1.004 remains unverified for
the embedded manifest layout.

## 1.1.0 standalone checks

On Steam 1.005, the DLL-only development build restarted once after an
explicit title Options confirmation, applied the saved change, and stayed
closed on normal quit. With the 1.1.0 release DLL and optional updater,
the title Mods list opened, one updater process started, and both processes
closed on exit. The test loadout contained a duplicate archive and a
blocked archive, so the previous recovery checkpoint was retained.

The Windows release checks covered a missing updater, signed offline offers,
replacement, rollback, and simulated Vortex events. A live upgrade from
the public feed, Steam 1.004, and Proton remain unverified for this build.

## Framework updates

Use `Build.cmd --rehearse-updates` for signed offline rehearsals.
A new disposable directory holds two DLL builds, one optional updater, and their signed feed.
Check that a missing updater leaves the menu offline. After upgrading,
relaunch with the same updater and verify that the offer disappears.
Check normal exit, immediate exit, no approval, abnormal exit, invalid
metadata, mismatched hardlinks, missing Vortex bridge, corrupted ZIP, and
a forced failure after placing the first file. Verify hashes on restoration.
MenuTests covers a managed offer without the extension. Opening Mods,
scrolling, and focusing must never open a browser. Confirm opens only the
fixed Nexus Files page. A failed launch shows the mod number and permits
retry. Neither attempt can request an installation. A conflict blocks both
actions. The signed offline test also submits a version directly and
checks that a disconnected managed offer cannot become an install request.

The Vortex event tests cover game-root deployment, rollback, tampering,
unexpected staged files, a changed profile, pending changes, and another mod
enabled during import.

For a live rehearsal, use isolated Steam 1.005 copies and portable settings.
Install the lab 1.0.0 ZIP and lab `reFrameworkUpdater.exe` and copy the generated `feed` directory as
`Win64/UpdateFixture`. For the managed run, use a separate Vortex data
directory and install the complete lab ZIP via Vortex.
With verified managed hardlinks and no bridge, check the version, the
**Open Nexus Mods** hint, and the Files tab for Rebirth mod 2635. Close
without downloading. Verify that the deployed DLL and receipt
are unchanged and no request has been staged.

For the optional bridge test, build the extension
with `node tools/update.cjs extension <lab>/lab.pem.pub 1.0.0 <empty-destination>`
using a new output path. Check that the signed 1.0.1 offer explains
the correct owner in title Options → Mods. Confirm once, close normally,
compare the installed hashes, verify backup or deployment ownership, and
relaunch. Never target the active Steam installation.

With the previous paired build on 2026-12-16, both Steam 1.005 copies reached the title again with 23
planned entries. The manual run retained the old pair. Vortex 2.11.0
imported and deployed all three replacement files with a new hardlink
receipt. The Vortex run used an isolated game definition with the
Rebirth Binaries mod type and flat ZIP installer. These were signed local
fixtures. Live public GitHub downloads and the stock Rebirth extension
remain release checks. The subsequent change to keep Settings focused
first and match approval to the displayed version was tested offline.

The extension-free Steam 1.005 rehearsal used a signed local feed and a
simulated Binaries receipt. Keyboard confirmation opened the Files tab in
Chrome for mod 2635. All three hardlinks and 1,779 monitored files were
unchanged after exit. No update work directory was created. The page was
unpublished. Verify anonymous access before announcing the release.

## Source and build hygiene

Run the [public source check](PublicReadiness.md#repeat-on-the-final-source-tree)
in a full checkout. Confirm the published icon catalog has no embedded
sheet. Exercise the optional preview renderer with synthetic artwork.
In a disposable build, leave an invalid `build/rui_removed.obj` beside the
compiler output. The library response file must list only objects from
current RebirthUI sources. A malformed nested settings page must leave
the previous valid page intact, even if a provider ignores a rejected row.

### Batch 5.6 offline rehearsal

On 2026-12-16 a source-only copy of `c8143cb` plus the cleanup changes
passed 67 Python tests, native builds, and integration checks. The response
file listed 18 current objects and excluded the stale fixture. Both
`1.0.0-dev.56` ZIPs passed the package checks and the installer rehearsal
used the private 0.3.0 standalone ZIP. No gameplay was tested in this pass.

| Local package | SHA-256 |
| --- | --- |
| Standalone | `6bbd028c96f843586147007effb2a6132ae75fe689c7b7ac3e35499f9a73e6b3` |
| Author kit | `592227a8901fb10da5b018d02c42846bedacf4ef870b6460b753c081907a4bfc` |

## Local release packages

Run the [packaging procedure](Release.md#build-the-packages) with a
trusted previous standalone ZIP. The negative tests in
[test_release.py](../tests/test_release.py) reject extra player files,
a mismatched host, unreviewed dependencies, missing local guide targets,
unsafe ZIP paths, embedded icon sheets, and misplaced kit binaries.
Compare notices to vendored sources.
Run AuthorCheck on extracted kit manifests as well as checkout examples.
The installation rehearsal must restore the previous pair byte for byte
and leave the dummy game, profiles, and client settings unchanged.

Do not infer successful startup or gameplay from a packaging pass.
Follow the [standalone release check](#standalone-release-check) with
the archived files before promoting a build.

### Private development package results

December 16, 2026. Windows x64, working tree based on d234be1 with the
nested settings and packaging changes. Local label `1.0.0-dev.54`.
TestBatch passed 64 Python tests and the native suites. Both ZIPs
matched SHA256SUMS.txt. The standalone archive contained exactly the
matched pair and notices. The kit contained 62 entries with no missing
local guide targets. All example manifests passed the extracted checker.
Pulse, SharedLists, ArchiveObserver, LiveClient, and OptionalClient built
in a separate extraction using the shipped SDK.

The local published 0.3.0 standalone ZIP matched its previous checksum
before the rehearsal. The installer passed upgrade, rollback, removal,
clean installation, and undo removal on a disposable tree. No game was
launched for this check.

| File | SHA-256 |
| --- | --- |
| Standalone ZIP | `2e322e708e43eb413112ae62247934236b7304fe84c2fc11f5fbc9a9c3d807e2` |
| Author kit ZIP | `11d830eefc7d38247dc6e464ac7112a19c92e05e6c191be41aae2b6a4e4d9864` |
| Proxy | `16937c2a28826aee5ab287dd7b63061176f0dc68dea99711450c25ed943fcf22` |
| Companion | `a7ed0f082bc84ac30c1ffdcd3dc81ec1d4d174fbbd81f5f910c380f3c1577fbc` |

## Nested mod settings

Batches 5.3.1 through 5.3.3. Run TestBatch.cmd for path validation, Back,
scoped defaults, Blueprint pin order, and V1/V2 registration. Run the
retroFITS Preferences.cmd suite for persistence, duplicate Materia,
authored ranks, and reset boundaries.

Steam 1.005, full isolated loadout, keyboard and mouse. Three launches
mounted the same 23 archives as the baseline (14 external). StoryStepsCore
was present and blocked each time for its invalid Zlib header.

1. In title Options > Mods > retroFITS > Outfit Editor > Tifa > Loveless
   Songstress, set Attack to 1%, search for Healing Lv. 1 and enable Regen.
   Verified Back navigation, restart notice, and three saved overrides.
2. Relaunch. Verified three overrides loaded and Attack showed 1% with
   no pending change. For this launch only, marked the isolated Zangan
   Style profile equippable. The new row appeared. Enabled Regen on it,
   then confirmed Reset All on Loveless Songstress. Only Zangan Style's
   Regen remained. Restored the original profile.
3. With a separate test file setting Attack, Healing, and Regen on five
   Cloud FITs, loaded a copied save in Costa del Sol. The trace reported
   15 loaded values and application to equipped or previewed FITs. Removed
   the test file. All 175 monitored save, configuration, and mod files
   matched their original hashes. The last-good checkpoint was unchanged.

Still verify the in-game route and controller focus, displayed stats,
fixed Materia, and battle effects. The field trace alone does not prove
those gameplay outcomes. Repeat on Steam 1.004 during release validation.

## Batches 5.1.3, 5.2, and 5.3

Use the [Steam 1.005 test matrix and results](Steam1005Validation.md)
for repeat launches, recovery, real mod combinations, and frame timings.
In the field, check for recurring frame gaps with the menu closed.
Use the same save and camera position for stock, standalone, and full
loadouts. Exercise normal pause, a held pause, combat, and returning to
the title after any change to polling. Keep failed trials in the record.
Report the game build, framework and host hashes, exact loadout changes,
and outstanding manual checks.

### Slow startup or missing title callback

1. Time from the first log entry to `Recovery title ready`. If the usual
   deadline passes, capture the window, responsiveness, thread waits,
   and current log tail before closing the game. Keep elapsed time and
   any interventions in the results.
2. Check for [the native button prompt](Steam1005Validation.md#title-prompt-and-window-focus).
   Bring the game to the foreground. If the prompt remains visible,
   confirm it once. Never send a blind confirmation to an unseen screen.
   Report failed activation or unavailable input separately.
3. Require a title callback and normal readiness, then verify mounts,
   client registrations, and checkpoint handling. An animated prompt
   alone cannot pass this check. If a focused game still fails to advance
   after confirmation, retain the evidence and investigate.
4. If a trial ends early, retain the marker and verify Safe Mode on the
   next launch. A marker alone cannot establish a crash or identify a
   faulty mod.

## Batch 5.1.2 archive integrity

The following procedure and results document the older blocking policy.
For current builds, use the pass, warn, and block checks above.

Use a disposable Steam 1.005 profile with a known good checkpoint and
the unmodified Chapter Select Plus 1.0.5 archives described in the
[crash investigation](#storystepscore-startup-investigation). Check the
full loadout, then repeat with only the framework and the two local sets.

1. Verify a single integrity rejection for StoryStepsCore_P before handler
   preparation. Confirm other mounts continue and the suspect source stays
   unchanged. Count native successes separately from the Options inventory.
2. Check **Options → Mods → Compatibility** for **Startup Incomplete** and
   **StoryStepsCore_P** marked **Blocked** with a Zlib header explanation.
   Verify the startup marker clears and the prior checkpoint hash holds.
3. Set aside just the malformed trio in the disposable control. Check a
   fresh launch can save a checkpoint. Restore the original files with
   the game closed. Compare protected files against the baseline.

The native regression fixture uses synthetic data with a different name.
The previous build called the loader with the invalid header. Verify the
updated build rejects it for all origins, refuses a broken replacement,
releases claims, accepts valid raw and Zlib data, and leaves ordinary
PAKs and unfamiliar codecs usable. See [coverage](Archives.md#archive-integrity-before-mounting).

**Steam 1.005, December 16, 2026.** All five fresh full-loadout launches
reached the title screen with retroFITS active. Each skipped only
StoryStepsCore_P, mounted the other 23 archives (including 14 external),
and preserved the prior checkpoint. The first run showed 24 archives in
Compatibility, including the blocked entry and its Zlib error. The
Chapter Select Plus archive mounted. Features that depend on StoryStepsCore
were not verified.

With no archive handlers, the two-archive control also skipped only
StoryStepsCore_P and withheld the checkpoint. With that trio set aside,
the remaining archive mounted and a new checkpoint was saved. Restored
the lab, including the original checkpoint. The 236 protected files and
external library still matched their baselines. These runs show that the
malformed header no longer reaches the loader. The previous crash was
intermittent, so they cannot rule out other causes.

## Batch 5.1.1 startup and settings

1. Run `TestBatch.cmd`. Exercise unavailable and oversized temporary paths,
   missing logs in reports, partial startup, an offline external directory,
   delayed and matched companions, exact decimal steps, empty INI text, and
   live Blueprint text changes alongside restart-only values.
2. In an isolated full loadout, record the healthy checkpoint hash. Block a
   managed dependency, then repeat separately with an enabled directory
   offline. Verify the title still opens, Compatibility warns about incomplete
   startup, the marker clears, and the checkpoint hash stays unchanged.
   Restore the fixtures and verify a normal start without Safe Mode.
3. With the healthy checkpoint backed up outside the active path, use a long
   temporary path that prevents settings logging. Verify a fresh matching
   checkpoint. For an interrupted boot, verify native Safe Mode suppresses
   managed archives and Retry Loadout restarts through the matched host.

**Steam 1.005, December 16, 2026.** Used the copied L455 full loadout in
L511 with a portable profile, a separate external library, and managed
retroFITS. The retired development proxy failed to resolve old exports with
the current DLL. Use the [managed layout](retroFITS.md) for this test.

- The automated suite passed. Three normal launches of the final pair each
  mounted 24 archives, discovered 14 external packages, ran two pre-mount
  handlers, and reached the title with 21 planned entries. FF7RModToolsAPI
  and PartyModMenu reported two and four live settings respectively.
- A missing dependency on provider.one produced **Startup Incomplete** and
  a blocked entry in title Options → Mods → Compatibility. An additional
  unavailable library produced the expected log warning. Both preserved
  the checkpoint and cleared the marker. Restoring the library list
  resumed normal checkpointing. All 236 monitored files matched baseline.
- After a real crash, native Safe Mode mounted zero managed archives.
  Retry Loadout restarted successfully. A separate 218-character temporary
  path test produced a fresh identical checkpoint without a settings log
  on retry. The interrupted marker was archived manually for that repeat.
- **Open** - two earlier launches during this batch crashed before the title
  with a null read. Both share stack hash
  `1B6DC89D53273AB5F9FC88B7D379400A5FA7E24B` with a December 15 L455 crash.
  See the controlled investigation below. Controller checks and Steam
  1.004 remain deferred.

### StoryStepsCore startup investigation

**Steam 1.005, commit 79f71c6.** The full test loadout used the same 24
archives, 14 external packages, and managed retroFITS as above. Each trial
started a fresh process with a copied profile. Keep the original package
set and a hash inventory outside the test. After an interruption, archive
the lab marker while the game is closed so Safe Mode cannot count as a
successful full launch.

| Configuration | Observed result |
| --- | --- |
| Original full loadout | 3 reached title, fourth crashed after 24 successful mount reports |
| No mod archives or loaders | 5 survived the startup window |
| Local archives without either loader or external deployment | 4 survived the startup window |
| Full loadout minus the StoryStepsCore trio | 5 reached title, 23 mounts each |
| Full loadout with original trio restored | 5 reached title, 24 mounts each |
| Full loadout with a synthetic first block in a disposable copy | 5 reached title, 24 mounts each |
| Original StoryStepsCore trio alone, no loaders | 6 survived the startup window |

Loader-free controls checked for early exits and new crash reports over
16 seconds. They do not establish menu or gameplay functionality.
The synthetic control supplied an empty 44-byte container header encoded
in 26 bytes. It left the payload intact but did not match the index digest.
Never deploy this diagnostic copy. Runs with the original archive can
succeed repeatedly, so the launch counts cannot establish a fix.

**Reproducible file defect.** The Chapter Select Plus 1.0.5 ZIP in Vortex,
the deployed trio and the original lab files matched byte for byte.
For this specific StoryStepsCore_P build the SHA-256 hashes are

- UTOC `084c37cac933934e59414e9c1afb14c7bec84e2076bfb5b6e781877946884f82`
- UCAS `6460e3fa963772c31783605eedbd3e4f86f908508771e415ff75ae9454d61d66`

The first IoStore chunk is a type 10 container header. Its index specifies
Zlib, offset 0, 26 compressed bytes, and 44 decoded bytes. Reading exactly
those 26 bytes with Python's `zlib.decompress` fails with
`incorrect header check`. All 173 other blocks decode to their declared
sizes. This was the only 44-byte container header found in the loadout.

**Crash evidence.** The four matching lab dumps and 12 historical Rebirth
dumps show the same worker-thread failure with the above stack hash.
The reader consumed 44 bytes, the package count was -1, and the first
entry pointer was null. Two historical module lists contained neither
the local D3DCompiler proxy nor a named reFramework DLL. The dumps do
not name the input file. StoryStepsCore is the leading suspect. The final
archive name in the log cannot identify which asynchronous read failed.

**Release check.** Obtain a corrected build. Validate the declared header,
then repeat the original test with the full loadout. Test Chapter Select
Plus separately with its required dependencies. A successful mount alone
cannot certify this package.

## Automatic local startup

Use a clean Default profile on Steam 1.005 with existing IoStore packs.
Install a dual-mode loader under Win64/reFramework/Mods. Verify that its
handler runs before the first mount, the title opens without a setup
dialog, and no second launch is needed. Replace the DLL while closed and
repeat with the same framework. Turn the loader off in a fixture without
dependent packs, update again, and verify it remains off. Check a partial
Vortex receipt, a matched pair, a custom profile, and Safe Mode separately.

Install a standalone PAK and an IoStore trio in the local library without
a manifest. Check direct startup from source, a saved Off, unmodified
files, no duplicate mounts after deployment, and an empty named profile.
Verify that the first archive variant loads by default.

## Native mod icons

In the isolated Steam 1.005 title Options list, mix Costume, Weapon_00,
Chocobo_2, Chara_02, a nonresident Moogle, both card cost variants, one
unknown native key, and legacy camera and music rows. Follow the
[native icon guide](NativeIcons.md). Compare with the local gallery.
Scroll beyond the visible rows, filter and clear, reopen Mods, and cancel
to Options. Check that recycled rows, the stock camera, divider, highlights,
and dimmed rows recover. Check the hexagon on a mod with no icon or category
and the gear on an unknown key. Verify the sliders, list, checked document,
and magnifier on the four framework rows.
Repeat from the field when checking in-game menu entry.

Steam 1.005 title test with 18 sample mods passed for 15 native sprites,
legacy camera and music, and one unknown key. Both card variants and the
Moogle rendered. Wrapping to the last entry and back displayed the correct
rows. Cancel restored the original Options camera. The preview generator
checked all 1,192 sprites against the installed atlases. Filter changes,
field entry, other builds, and the remaining sprites still need live checks.

## Batch 4.7.0 original Get Lei'd

- Run `TestBatch.cmd` with Rebirth closed. ReunionTests covers absent
  versus disabled dependencies and rejects invalid package graphs.
  VortexTests requires four links to the same staging package. Reject
  missing, duplicated, and mixed claims. The plain Vortex marker may
  accompany a verified trio. An extra PAK must still invalidate it.
- Use the [independent group](ReunionClients.md#get-leid-101) and
  Vortex's original 1.0.1 files in an isolated Steam 1.005 tree with
  copied saves. Match the deployment including `__folder_managed_by_vortex`
  files and use the matching receipt with its target adjusted for the lab.
  Do not edit the descriptor or add an actor rule, manifest, or preview.
- Verify automatic startup without a separate group entry. Check `importsModActor=1`, two registered clients, and 13
  live controls. Enable Cloud's flower crown, restart, and check the same
  save in Costa del Sol. Confirm Reset All, restart, and repeat. Compare
  the profile, original package, deployment, receipt, and live save hashes.

### Steam 1.005 observations

The five original files were hardlinked to the Vortex deployment.
The approved group hosted Modded Command Menu and Get Lei'd without
original Reunion or UE4SS. Cloud wore the crown outside The Royal Coast
after saving On and restarting. The first run included the receipt
entries only. The exact ten-file deployment retest included all five
folder markers and showed the persisted On value, the Vortex header,
and all 13 settings. Reset All changed only `crown_cloud` to Off. Cloud
had no crown on the next load. All 230 monitored paths were unchanged.
Other characters' visual effects remain unverified.

## Batches 4.6.1 and 4.6.2 startup recovery

For 4.6.2, require automatic Safe Mode before managed loading and a single
native message window on the title screen. Healthy launches must bypass
the prompt. Check keyboard navigation, Open Diagnostics, Cancel on each
restart prompt, and retention of the marker after Continue in Safe Mode.
Check the same paths with a controller when available. With no checkpoint
the menu must omit Restore and still offer Retry and Open Diagnostics.

Open the text report in the system editor, return to recovery, then verify
the report remains readable after restart. Compare its error and stack hash
to the matching Rebirth crash XML. Check that a test abort with no matching
XML does not adopt an earlier crash. Check the report for local paths,
command lines, and machine identifiers. No editor should open automatically.

Follow [Startup recovery](Installation.md#startup-recovery). Use disposable
game copies, separate user data, copied saves, and an isolated library. Never
stage deliberately incompatible assets in a player installation.

1. Run TestBatch.cmd. StartupTests first records a healthy profile. A guarded
   test plugin aborts the next child. Verify its exit code, marker, Safe Mode
   bypass, original settings, rejection of incomplete snapshots, profile
   switch, and order restoration. Keep AbortStartup.dll out of distributions.
2. On standalone Steam 1.005, start with only the compatible Tifa Zangan
   Style trio enabled from the [14 cosmetic sets](RealModValidation.md).
   Verify a nonempty last-good.txt and empty startup.txt after title setup.
   Enable and deploy all 14 original sets without conversion in that copy.
   Require an actual process failure before the title, a matching crash
   report, and an unchanged checkpoint. A marker written by hand is insufficient.
3. Relaunch, check Open Diagnostics, and choose Continue in Safe Mode. Confirm
   zero managed mounts and unchanged files. Relaunch and choose Retry Loadout
   to reproduce the crash. Then choose Restore Last Known Good and verify
   the automatic restart, the recovered profile, and the original trio's
   three hashes. Compare all source files and the failed profile separately.
4. Repeat recovery in the full paired lab. After establishing a healthy
   checkpoint, introduce the test-only failure plugin at UI Ready. Verify the
   plugin marker before restoring. Keep the plugin present and confirm the
   recovered loadout omits it. Compare order, Blueprint registrations, field
   readiness, and receipt hashes. Remove the fixture, restore the lab baseline,
   and confirm Options → Mods still opens normally.

### Steam 1.005 results for 4.6.2

The standalone legacy outfit loadout crashed twice before title setup. Retry
mounted all 14 originals again and repeated the write access violation.
The two reports shared the first seven stack frames but had different stack
hashes. Safe Mode skipped all 14 archives. The native window accepted
keyboard input, defaulted to Continue in Safe Mode, and returned to recovery
on Cancel from both confirmations. Open Diagnostics launched the default
text editor (Notepad here). The saved report matched the retry's error and
stack hash. Restore relaunched with the expected Tifa trio. All 42 source
files and the 14 original choices retained their hashes.

The paired game aborted at the guarded UI Ready test plugin after loading
24 archives and registering both Blueprint clients. Safe Mode skipped 18
managed archives and both clients. Six independent archives still loaded.
Open Diagnostics identified the last plugin and omitted an unrelated crash
from a previous session. Neither text report contained an absolute path.
Restore kept the original 20 management entries unchanged and added the
disabled test plugin. The restarted game mounted all 24 archives, registered
12 outfits, started three plugins and both Blueprint clients, and reached
the copied save with field input ready. After removing the fixture and
restoring the lab, Options > Mods opened with 35 entries. All 351 lab files
and 614 protected files matched their reference hashes.

Controller interaction, missing editor association, Proton, and Steam 1.004
remain unverified. The process test covers a missing checkpoint. The live
recovery dialogs used a valid checkpoint.

### Steam 1.005 results for 4.6.1

Both original-mesh runs failed with the same write access violation signature
as three earlier runs. Safe Mode skipped 14 archives. Restore restarted with
the one expected outfit. All 42 original files and 14 saved choices matched.
The standalone test preceded the expanded log viewer and loose inventory
change. The final paired build exercised both changes.

One paired launch had a separate read access violation before title setup
and before the test plugin ran. The cause remains open. The identical retry
reached the intended plugin abort. The prior checkpoint survived both.
The recovery session skipped 18 routed archives and left six End/Mods
requests alone. Its automatic restart restored 24 successful archive requests,
three native plugins, and two Blueprint clients. The copied save reached field
readiness. After cleanup the original profile matched 55 ordered baseline
records, 351 monitored lab files, and 614 protected inputs. Controller and
guest gameplay checks remain separate.

## Batch 4.6.0 installation and recovery

Use disposable game copies with isolated saves and the [installer](Installation.md).
Keep the exact loader ZIPs, recovery IDs, and baseline hashes. Close the game
and wait for the companion between operations.

1. Upgrade standalone from 0.1.0. Open title Options → Mods without plugins.
   Remove, undo removal, undo upgrade, and undo installation. Launch again
   and check that Options has the seven stock categories.
2. Upgrade the paired [full loadout](RealModValidation.md#legacy-compatibility-matrix).
   Compare managed archive order, native plugin starts, Blueprint settings,
   and registered pages against the healthy baseline. Compare the six native
   game archive requests by filename because their callback order varies.
3. Add a malformed profile override for one test provider. Open Mods again.
   Only that provider should be missing. Verify the damaged file stayed
   intact, then move the test override out with the game closed.
4. Remove the pair. Check that the three binaries and managed deployment
   are gone from their active paths and verify the parked files by hash.
   Undo removal, load a copied save, and check both clients and field readiness.
   Undo the upgrade and compare source, deployment, profile, and loader hashes.
5. Separately repeat removal and recovery on a copy of the Party Fix and
   StreamGuardSword CharaSpec merge. Verify the report and archives before,
   during, and after recovery. Run test_install.py for changed reports, foreign
   files, interrupted rollback, and clean installs with later deployments.

Steam 1.005 passed these checks. The healthy and damaged menus opened with
35 and 34 entries. All three paired starts matched the same 24 archive
requests, 14 external packages, two Blueprint clients, and 12 playable
outfits. The third run restored all three native plugins and reached the
field. All 43 deployment files, all 351 monitored lab files, and 614 protected
baseline files matched. The separate offline merge check matched all 11
files. Physical controller input, guest combat, and sword appearance remain
separate gameplay checks.

## Batches 4.5.5 and 4.5.6

1. Run TestBatch.cmd. LegacyDiscoveryTests checks unique, well-formed built-in
   fingerprints, read-only rules, changed files, sibling placement, and invalid
   combinations. VortexTests covers two same-title hardlink packages and
   recovery of the single-package title after one claim disappears.
2. Run `VortexTests.exe --inventory <absolute-Win64-folder>` on the installed
   game and disposable copies of the [reference set](RealModValidation.md#legacy-compatibility-matrix).
   Keep original Reunion and the independent FF7RML provider in separate
   trees. Compare filenames and hashes. In an offline copy put the Chocobo
   helper under another mod and omit the warp helper. Expect three companion
   warnings. Restore both and check that the warnings clear.
3. Repeat the 4.5.4 full profile. Add the two same-title plugin descriptors
   with lab-owned receipt links in separate reFramework/Mods subfolders.
   Add both Party Fix DLL folders there, leaving out PartyBossWarpFix.dll.
   Keep UE4SS out of this run. Check title Options → Mods → Compatibility,
   wrap to the last row, and confirm the labels, owners, missing requirements,
   read-only behavior, and Back to stock. Verify no library DLL ran.
4. With the game closed, use a copy of the original UE4SS runtime and the
   four enabled components in the matrix. Verify their modules and logs,
   both independent Blueprint clients, the full archive set, and field readiness.
   Remove the optional loader from the lab and restore the missing companion.
   Reopen Options. Only the missing runtime warning should remain for the
   repaired pair. Check shutdown and source hashes.

## Real install checks for original Reunion and Vortex

- With original Reunion, Dresscode, and Get Lei'd enabled, verify that
  Dresscode's actor is present and Get Lei'd exposes 13 checkboxes.
  Change one, reopen, restart, and restore it. Repeat separately with the
  independent provider. Never combine the two providers.
- On a list longer than 14 entries, Left and Right Arrow and D-pad Left
  and Right jump ten selectable rows. Check both ends, dividers, live
  filtering, and a long title. The highlighted name scrolls after half a
  second. Recycled cells return to their normal text.
- In a copied profile turn off one verified Vortex content plugin and one
  loose archive. Verify neither mounts on restart, the other packs load
  and the installed files remain linked to staging. Restore both and
  check they load. An incomplete or mixed claim stays read-only.

### Steam checks, December 16–17, 2026

- 1.005 with original Reunion and Dresscode registered 13 Get Lei'd
  options. In an isolated profile, changing Cloud's lei saved Off and the
  settings provider reported ready after restart. Field appearance and
  synchronization with Reunion's own save remain unverified.
- The 1.005 loadout exposed startup control for 45 deployed plugins and
  14 archives. Disabling AC Tifa and Golden Collar skipped both mounts
  and reduced the retroFITS catalog from 291 outfits and 31 weapon
  appearances to 289 and 30. The regular profile restored both mounts
  and the original counts. Integrity checks still blocked StoryStepsCore
  and suppressed a duplicate GuardianBlade container.
- 1.004 with the same paired binaries accepted 39 plugin mounts and
  registered 106 outfits. The copied install had 36 eligible content
  plugins. Verified Purple Dress showed Enabled and the retroFITS
  settings page opened. Keyboard jumps skipped the divider. A physical
  D-pad check remains outstanding.

## Batch 4.5.4 Vortex package identification

- [VortexTests.cpp](../tests/VortexTests.cpp) builds independent hardlinks
  for a DLL, Lua entry, PAK, and redirected Win64 file. Check both download
  naming conventions, grouping, compact single-component rows, the archive
  ID, and the unknown-build warning. Duplicate claims, traversal, an unrelated
  source, a different root or method, and an identical replacement copy must
  lose attribution while staying protected.
- Check that a descriptive, verified Vortex title appears in Mods and
  Load Order. Preserve custom names and fall back to readable filenames
  for shared, generic, and unverified titles. Search by the displayed name
  and the original stem. Check that favorites and load order stay intact.
- The mod list and Compatibility share the same receipt checks within one
  Options visit. Replace a hardlink between discovery and rendering. The
  current page must stay consistent and the next discovery must pick up
  the change. Startup and previews should skip this menu-only inventory.
- For a read-only cross-check, pass `--inventory <absolute-Win64-folder>`
  to the built VortexTests executable. Compare its groups with deployed
  components. Never deploy or purge a player's files for this check.
- In an isolated full-loadout profile reproduce a multi-component claim
  with copies, link the copies to a separate lab staging folder and leave
  one script independent. Open title Options → Mods → Compatibility.
  Check package details, scrolling, component statuses, the archive page,
  read-only Confirm, and return to stock. Check source hashes after exit.

Steam 1.005 passed with the 265-file baseline, 17 party inputs, three
additional entry points, eight lab hardlinks, and one unlinked script.
The 35-row browser showed Chapter Select Plus ownership on its archive
page. Compatibility grouped its DLL, two indexes, and StoryStepsCore Lua.
The missing UE4SS warning remained visible and the independent script
was excluded. The separate installed inventory produced 48 attributed
packages in 99 findings. The baseline, party inputs, ten deployment inputs,
and 387 monitored files matched after shutdown. Live Vortex redeployment,
controller navigation, and 1.004 remain untested for this batch.

## Batch 4.5.3 automatic Blueprint settings

- Run TestBatch.cmd. BlueprintConfigTests creates a raw single-chunk v2
  archive without a preview directory. Check registration through the
  private host, unchanged public SDK requirements, editing, replay,
  stale registration rejection, default reset, altered UCAS, and truncated
  UTOC. The optional reference arguments still exercise manual providers.
- Launch the Steam 1.005 [reviewed group](ReunionClients.md) with the
  paired full loadout. Start with no exported
  assets or saved Blueprint values. Keep original RML out of this tree.
  Check for extraction of three command settings and five PMM settings.
  The independent provider currently supports two and four live toggles
  respectively. Neither DebugInputTimer nor CommandMenuName has a setter
  in this provider.
- Open title Options → Mods → Party Mod Manager. Change Member Control
  and reset just that row. Set Member Control On and Override Options Off.
  Restart the process and inspect the **live page**. Cancel Reset All and
  compare the preference bytes. Confirm Reset All and check Off, On, Off,
  Off in the provider readback and stored file. Check original file hashes.

Steam 1.005 passed these steps on two launches with 24 successful archive
outcomes each. Extraction used the built-in decoder and no preview assets.
Both clients registered on both launches. The PMM page restored both edits.
Cancel preserved the file and confirmed reset restored all defaults. All
265 loadout files, 17 additional inputs, and 387 monitored files matched.
Manual PMM and command snapshot checks also passed offline. Controller,
field behavior, other third-party clients, and 1.004 remain separate checks.

## Batch 4.5.2 legacy Blueprint clients

- Run TestBatch.cmd. ReunionTests covers descriptor classification,
  invalid rules, missing dependencies, wrong provider, and startup phase
  order including early failure. For the optional reference check, copy
  the generated ReunionTests.exe into a **fresh disposable** End/Binaries/Win64
  next to a copied End/Mods containing only the independent V8 provider,
  Modded Command Menu beta, and PMM 1.1.0. Run it with `--reference`.
  It renames and changes test files. Never point it at a game installation.
- Check approval, command-only fallback, duplicate package rejection,
  explicit group precedence, stale files, once-only host calls, and a
  third synthetic actor with altered and duplicate definitions. Repeat in
  a deep portable tree where the state file fits but the original temporary
  suffix would exceed MAX_PATH. No synthetic content is run in the game.
- Repeat the [automatic setup](ReunionClients.md) in a clean Steam 1.005
  lab with the paired full loadout and Party Fix. Check Off, cancel, confirm,
  and restart. Check the registered actor, export, and class counts, lookup,
  phase order, and field connection. Repeat with optional defaults. Keep
  controller, guest, save/reload, and repeated world travel checks separate.

Steam 1.005 results for 4.5.2 • 265 baseline files, 17 additional plugin
and Party Fix files, 24 successful archive outcomes, and 133 party packages.
The native Mods page started off, canceled to off, and staged enablement
without starting clients. After restart both actors registered once, lookup
returned both objects, and all five startup phases completed. Continue reached
the field with input and command cache ready. Four optional snapshot files
enabled 2 command and 4 PMM fields in the title Options registry on another
launch. Source hashes and 387 monitored files matched after shutdown.
No controller, guest combat, repeated travel, original Reunion control, or
Steam 1.004 retest in this pass. The third actor was tested offline only.

## Batch 4.5.1 legacy DLL interoperability

- Run TestBatch.cmd. LegacyAdapterTests uses a disposable local ASI and
  external DLL. Check file identity, invalid binaries, duplicate definitions
  and copies, proxies, missing dependencies, Vortex, mixed packages, stale
  menus, changed builds, path and profile isolation, load order, rule removal
  between startup phases, exactly one call, and restart-only disable.
- Repeat the 4.5.0 Steam 1.005 full profile with the
  [counter definition](LegacyDiscovery.md#definition-example). Use an
  unchanged AdapterCounter.dll in an external Mods subfolder. Check
  Compatibility reports availability. Open Adapter Counter, verify Off
  and the filename and SHA-256 prefix. Cancel the On change, then save it
  for next launch. Confirm no external module loaded yet.
- Restart the same profile. Verify one counter startup in the process
  trace and one line in rf-sdk-example.log. Saving Off must leave the DLL
  resident until exit. Restart and verify no further counter startup.
  Check the original archives, providers, DLL, configuration, and save
  hashes throughout. Never enable the unadapted library DLLs.

Steam 1.005 run **Legacy451** passed across three isolated title launches
with retroFITS. The 265-file loadout matched the baseline. All 20 archives
mounted and the three original plugins started on each run. The external
counter started zero, one, and zero times respectively. Cancel left the
choice unchanged. The second run verified the revised help text and Game
Ready position 1. The final Mods list showed Off and Back restored stock
Options. All 387 monitored files, eight legacy fixture sources, and the
counter DLL kept their hashes. This verifies the test DLL and menu lifecycle.
It does not certify a third-party release, field behavior, or Steam 1.004.

## Batch 4.5.0 legacy discovery

- Run TestBatch.cmd. LegacyDiscoveryTests uses disposable installed and
  external files. Check exact and changed fingerprints, malformed and
  duplicate rules, missing and alternative providers, conflict warnings,
  disabled libraries, proxy filename collisions, and the native page cap.
  A discovered ASI must remain unloaded and source files unchanged.
- Run the Steam 1.005 full profile with the original StoryStepsCore and
  Chapter Select Plus indexes. Copy the unmodified Party Fix DLL folder
  and Party Mod Manager plugin into the lab's external Mods library only.
  Add the [sample local rule](LegacyDiscovery.md). Check Options → Mods →
  Compatibility for both indexes, the custom descriptor, and both library
  findings. Confirm must leave inventory read-only. Return to Options and
  check archive, plugin, and original save hashes. No legacy DLL should
  start through this scanner. Keep Steam 1.004 for finalization.

Steam 1.005 run **Legacy450** passed with retroFITS and the 265-file full
profile. All 20 archives mounted and three managed plugins started. The
13-row report showed eight legacy findings, including the local Nanaki
descriptor, two built-in indexes, three unlisted files, and two library
components with missing requirements. Keyboard wrap reached StoryStepsCore.
Confirm on Party Mod Manager left it read-only. Mouse Back restored
Compatibility focus and then Mods in Options. No modules loaded from the
external library. All 387 monitored files and the eight extra fixture
sources retained their hashes. A separate offline check matched the ten
built-in filenames and SHA-256 values against their reference files.
This run tested discovery only. It did not start the library components.

## Menu lookup reuse

- With only Sample Mod in a clean standalone profile, open title Options, Mods,
  then Sample Mod. Check the category icons, toggle, slider, and dropdown.
  Cancel an edit, go back, reopen the page, then return to stock Options.
  Check that focus, values, and icons survive row reuse and the original list returns.
- Run InspectBuild against the offline game image. Prepare input before
  equipment registration, replace the equipment slot, then open Options.
  A missing table, a mismatched handler, or a changed Options slot must
  still fail validation. Restore the original slot and check recovery.
- For a timing comparison, use the same save, graphics settings, and frame cap.
  Measure 20 seconds of foreground title idle after 20 seconds of warmup.
  Time first Options setup, Mods, first page open, Back, and reopen separately.
  Count class, method, and field lookups including synchronous row callbacks.
  Keep timing probes out of the shipped DLL.

## Batch 4.4.4 author workflow

- Run TestBatch.cmd. AuthorCheck.ps1 extracts a fresh kit to a path with
  spaces, checks all example manifests, generates all seven starters, and
  rejects invalid settings, duplicate IDs, unsafe paths, missing archive
  companions, and player approvals. Preserve seed files and existing work.
  Inert fixture files exercise layout checks only. Never load them.
- Compile the generated Native example with the extracted SDK in an x64
  developer shell and check its folder with reFrameworkCheck --package.
- Generate a Blueprint manifest for the RFSettings Actor and an Ini
  manifest for Camera Guide. Use separate IDs, install the cooked Actor
  as described below and copy examples/QuickCamera/Camera.ini beside the
  generated Camera Guide manifest. Validate both packages together.
- On standalone Steam 1.005, require one acknowledged three-input startup
  call and both registrations in title Options → Mods. In Camera Guide,
  expect Zoom 6 from the INI despite default 5. Preview 7, cancel the
  restart confirmation, and require the original file. Confirm the same
  edit for next launch. Require only zoom=7 to change, including preservation
  of comments, the other settings, and the unrelated Keep key. Check the
  pending restart trace and compare hashes of protected files.
- These checks passed with keyboard input. This batch did not repeat
  controller, field travel, legacy party, or Steam 1.004 testing.

## Batch 4.4.3 direct Blueprint settings

- Build the RFSettings actor with the [editor recipe](../tools/LegacyProvider/README.md).
  Keep the function pins in a different order from the manifest. Run
  BlueprintTests with the example. Require matching by name, actual integer
  and string values, optional acknowledgment, and rejection of malformed
  bindings. Keep the existing adapter, lifecycle, and dependency tests.
- In an isolated standalone Steam 1.005 installation, enable the reviewed
  package alone. Require one spawn and an accepted three-input call before
  Options. In title Options → Mods → Blueprint Settings, preview Show Hints
  On, confirm, open Camera > Framing, and increase Zoom from 6 to 7.
  Return to the root for Theme. Require one accepted call
  per live commit and none on preview. Confirm Theme Gold for next launch.
  Require a saved change without a live call.
- Relaunch and check one new accepted startup call and On, 7, Gold in the
  native menu. Cancel Reset All and verify unchanged values and no call.
  Confirm Reset All and require Off, 6, Blue saved, and a single accepted
  call for both live changes. Recheck protected files and original assets.
- This sequence passed on Steam 1.005 with keyboard input. The example
  acknowledges after comparing the stored Zoom to its input. The test
  does not independently inspect the actor's other variables. Controller,
  replacement actor after field travel, and Steam 1.004 remain unverified.

## Batch 4.4.2 native C++ SDK

- TestBatch.cmd builds both examples with only the standalone public header.
  Keep the V1 declarations identical to the C SDK. Exercise the original
  Beacon client and Pulse plugin alongside the new CppSdkTests suite.
- Test a DLL with no provider, then each supported local provider filename.
  Require fallback values when disconnected, rejection of incompatible
  tables, typed UTF-8 and UTF-16 reads, restart isolation, cancellation
  during callbacks, failed starts, repeated stops, and hot reactivation.
- On isolated standalone Steam 1.005, use the instrumented Live Client and
  Optional Client binaries with matching example manifests. Use a clean
  test profile with both enabled and the approved hashes of these two
  builds. Seed Optional Client with detail 8. Inspect rf-sdk-example.log
  in the test process temporary directory.
- Before Options, require provider 1 and detail 8 for Optional Client and
  Hints Off for Live Client. Open title Options → Mods → Live Client.
  Preview On without a callback and confirm for one On event. Disable
  the plugin, reset Hints while stopped, and require no further callback.
  Re-enable, require initial Off, then confirm On for one more event.
- This sequence passed on Steam 1.005 with keyboard input. The optional
  DLL ran via InitializeASI. Standalone fallback and the alternate
  provider filename were checked in a native test process. No controller,
  separate third-party loader, live paired game, or Steam 1.004 run was used.

## Batch 4.4.1 short manifests and archive metadata

- TestBatch.cmd runs ManifestTests against the shipped examples and
  disposable configurations. Keep the full manifest and legacy suites.
  Reject ambiguous controls, unsafe paths, duplicate targets, and stale
  edits. Malformed archive metadata must preserve disabled state.
- On standalone Steam 1.005, place QuickCamera in the local reFramework
  Mods folder. Place QuickHUD and a disabled GuardianBlade_P set in the
  external library's Mods folder. Add GuardianBlade_P.reFramework.json
  with a custom name, version, author, icon, and description.
- Use title Options → Mods. Set Quick HUD → Hints to On. Check the
  external player copy, unknown JSON keys, and untouched package seed.
  In Quick Camera, cancel Reset All first, then confirm. Verify Zoom
  changes from 6 to 5, Lens from Wide to Standard, and the numeric
  Guide value, comments, and unrelated INI key remain intact.
- Check the pending banner, Guardian Blade header, icon, and Off state.
  Exit with Later, check stock Options, and reopen Quick HUD. Require
  Hints to remain On. This sequence passed with keyboard and mouse on
  Steam 1.005. No controller, Steam 1.004, or third-party live reload
  was exercised. These examples test configuration and UI only.

## Batch 4.4.0 automatic archives

- Run TestBatch.cmd. AutoArchiveTests covers missing early control, default
  and named profiles, saved order, and startup snapshots, library deployment,
  and retirement, recognized layouts, manifest ownership, duplicate IDs,
  invalid companions, source changes, and Vortex claims arriving mid-edit.
  A late claim must reject the save without accessing missing controls.
- On an isolated Steam 1.005 Default profile, put ZCaitPIB_P and its
  companions in ~mods and GuardianBlade_P and its companions in an active
  external Mods folder. Omit manifests. Start standalone. Require one
  ZCaitPIB mount and no GuardianBlade mount. In title Options → Mods,
  toggle each with R and confirm. Verify the source files remain intact.
  Exit, inspect the generated deployment, then launch again. Require
  one GuardianBlade mount, a skipped ZCaitPIB, and the title screen.
- Repeat with the matched retroFITS pair and a clean profile. Confirm the
  enabled outfit reaches retroFITS, disable it in Mods, restart, and verify
  it skips both conversion and mounting. Leave the external mod disabled.
- Both Steam 1.005 sequences passed with keyboard input. Each lab retained
  the hashes of all six archive inputs, 38 baseline files, the original
  game settings INI, and 333 protected inputs. Live Vortex deployment,
  precedence for conflicting assets in game, controller input, Proton,
  and Steam 1.004 remain unverified for this batch.

## Batch 4.3.4 settings and loadouts

- Build.cmd isolates Local AppData for the test processes. ProfileTests
  covers legacy seeds, shared values, and overrides, fresh profiles, source
  isolation, pending cancellation, stale writes, invalid selections,
  portable paths, and switching between archive variants. Deny the selector
  write and require the previous deployment to survive.
- Steam 1.005 standalone, keyboard and mouse, title Options. Default loaded
  enabled Pulse and a legacy external sample. Cancel left no selector.
  Apply staged Testing until normal exit. A fresh process planned zero
  plugins and the external sample disappeared. The copied save loaded
  into Costa del Sol. No manual save was made.
- The first profile picker returned error 50. After normalizing shell paths,
  the Windows shell test passed and New or browse opened Profiles. Created
  and selected Party Fix as a folder name only. Verified the host promoted
  it on exit. All 333 protected inputs and 38 lab baseline files matched.
- Still to verify in game: portable storage, controller navigation, Proton,
  and the final Steam 1.004 pass. Test a real managed archive set when
  exercising the release candidate.

## Batch 4.3.1 installation and recovery

Use the [installation guide](Installation.md) with separate stock copies of
the game and disposable profiles. Retain each ZIP and its recovery IDs.
Repeat the following checks for standalone and the matched retroFITS pair.

- Open title Options on a clean install. Verify one Mods entry and open
  the framework settings. Only the pair should register retroFITS.
- Upgrade from the previous version with a saved load order and settings.
  Compare the startup order, setting values, and trust records. Include a
  damaged management file and a plugin that subscribes before failing.
  Check that healthy mods still start and edits cannot call the failed plugin.
- Remove the loaders, check stock Options, then undo removal, upgrade, and
  installation in reverse order. Compare loader and archive hashes. Check
  user configuration, mod sources, manifests, and saves after each operation.
- Run the installer tests for unknown files, conflicting loaders, a locked
  host during upgrade, and rollback of a hardlinked archive. The native
  recovery test checks listener cleanup and restoration of a good state file.

### Steam 1.005 results for the v0.1.1 candidate

Both fresh installations opened their expected settings pages. After
upgrading from v0.1.0 the standalone run matched all 21 selected startup
and settings records. The malformed state file stayed intact. The failed
plugin remained inactive and the healthy plugins started in order. The
paired run retained the Outfit Sort preference set from the menu.

Both removals returned to seven stock title Options entries. Rollback
restored all 42 files and the receipt from a copied 14-package deployment
tested with the game closed. Both clean installs were undone. The 52
standalone and 48 paired test files matched their original hashes, as did
333 monitored live and original lab files. The recovery test reproduced
the stray notification before the fix and passed after it.

The External ZIP was checked at packaging time. Live runs covered
Standalone and retroFITS on Steam 1.005. Steam 1.004 remains pending.
A plugin reporting failure is covered. A native process crash is outside
the scope of this check.

## Batch 4.3.2 input checks

Steam 1.005, standalone title Options → Mods, 24 disposable managed DLLs,
and the sample settings page. The window was 2560 × 1440 with a larger
UI render surface. Repeat these checks after changes to input or list reuse.

- With the first row focused, drag the fourth mod to ninth, then to
  fifteenth past the initial 12 visible rows. The same mod must move both
  times. Apply with the keyboard and relaunch. All 24 saved ranks matched.
- Middle-click an unfocused mod in Load Order and re-enable it with G.
  Repeat in the browser with R. Check the target, focus, and wheel movement.
  The divider must be skipped. Reopen Load Order and check its shortcuts.
- Lift a row and press Right twice to move from 1 to 11 to 21. Back
  undoes the pickup. On the sample slider, Right and Left each changed
  the preview by one step and returned it to the initial value.
- Stage a move and open the native prompt. Click Cancel directly while
  Discard is highlighted, then reopen and click Apply Order the same way.
  Steam returned the old highlight for both clicks. The framework matched
  the drawn buttons, retained the draft on Cancel, and saved it on Apply.
  Discard a second draft by keyboard. All 24 state file hashes held.
- After rollback, all 333 protected files and 38 lab baseline files
  matched their starting hashes.

Automated menu tests cover scaled and scrolled cells, clipped rows,
dividers, incomplete or overlapping button bounds, and controller key names.
Physical D-pad, analog repeat, device switching, and glyph checks remain
open. Repeat the live checks on Steam 1.004 during release finalization.

## Batch 4.3.3 mixed loadouts

Use an isolated Steam 1.005 install and copied saves. Keep original archives,
Vortex receipts, external settings, and game files separate. Record hashes
before launch. Never put the independent party provider beside Reunion.

1. Combine retroFITS, three outfit packs, the independent party clients,
   Party Fix, StreamGuardSword, GuardianBlade, three loose trios, and four
   native plugins. Put GuardianBlade and StreamGuardSword in separate
   external libraries. Leave Party Fix in the game. Verify the independent
   provider contracts and prepare the CharaSpec merge.
2. Include two copies of one ID, an invalid manifest, a missing provider,
   and a client requiring Pulse 2.0 with 1.0 installed. Add 72 simple
   settings pages. In title Options → Mods → Compatibility, verify the
   merge, two Skipped rows, and two Blocked rows. Highlight the version
   conflict. Check both versions in the help text. Returning to Options
   must not request a restart solely for these blocked clients.
3. Repeat with the two inspected Blueprint configurations. Load the
   copied Costa del Sol save and check command callbacks in the field.
4. With the game closed, exercise the same library planner and exit
   transaction as the host. Verify a duplicate rejection, then remove
   one duplicate and switch GuardianBlade off and back on by directory.
   Confirm the local and second library archives stay deployed throughout.

Both lab launches mounted 12 distinct archives once each. Compatibility
showed one shared package and the deployed CharaSpec merge. The first
launch converted Nanaki's outfit, and the second used the cached result.
Both party clients activated. Without the optional config assets PMM's
settings registration failed. With them both adapters registered (two
command settings and four party settings), and the command host reported
the field active. The initial spurious restart notice cleared after the fix.

The browser had 110 rows including the synthetic entries. The trace from
press to browser open was 141 ms in both runs. Load Order reported 136 ms
for 23 entries. The first title list callback followed framework startup
by 28 and 13 seconds respectively. These are observations from two different
runs with different caches, builds, and configuration assets.

A copied Vortex receipt blocked a second MythrilCollar deployment.
The directory switch restored all 183 package and deployment files by
hash. All 473 protected files and 38 lab baseline files matched after
cleanup. Automated tests exercise overlapping directories, live rollback,
failed initialization, and a rejected replacement mount followed by a retry.
Keep live Vortex deployment, controller shortcuts, guest combat, and the
sword's appearance in the combined profile open for release testing.

## Mod browser and load order

- Pin a mod below the viewport with G or X/Square. Check the star, focus,
  Unfavorite glyph, and the unchanged framework tools. Reopen Options and
  filter the list. In the field, verify the shortcut on a mod row and that
  Reset All still works inside its page. Unpin and check alphabetical
  placement, load order, and activation. Test a denied write separately.

- Keep the framework tools above a non-selectable divider. Check both
  directions across it. Verify recycled rows restore icons and brightness.
- With at least 18 packages, test dependency limits, canceling a move,
  drag, numeric placement past 9, default preview, cancel, discard, and apply.
  Verify the settings page hides priority and still edits variants.
- Search by author, filter by restart status, and clear the filter. Confirm
  quick enable and disable target the displayed mod. A filter must never
  change discovery, priority, or activation.
- Test failed writes with a read-only second state file. Verify the first
  file's prior values are restored. Each file is replaced separately.
  Interrupting the process during a multi-file save can leave partial changes.
- The early Batch 2 priority slider results below are historical.

### Phase boundaries and row styles

Check all five phases, including a Blueprint and native plugin in Game
Ready. The editor must match each startup pass and keep existing launch
and archive naming rules. Exercise both directions across the headings,
the first and last row, dragging against a boundary, numeric entry in
the second phase, resetting, and rejecting a cross-phase save. Reopen
after a move and verify unchanged phase priorities. Check the held,
muted, and released states. Return to stock Options and verify native
value boxes reappear. Check FITS Info I/K scrolling separately from the
Changing Booth and the controller right stick.

### Batch 5.0 Mods UI

#### Mod controls and artwork

1. On isolated Steam 1.005, use the original Vortex Get Lei'd client
   with the independent provider. In title Options open Mods, then Get
   Lei'd. Check its own thumbnail and 13 checkboxes. Change Cloud's lei,
   restart, verify the saved value, and reset it. Compare the original
   package and profile hashes.
2. Add [Setting Controls](../examples/SettingControls/reFramework.json).
   Toggle the switch. Change Camera Mode to Standard. Zoom must disappear,
   and the next row must edit Distance. Set Distance to 7, step Strength
   down to 0.4, type rg as a preset name, collapse, and expand Preview,
   and filter Subject to Zack. Confirm each stored value. Reset All
   should restore Custom and Zoom. One right step on Zoom should save 1.05.
3. In a copy of the sample add a preview named zoom.png to Zoom. Supply
   an accepted PNG and move focus on and off the row. Check removal on
   Back and on stock pages. Repeat with a missing file and an invalid path.
4. Open a text field with a controller. Type directly on a physical
   keyboard, then select Steam Keyboard explicitly. Check Steam
   overlay enabled and unavailable, cancel, Backspace, numeric entry,
   field access, and switching devices. Repeat on Steam Deck before
   claiming device support.
5. In Setting Controls → Subject, verify nine choices, ending at Sephiroth.
   Click the right stick or press F2. Try the Steam Guide + X shortcut
   separately. With Steam’s desktop keyboard visible, the D-pad should
   navigate only that keyboard. Type “ti” to filter to Tifa. Dismiss the
   keyboard with B, release it, and verify the result remains highlighted.
   Confirm and reopen to check persistence. Try an empty result and cancel.
   In a long Materia list, verify the last row is a choice and no keyboard
   command appears. Recheck navigation after returning to stock Options.

#### Steam 1.005 results for 5.0.6 through 5.0.10

- Title Options passed the Get Lei'd check. All ten lab package files
  matched the Vortex deployment. The game rendered the original get-leid
  texture. Cloud's lei changed on one confirmation, survived relaunch, and
  returned to the exact original profile bytes after Reset.
- The sample passed the switch, radio, visibility, decimal stepper,
  integer entry, editable name, group, filtered selection, Reset All, and
  1.05 slider checks above. A separate sample copy displayed a focus PNG.
- The isolated launch used the controller picker fallback. Navigation
  keys selected a, a direct keystroke added b, and Save wrote ab. The
  automated suite also exercises the floating keyboard success path with
  a stub. A live Steam overlay, physical controller, Steam Deck, in-game
  field input, and Steam 1.004 still need separate verification.

#### General menu checks

- Compare title Options and in-game System → Options. Check the stock
  right margin, shading, native mouse and controller icons, and white
  or gold header contrast. The lower-left description should explain
  the highlighted item without framework navigation instructions.
- Open an editable page, an information page, and a managed mod with
  only Enabled. Verify Reset and Reset All appear only for eligible
  preferences. Cancel a choice and a reset prompt. Reopen the page and
  check saved values and selection. Return to stock Options.
- Check profile changes, paused directories, and unavailable folders.
  Filter to zero results. Clear Filters must restore the list without
  changing any mod's activation or order.
- Check inactive, single-entry, and mixed phases. Move a row and undo.
  Confirm that Position, Jump 10, Place, Undo, and Review match the
  current state. Check dependency boundaries and the apply dialog.
- Hold Pause in free roam. Test Live Only, All Mods, mouse confirmation
  of the highlighted item, cancel, combat dismissal, and HUD restoration.
  Check the next opening for stale input, header, or guide widgets.

Steam 1.005, isolated portable title Options, keyboard and mouse.
The first pass used Archive Observer, Beacon, Compass, Equipment, Palette,
Pulse, Quick Camera, Quick HUD, Sample Mod, and Shared Lists. The Palette
manifest had no archive payload and produced a pending restart. This
exercised the restart notice and Later response, not archive loading.
The Disabled filter gave no matches. Clear Filters restored 14 rows.
Moving Pulse from first to second in Game Ready and undoing it restored
the original rank. The sample slider saved 6, Reset All canceled, and
Reset returned it to 5 in the portable values file. Confirm and Back
rendered as the native mouse icons. Exiting returned to stock Options.
All 215 monitored player save and configuration files matched afterward.

The final 1.005 build used the same portable profile without Palette.
The DLL and companion matched the build outputs. The game started normally
with nine examples. The only Before Archives row stayed in place on Confirm.
Pulse could be picked up in the two-row Game Ready phase. Its prompt strip
showed Move, Position, Place, and Undo, with no Jump 10. Right-click canceled.

Physical controller switching, System contrast, and free-roam behavior
need live review. Automated tests cover field routing, controller samples,
reset availability, modal actions, and restoration.

### Options contrast and shortcut strip

1. From title Options, open Mods → Load Order. Compare the two-action
   guide with the Position guide on pickup. The final label should stay
   at the stock right margin while the dark backing follows the text.
   Switch between keyboard and controller. Check the glyphs update.
2. Open a settings page with Reset and Reset All. Move to an ineligible
   row and back. Look for an orphaned strip, duplicate glyphs, or clipped
   text. Return to stock Options and check that only stock guides remain.
3. Compare a mod page and reLink Settings from both entry points.
   The name, description, and restart notice should use white on the dark
   title screen and gold with a black shadow in the light System menu.
   Compare against the stock controller name. Check that a banner leaves
   the text readable and that setting values retain their stock colors.

### Native action rows

Compare first open and return with the same external and installed packages.
Measure frame intervals through the transition, including rows delivered
after the initial list refresh. Pick up the first movable archive, move it
one position, cancel, and verify the original rank, label, and focus. Reopen
to check reuse. The scoped read tests also cover slot replacement, deletion
flags, changed names, nested callbacks, thread isolation, and revoked access.

Open Load Order from Options → Mods. Keep the Mods list on the left and
the order and numeric position pages in the center panel. Verify the right
scrollbar appears above 12 lines. Each action row has a single full-width
background and a leading focus marker. Verify there is no right-hand
selector on focus, lift, drop, or scroll. Check alignment of one- and
two-digit ranks, long names, and unnumbered headings. Drag a row in the
center and verify dragging in the left column cannot move it.

After canceling, reopen the panel and check for duplicate labels or lost
buttons. Open Search & Filter in the center. Confirm the five filter modes share
one dropdown, Back cancels, and the selected filter persists when searching.
Verify the focused search bar updates the query and filtered count without
refreshing the list on each keystroke. Apply the query and verify it remains
visible with the result count. Reopen, edit, and cancel to keep the applied query.
In a searchable dropdown, filter to zero matches and confirm the empty row
cannot be saved. Click × to restore all choices without selecting the row behind
the field. Check that the bar disappears after Confirm or Back, including on
short dropdowns, and does not appear on ordinary settings. Check the Mods
heading, icons, divider, and focus on return. Open reLink Settings
and verify Enable External Mods and Add External Mod Directory have
separate native value boxes. Check a stock option too. If the host layout
cannot be validated, the tool must restore the original rows and return
to Mods. Look for the action row diagnostic in the trace.

Test G/X and middle-click before picking up a row. Verify restart
confirmation and cancellation, dependency rejection, undoing a pending
change, and retention of focus when a package changes sections. Check a
fully disabled loadout. Inactive rows must never appear in saved ranks.
Check that a held row still accepts G/X for numeric placement, that a
dirty draft survives a toggle attempt, and that an unchanged exit skips
the category rebuild. Compare open and close times on the same profile.

### Steam 1.005 Load Order and Search & Filter

In the 17-package paired title-screen test, Load Order reported 115 and
106 ms for synchronous setup. Opening through the first cursor trace
took 125 and 109 ms, down from 610–719 ms on the previous build.
An unchanged right-click exit took about 62 ms and skipped rebuilding
the browser. These timings exclude deferred row setup and presentation.

G on GuardianBlade offered a next-launch change with Cancel selected.
Cancel preserved its rank and highlight. Confirming Disable on Archive
Observer moved focus to its unnumbered Off row under Inactive and
showed Restart pending. G restored its original phase and cleared the
banner. Search & Filter opened in about 10 ms. Up from All Mods selected
Pending Restart in the five-choice dropdown. Clear restored all 30 browser
rows. Typing "gua" returned only GuardianBlade. Controller and middle-click
activation still need a live check.

### Steam 1.005 centered action rows

In the 17-package paired profile the virtual list owned a separate cursor
(`Item_Cell_LightSetting_C`). The centered editor showed the left marker
and continuous highlight on GuardianBlade at rank 1, while held at rank 2,
and after dropping at rank 1. The two moves repainted two rows each
(10.5 and 8.2 ms). Right-click returned to Mods. Both external directory
controls displayed their native values and the selected setting regained
the original cursor. The keyboard Right key did not produce a ten-place
move in this run. Recheck that shortcut separately, along with controller
input and dragging past the visible area.

### Steam 1.005 grouped list checks

The earlier settings-list prototype still showed a split selector even
with its button artwork hidden. Its paired profile showed 17 movable
packages across three phases and 20 native lines including headings. During the first lift test, a single
step rebuilt the list on the menu thread. In the next build 27 consecutive
single-step moves each repainted only two rows, averaging 11 ms for the
row updates on this machine. These are handler timings, not frame rates.
Keep the automated
refresh-count assertions for pickup, movement, blocked moves, and undo. Check animation continuity, scroll recycling, and the
selected-row art on a controller. A diagnostic in Options confirmed the
game renders `<button=RS-vert>` as I/K keycaps on the test profile.

### Steam 1.005 title Options evidence

The five-package lab exercised the number picker (G, 4, Confirm), placing
a row, discarding a draft with unchanged files, and applying a different
order. A rapid automated mouse click on Apply returned the previously
highlighted Discard choice. Keyboard selection worked. Check native mouse
hover and drag on a long list before release.

The corrected build `D32C52352911DBDD659C9F6E44609D0487962E888C69BED61AA9DBDA1A86D885`
rendered the All Mods divider, skipped over it in both directions, and
filtered 14 menu rows to 10 and back. The trace recorded picking up,
moving, and placing a row, native Apply Order, five saved ranks, and
reopening Load Order. The two probe ranks changed from a tie to distinct
positions. The isolated profile was restored after testing.

## Automated checks for each batch

From the repository root on Windows x64, run [TestBatch.cmd](../TestBatch.cmd)
with Python 3.10 or newer on PATH and the Visual Studio C++ toolchain installed.

```powershell
.\TestBatch.cmd
```

This runs the Python suite, then calls Build.cmd once for the native tests
and prototype. A failure stops the batch. Check the exit status before using
the output. The command leaves installation and game launch separate.

For documentation-only work or a quick baseline, run the Python suite alone.

```powershell
python -B -m unittest discover -s tests -v
```

The dependency tests exercise both allowed and forbidden examples and scan native
source and build declarations. They fail when the standalone build disappears.
Text checks can miss indirect dependencies and runtime decisions.

Windows CI checks out the project without `bridges/ue4ss/`, runs the Python suite,
and calls [Build.cmd](../Build.cmd). The native tests cover registration on shared
read-only pages, conflicts, rollback, missing slots, and protection restoration.
The build also produces a standalone DLL and an offline executable inspector.
See [the live diagnostic](SettingsDiagnostic.md) for the game test procedure and
results. Keep build, trace, and interactive tests separate.

### Controller and expanded choices (5.8.5)

Use the full Steam 1.005 lab and a copied save. Keep the paired binaries
and lab profile together.

1. Open Setting Controls at title Options. Check one D-pad step, hold
   repeat, analog adjustment, cancellation, and the reset dialog. Check for
   duplicate guides after cancel, Back, reopening, and switching devices.
2. In the same page open Preview → Subject. Scroll through all choices,
   filter to a later result, cancel, commit, and reopen. Check the parent
   cursor and popup scrollbar. Left and Right should jump six choices
   without moving the page underneath. Try typing with Steam unavailable.
3. Check one retroFITS row with both Enabled and Outfit Editor and one
   Load Order entry. Check the favorite saved under the old page ID.
   Scroll through a long Materia list, select a late result, and toggle
   Linked. Confirm the change applies live, reset the pair, and check
   that a separate rank override survives a relaunch.
   In a disposable profile without dependent outfit packs, disable
   retroFITS, restart, and re-enable it from the same entry.
4. With a staged change and the game in the background, confirm Restart
   Game Now using the controller. Verify the companion relaunches only
   the isolated game. Open the live field list, check that navigation
   skips the filter divider both ways and verify a full return to play.
5. Repeat booth-only, party-only, and combined guest then booth routes
   in separate launches with the same baseline. Test interaction after
   each transition and verify an in-process reload. If interaction fails,
   do not overwrite the baseline. Preserve both traces and note party
   leadership and whether the action was Equip FIT or Use as Appearance.

### MVP iteration

Group related changes that can be verified in one user workflow. Define
the expected result for each one before starting. Use the same tested DLL
throughout a batch. Repeat the affected checks if a fix changes the build.

| Change | Live checks for the batch |
| --- | --- |
| Documentation or test tooling only | No game launch. Verify any changed tooling directly. |
| Menu or settings | One Steam 1.005 title Options session. Check the new behavior, cancellation, persistence, and return to stock. Inspect saved files for data changes and visually check new UI. |
| Startup, discovery, or loading | Include a fresh launch and a restart when verifying startup state. |
| In-game context or field behavior | Exercise the affected route in a loaded save. |
| Native bindings or new executable | Repeat discovery and validate the affected paths in game. |

Combine applicable rows. Test affected input devices and list sizes now.
Reserve the full device, installation, and long-list matrix for milestones.
Repeat Steam 1.004 checks at finalization. A deferred check remains unverified
and an earlier failure stays open until its own check passes. The release
scenarios below still apply.

### Batch 3 native UI and live directory changes

Steam 1.005, Windows x64, isolated title profile, December 14, 2026.
Final prototype SHA-256 `A0C16FA68EC543E8319A24B5959AB235D93A30D2850E09D874B7857DB5E50B53`.
Host SHA-256 `85ACC5A0EAC8FB428194C8005C06C2C62C81E67BE9FF59C45B82C49038D80F54`.

- **Passed offline**. TestBatch.cmd ran 28 Python tests and the native
  suites. LoadoutTests exercises explicit consent, live SDK reads, stop
  and resume, failed commit rollback, an altered digest, mixed startup,
  and live state, and retaining a provider during a pending disable.
  NativeUITests exercises the page wrapper with a mock provider and the
  real layout planner. A 64-item page accepts the last item and refuses
  65. Test the shared 16-row registry separately from the page limit.
- **Fixed and retested**. In runBatch3, equipment registration replaced
  the sibling input handler before Options discovery. The MCM declined
  attachment. InspectBuild now removes that sibling in a private image
  after discovery and also verifies rejection of a missing Options
  handler. Passed on Steam 1.005. Run the inspector against a test EXE.
- **Passed in game**. runBatch3b, DLL
  `6A9D0D23AF4C5557CE3B308B0E2A284B221BB0D17C6C308A02F1B17B94F6DF2C`.
  Open title Options, MCM, reLink Settings. Verify the master switch
  above Add. Select a third directory in the Windows picker containing
  Equipment Preview and five settings pages. Choose Add and Enable.
  Eleven categories became 17, with no new DLL started. Navigate to
  index 16 and open the last page. Explicitly enable Equipment Preview,
  disable and enable the directory, remove it, then add it again.
  Each removal stopped the plugin and each resume started it once.
  The native list refitted each time. No restart prompt was needed.
- **Passed on final build**. runBatch3c started with the saved third
  directory and its previously approved DLL. RebirthUI 1.3.2 connected.
  The plugin started before Options. Disable and enable the directory
  (17 to 11 to 17 categories), cancel removal, then remove and go Back.
  The original two-directory file matched its hash. Stock Options had
  eight rows including the MCM. All 52 monitored save and configuration
  files were unchanged after each successful title run.
- **Build verified only**. The pinned [retroFITS adapter](NativeUI.md)
  compiled separately. The proxy imports RF_RetroFITSAttached from the
  matching framework. The combined pair was not launched.
- **Not run**. Field equipment and party switching, two-column attributes,
  Changing Room appearance, simultaneous retroFITS clients, Proton, and
  other game builds. UI-01, UI-02, and FITS-01 remain release checks.

### Multiple external directories

[LoadoutTests.cpp](../tests/LoadoutTests.cpp) runs against a disposable
game folder and two libraries. It checks Unicode paths, independent state
for duplicate IDs in alternate loadouts, multiple simultaneous directories,
global pause, exclusive selection, removal, overlapping paths, missing
media, stale writes, dependencies, Vortex receipt isolation, and retiring
and restoring deployed archives. Changing a deployment after staging must
block the switch. Failed configuration promotion must restore the original
archive directory. [MenuTests.cpp](../tests/MenuTests.cpp) also verifies
that the built-in page works without installed mods, hides reset controls,
supports cancellation, and refreshes its row count after a change.

For Steam 1.005 use an isolated title profile with a single legacy path
and an unrelated local mod. Add a second library containing a different
manifest. Cancel the chooser first, then select it, and choose Add Disabled.
The second row should start disabled. Choose Use Only This Directory and
confirm. For live-only packages expect the second mod and the local mod immediately, with the
first mod absent. Return to stock Options. Never point the test at a
player's staging folder or deploy real archives into shared game content.

#### Historical Batch 2.6 Steam 1.005 title verification

Tested DLL SHA-256 `4826AFC6DAA3A5C60F4DA884FEFA12E8C1D974C931BCC059A5886FD8B2C43697` with
companion SHA-256 `1AED8DA4634524656ABF8E83E2EFB3B2CA9D5711504494221671423DC20084E5`.
The first in-process picker stopped responding to the test inputs. The
replacement opens in the companion. Windows cancellation returned to the
same page, then selection and confirmation added a disabled second library.
Use Only This Directory plus Restart Game Now replaced the first external
entry with the second and retained all eight local entries. Canceling the
global pause left the configuration unchanged. Enabling both libraries
and restarting again registered all ten packages plus the framework page.
Back returned to eight stock Options rows. The 52 tracked live save and
configuration files matched their initial hashes after the isolated test.

The Vortex cases use synthetic receipts. A live Vortex deployment, Linux,
and Steam Deck input, Steam 1.004, and field navigation remain unverified
for this batch.

### External library

[LibraryTests.cpp](../tests/LibraryTests.cpp) uses separate disposable
game and library directories and starts a second process for persistence.
It checks rejection of invalid pointers, coexistence, duplicate IDs,
folder renames, protected package files, state isolation, Vortex claims,
and malformed receipts. Archive checks compare file identity and hashes.
An independent link probe distinguishes a blocked filesystem from a
broken deployment strategy. The same-volume run produced a real hardlink.
A separate run with the game fixture on C: and the library on D: verified
a distinct copy with matching bytes. Neither test uses real game content.

For repeatable cross-volume testing use a fresh fixture. Copy the built
LibraryTests.exe into its own Game/End/Binaries/Win64 tree and run from
build with the examples directory as argument one and an unused absolute
directory on a different drive as argument two. Never use the real game
or a real mod library as a test fixture.

#### Archive mounting investigation

The retroFITS reference implementation in CustomModelImport.cpp
(MountRebirth105) passes an absolute PAK path to the game's mount function
with IoStore enabled. It also resolves a platform file, registers virtual
plugin roots, and uses a mount function supplied by the retroFITS startup
integration. Those bindings and timing are absent from reFramework.
Its current title callback occurs after the initial game archive scan.
Do not treat the working DLL path as proof that late IoStore mounting
works. The next experiment should verify mount timing, precedence, and
container ownership with one known PAK and one IoStore trio on an
isolated, writable Paks tree. Avoid double-mounting retroFITS content.

#### Steam 1.005 title Options results

Build SHA-256 `B0433D066F6EEC501F78AE32B39F0A18F41E4B74A0DD614C57A5BDE74CF4B8B6`.
Set-Library.ps1 configured a sibling library outside the test install.
To reproduce, use Pulse in the library with an INI binding on its live
toggle. Use a unique ID in both the manifest and plugin if local Pulse
is also installed. The test instance was named Signal.

1. The MCM registered eight existing entries plus Signal. Enabling Signal
   called RF_Start. Saving its toggle wrote the separate Signal.ini
   override and preserved an unrelated key.
2. Canceling a load order edit discarded the draft. Confirming order 6
   and Restart Game Now reopened the isolated game. The startup trace
   recorded activation before Options and the override and order survived.
3. Reset All restored the toggle. Disabling Signal stopped it immediately.
   Back returned to stock Options without a new restart prompt. The
   original manifest, DLL, and seed INI hashes were unchanged.

The installed Vortex receipt's target and relative filename mapping matched
all 27 files checked. Blocking ownership conflicts was tested with synthetic
receipts. This batch did not deploy through Vortex or write archives into
the shared Steam Paks tree. Real game precedence remains unverified.

### Management and dedicated reset actions

[ManagerTests.cpp](../tests/ManagerTests.cpp) runs in a new disposable End
directory and two fresh processes. It checks dependency order, conflicts,
cycles, two independent DLL paths with identical names, hot activation,
stale edits, changed binaries, blocked dependants, priority persistence,
archive variants, partial IoStore sets, ownership collisions, deployment,
and refusal to replace unknown files. These are synthetic archive fixtures.
They do not establish game mount priority.

[MenuTests.cpp](../tests/MenuTests.cpp) exercises the standalone reset
buttons on a scrolled setting, held buttons, modal ownership, Cancel, Later,
restart confirmation, and unavailable-message fallback. Include an isolated
Steam 1.005 title check for changes to these paths.

1. Enter Options → Mods → Pulse. Enable Pulse, disable
   it, and enable again. Expect a single start or stop per transition.
2. Change Diagnostics to On. Use R (Y / Triangle) to restore only that
   row. Change it again. Use G (X / Square) and cancel, then confirm.
   Inspect values.json and reFramework.state.json separately. Verify both
   lower-right glyphs and check that no reset actions appear as values.
3. Enable a second independent package. Return to Mods → Load Order.
   Move a row, place it, and use Back. Cancel the first prompt and then save. Check the
   pending notice across pages. Back out of MCM. Cancel the exit dialog,
   choose Later, then re-enter, and choose Restart Game Now only at title.
4. Verify one new process with the same test profile. Check the trace for
   activation before opening Options. Check the saved priority and that
   leaving no longer prompts. Compare the live save/config hashes.

#### Steam 1.005 title Options results

The test DLL SHA-256 was
`3C1132D1FC385E6A6CC0C6F59091718734064F478733DDBD68BF3DFB4E9B17CA`. Both
dedicated shortcuts displayed the native R and G glyphs. Reset All opened
Com_Window_01_C with Cancel selected. Cancel preserved Diagnostics and
Reset All restored Off while keeping Pulse enabled. The same native class
handled restart staging and the three-choice exit prompt. Cancel returned
to MCM. Later returned to Options. Restart Game Now relaunched the test
executable with its isolated profile. Pulse started before Options with
the saved load order of 5. Esc did not close the native confirmation on
its own. Use the explicit Cancel button. Controller key routing was tested
in the native suite. Physical controller glyphs, real archive mounting,
field access, and Steam 1.004 remain separate checks.

### Declarative integration

Run the [native integration tests](../tests/IntegrationTests.cpp) via the
batch command. They use disposable End layouts and a separate client
process. Check old schema 1 clients, plugin, and archive discovery,
binding isolation, malformed data, notifications, and SDK startup reads.
For the game test use [the integration guide](Declarative.md#verification).
Keep the older fixed-count trace procedures isolated from additional packs
and pages. Separate game observations from client test results.

### Restore actions

1. Use the sample with Hints Off, Effect Intensity 6, and Color Theme Emerald.
   Record the contents of another mod's saved settings.
2. Highlight Effect Intensity without editing and open Defaults. Restore Default
   should change only 6 to 5. Verify that focus returns to Effect Intensity.
3. Open Restore All Defaults. Cancel must be selected. Back out or press
   Cancel. The file should be unchanged. Confirm a second attempt and check
   for On, 5, and Azure with the sibling mod unchanged.
4. Exit and reopen Options. Check all three values and return to stock Camera.
   Verify that the game reset action remains isolated. The native tests cover
   stale saves and manifests, unknown keys, and a scrolled selection.

### Settings discovery before a game launch

For COMPAT-01 and MCM-01, follow [the native Settings research](NativeSettings.md)
and run [the offline probe](../tools/probe_settings.py) on each available executable.
The [synthetic tests](../tests/test_settings_probe.py) run in the suite above. Record
static results separately from live tests. Verify that GameBooster stays accessible
where the game offers it, Battle Settings remains unchanged, and repeated opening
or changing devices never adds a second MCM entry.

### Live field settings

Run LiveSettingsTests and MenuTests. On Steam 1.005 use a copied save.
Check title Options and normal System Options before and after the shortcut.

1. Tap Start and Esc separately. Check normal pause and resume. Hold each
   past 550 ms and release. Check a single native Mods list over moving
   gameplay. Check the compass, minimap, interaction prompts, and Commands
   hide while open and return on exit. Repeat with an existing hidden HUD.
   Compare first and repeated opens. Record the create, browser, and HUD
   times in the settings log. Check that opening does not repeat package
   discovery and that a provider value changed in play is current on reopen.
2. Verify a live plugin and a read-only package in Live Only and All Mods.
   Check View Settings, a long list, focus after Back, dropdown cancellation,
   slider adjustment, persistence, reset, and a restart confirmation.
3. With the independent provider and original clients, verify Get Lei'd
   has 13 fields and Modded Command Menu has two. Toggle a value and
   restore it. Compare the settings file to the original.
4. Load a field with another window focused. When Rebirth still polls the
   controller, tap Start for the normal menu, then hold Start for Mods.
   Verify navigation and Back work without changing the foreground window.
   Switch focus during a Start hold and again while Mods is open. Neither
   should cancel. Check that keyboard focus follows the game window.
5. Back from the root must skip Options. Repeat during combat,
   controller disconnection, and world travel. Check that the next regular
   title and System Options visit still appends exactly one Mods row.

6. Use both sticks, D-pad, shoulders, triggers, movement keys, and actions
   while browsing. The character and camera should stay put while the
   world continues. Hold Back through dismissal and verify no field action
   fires. Check fresh inputs immediately, including with one stick held.
   Release that stick and verify movement resumes on the next deflection.

#### Native PauseMenu evidence

- Offline reference for Steam 1.005 is the game executable with SHA-256
  `752807180c4ed919667ff0ec163046410187e873888dd75248e78aaa72e363dc`
  (REA identity `ev_f7ee7309c6a58e4ea3adf2964113b963aec9357d34eb77b722c956cb410517b4`).
  InspectBuild checks the field request against the registered EndSystemAPI
  pressed and down queries. Confirm the same FKey in the nearby map check.
  Replacing the call opcode in the inspection copy must invalidate discovery.
- On Steam 1.005 the live name resolved to PauseMenu. A short release
  returned the request once and a sustained hold opened Mods. Giving
  Options UI-only focus still allowed character movement in the field.
  Recheck input isolation separately from the native trigger on each build.

### MCM input and in-game access

Use Steam 1.005 for iteration. Repeat these checks on 1.004 at finalization.
Keep older title-only results separate from checks of the current DLL.

1. Open title Options, back out, load a disposable save, and open Main Menu →
   System → Options twice. Each visit should log one append with origin
   `title` or `system` as appropriate and exactly one additional row.
   Verify GameBooster and Camera keep their original positions and behavior.
2. Open MCM and Aether HUD. Wrap up to the last row, then return to the
   first group. Exercise a toggle, a slider, and a dropdown with each device
   listed in [the input guide](Registry.md#controls). Cancel once, save once,
   and confirm the saved value after reopening. Verify the right scrollbar.
3. Scroll the wheel on a slider. Only the preview should change. Check
   minimum, maximum, and the one-setting case. Confirm with a left click,
   cancel with a right click. Verify the wheel navigates rows again.
4. Switch from D-pad to stick, keyboard, and mouse in the same session.
   A held Confirm must not save twice. Back should unwind one level at a time.
   Check that stock Reset All does nothing in MCM. Exit to System and repeat.
   Record the device and distinguish hardware from simulated input.

## Standalone release check

Use an isolated game installation or test profile with a disposable save. Keep
the player's installation, mod list, and saves untouched.

1. Build a clean standalone package with no bridge, UE4SS headers, libraries, or
   environment overrides. Check packaged files and DLL imports for dependencies.
2. Start with the base game and reFramework alone. Verify that Settings opens,
   MCM shows only reLink Settings, stock options still apply, and Back restores focus.
3. Install only the framework's sample mod. Change a toggle, cancel a second edit,
   restart, and verify the first change persisted. Check its native menu entry.
4. Repeat with the optional bridge and a compatible UE4SS test mod. Confirm a single
   entry per mod. Repeat with the bridge unavailable and with initialization failure.
   Only bridge features may be unavailable. Recheck steps 2–3 without the bridge.
5. Record the build, game version, storefront, installed components, and observed
   results. Keep build, offline discovery, and in-game results separate.

The [interactive MCM prototype](McmPrototype.md) has a separate output
under `build\Prototype`. The [native menu tests](../tests/MenuTests.cpp)
exercise count discovery, reentrant setup, selection, press, Back, stock
routing, and recovery. For MCM-01 run the title procedure on both Steam
builds and check each trace with [check_mcm.py](../tools/check_mcm.py).
Confirm that the selected entry's description, heading, and focus match
the active page after each Back. Record the input device. A title test
covers only the first part of MCM-01.

### Sample Mod controls

For CORE-01 and MCM-01, run the [two-process sample procedure](SampleMod.md)
on each Steam version with the same prototype DLL. Run
`python -B tools/check_sample.py edit.log restart.log` for each pair. A pass
requires a canceled draft and a committed value for each editor, restored
stock Camera access, and a fresh process loading all three saved values.
Check the labels, selection, and slider position visually. Also run the
no-package procedure above with the sample manifest absent at launch.
[ControlTests.cpp](../tests/ControlTests.cpp) exercises the real JSON parser,
separate saves, bounds, malformed input, and repeated Windows runtime
initialization. [MenuTests.cpp](../tests/MenuTests.cpp) covers both empty
and populated navigation with synchronous menu callbacks.

### Manifest registry

Use the [four-mod test](Registry.md) for MCM-01 and SDK-01. Check each pair
with `python -B tools/check_registry.py edit.log restart.log`. Inspect all
four row icons, the banner, and text-only headers visually. Confirm shared
setting IDs keep separate values and that stock Camera still opens.
ControlTests covers duplicate mod IDs, malformed neighbors, and bad pictures.
MenuTests exercises continuous scrolling at 14, 15, and 25 entries, return
focus, header cleanup, and fallback when the scroll adapter is unavailable.
Also repeat the long-list run in Registry.md. Verify the native scrollbar
appears on the left for overflow and disappears again in stock Options.
Check the heading and help strip at both ends and during row recycling.
Keep the no-package and single-mod tests as separate baselines.

### Scrolling within a mod

Follow the [long settings test](Registry.md#scrolling-within-a-mod) for
MCM-01 and SDK-01 on both Steam builds. Check the native right scrollbar
and the parent list's left scrollbar together. Confirm slider alignment and
the entire six-choice dropdown at the bottom. Check each log pair with
`python -B tools/check_fields.py edit.log restart.log`. Verify all 36 saved
values and check that the four other mods retain their own settings.

ControlTests exercises 128 fields, the last saved value, and rejection at
129. MenuTests covers 12 versus 13 visible rows, nested scrolling, popup
position, immediate confirmation during wrap, and return to a short page.
The Python suite checks the long example and rejects trace regressions.

## Behaviors to preserve

Run affected scenarios during development and the full applicable set before release.
Use synthetic fixtures for offline tests. Add the test path beside each ID as coverage lands.

| ID | Exercise | Expected result |
| --- | --- | --- |
| CORE-01 | Run the standalone release check above | Core features survive the absence, failure, and removal of optional integrations. |
| COMPAT-01 | Simulate missing, duplicate, and incompatible native bindings | No guessed address or partial modification. Stock behavior remains, unaffected features work, and diagnostics identify the failure. |
| MCM-01 | Open Settings → Mods → sample mod. Apply, cancel, reset, and reopen with keyboard, mouse, and controller | Correct values, prompts, help, focus, and Back behavior. Game settings remain independent. |
| UI-01 | Test 0, 1, exactly enough to fit, one too many, and 100 added rows on each supported screen | Scrollbar appears only on overflow. Every entry remains reachable. Recycled rows show the right content and focus survives refresh. |
| UI-02 | Open equipment, switch party members, and visit changing rooms with and without retroFITS | Shared two-column Attributes and changing room enhancements remain active. Stock restrictions and actions survive. FITS-specific entries require retroFITS. |
| LOAD-01 | Reverse discovery order, reorder mods, omit a dependency, and create a cycle | Deterministic order. Invalid sets have actionable explanations. Independent mods continue to work. |
| LOAD-02 | Submit a pack twice, collide plugin names or container IDs, and include an unrelated pack | Resolve ownership before mount, reuse valid preparation, explain conflicts, and preserve native handling of unrelated packs. |
| LIVE-01 | Enable and disable an opted-in mod twice. Attempt a restart-only change, cancel, then confirm | No stale callbacks or duplicate rows. Cancel leaves state unchanged. Confirm shows pending state and applies on next start. |
| DLL-01 | Install two compatible DLL mods, then an unknown proxy with a conflicting name | Compatible mods run independently. Explain unsupported conflicts without overwriting files or loading an unknown proxy as a plugin. |
| SDK-01 | Load an older sample client and settings file, then malformed data | Compatible clients still run. Preserve values during migration. Report bad input without losing good data or breaking other mods. |
| HOST-01 | Reverse startup order of standalone and embedded copies, including an incompatible newer copy | One compatible provider owns each supported service. No duplicate hooks, entries, or mounts. |
| FITS-01 | Run with retroFITS, a second equipment mod, and a supported RebirthUI client during migration | Each row appears once. Selection, character changes, equipment, outfit state, and save reload still work. |

## Evidence and release decisions

Start with Steam 1.004, Steam 1.005, and Epic 1.005. Exercise discovery on additional
builds when available. A successful offline check cannot establish gameplay support.

For each relevant scenario record **passed**, **failed**, **blocked**, or **not run**,
the revision, environment, reproduction steps, and result. Compare with the previous
known-good behavior. Investigate regressions before release. If an intended behavior
changes, document the maintainer's decision and update the affected tests in the
same change. Never silently lower the baseline.

## Batch 3.2 archive ownership

Keep the [archive contract](Archives.md) covered by ArchiveTests.cpp and
ManagerTests.cpp. Exercise engine version selection and sealing, duplicate
handlers, lifecycle ordering, restart-only activation, phase dependencies,
preserved names, replacement validation, required failure, competing owners,
recursive dispatch, container conflicts, and release after a veto. Check
that the standalone build still works without retroFITS or UE4SS.

### Steam 1.005 isolated results

The 28 Python tests and the native TestBatch.cmd suite passed. The optional
pair used the current retroFITS checkout, with its equipment implementation.
A separate standalone retroFITS build, cache tests, weapon profiles, native
registration, and inventory fixtures also passed.

- Smoke32 used the initial standalone prototype with one Archive Observer.
  It accepted 14 managed and three loose packs. The Options log confirms
  the framework page and return to stock. The later paired run exercised
  the observer page directly.
- Pair32 used compatible managed packs plus three End/Mods plugins. Both
  handlers registered before the first managed archive. All 20 mounted.
- Original32 used cold cache and 14 original, unconverted managed trios.
  The three loose packs included ChapterSelectPlus and StoryStepsCore at
  their fixed ~mods paths. All 20 mounted. retroFITS recorded 16 converted
  copies and four original accepts. Options opened 23 MCM entries. The
  Aerith and enabled Archive Observer pages opened and Back restored the
  eight Options entries with focus on the MCM.
- Cache32 accepted all 20 again with 16 cache hits and reached title setup.
  The 42 managed files matched original hashes after exit. All four
  sessions preserved the 52 tracked live save and configuration files.

Framework SHA-256 for the paired checks and prototype packages
`DD46EB57F4B2D186265F03CC3371590912DC2E698EC61A3BC8756B84438D7E01`.
Paired retroFITS proxy SHA-256
`E31990A66AD5FE5B580AE8F68519846B1584A178FB7EFBEE264B522D2298ADF5`.

Keep Steam 1.004, other stores, in-field appearance, and equipment checks,
full UE4SS coexistence, and actual gameplay behavior of the two fixed-path
mods open. The startup checks establish archive acceptance only. They do
not establish a unique cause for the prior crash or universal compatibility.

## Compatibility, startup, and registration

Run TestBatch.cmd in a clean project with build tools, Python, and Windows
PowerShell. CompatibilityTests covers two trusted modules sharing one
filename in separate directories, rejected changed bytes, adapter lifecycle,
conditional patch staging, versions, supersedence, invalid paths, cycle
rollback, removal, deliberately overlapping IoStore IDs, and stable content
identity. DataMerge.ps1 checks distinct and identical edits, appended rows,
same-cell conflicts, a mismatched baseline, duplicate and renamed rows,
schema changes, and attempts to overwrite an input.

### Steam 1.005 evidence

Both UE33 and Integrated33 ran in an isolated Steam test copy with the
current paired retroFITS proxy, UE4SS, its 1.005 fix, BP loader helpers,
Keybinds, Chapter Select Plus, and StoryStepsCore. The early dispatcher
check succeeded. The first run opened Archive Observer under Options →
Mods and restored Options on Back. This clears the earlier missing menu
reproduction for this configuration.

Integrated33 used the final DLL with SHA-256
`14E28E26F2AE8A385ABFE067FF809ED8C6276D3CA8E726541B995FCF7D254D81`.
The fixture disabled the standalone GuardianBlade package, then supplied
identical archive bytes as a local conditional patch with a Cloud package
requirement. A separate appearance declaration represented Zangan Style.
The staged patch trio matched its source. The game accepted 20 archives,
including 16 prepared by retroFITS. Chapter Select Plus reported 137 steps
and StoryStepsCore started. The native Compatibility page appeared among
24 entries, scanned 20 archives, skipped zero, and showed zero shared IDs,
one selected patch, and one appearance. Confirm on a read-only row made
no edit. Back restored eight Options entries with focus on Mods.

The real test covers conditional deployment and menu behavior. The
fixture is not an author-provided gameplay fix. Overlap detection and
competing edits were tested with synthetic fixtures. All 42 deployed
files matched original hashes. The 52 monitored live configuration and
save files were unchanged after both sessions. Restoring the prior test
library reproduced its original deployment receipt. The UE4SS test copy
was parked after exit.

Open checks include Party Fix and PMM gameplay, chapter jumps, in-game
Data Object behavior, save compatibility, individual appearance rendering,
Steam 1.004, other stores, and Proton. A successful mount or registration
does not satisfy those checks.

## Batch 3.5 cooked Data Objects

Build.cmd runs CookedTests alongside the CSV checks. Require a known
BLAKE3 digest, independent scalar and array edits, backward string pointers,
identical edits, same-field and target-version conflicts, mismatched types,
and dependencies, invalid pointers, changed chunk bytes, non-overwrite
behavior, and intact following blocks in both generated containers.

To repeat the [Party Fix case](CookedMerge.md), use unmodified Steam 1.005
target and 1.004 author tables. Use a second reader to decode each field by
row name and property. Resolve frozen strings with signed displacements.
Compare the candidate to the primary plus only the secondary's two changed
cells. Compare every other named chunk and both PAKs byte for byte.

The 1.01 case passed offline for 3,541 rows and 34 columns, including
the original 1.005 values of all 11 version-specific differences. Both
generated CharaSpec exports had SHA-256
`164cb32a1a3d8a209d1d56861cdee26da252150a146f15da0c2c8b0092c11873`.
A wrong table, wrong serialization, and existing output directory failed
without publishing new output. No gameplay or mount was exercised.
Follow the [roadmap](Roadmap.md) for isolated gameplay acceptance.

## Managed Data Object deployment

CookedTests exercises the production archive manager on synthetic
containers. Verify single-member passthrough, a preflight that leaves
the mounted set alone, reuse of a verified result, changed baseline and
mod inputs, target build mismatch, conflicting scalar edits, changed
cache contents, separate deployed bytes, status rows, and restoration.
Run the normal archive suite for the shared staging and rollback paths.

### Steam 1.005 procedure

Use isolated profiles with copied saves. Establish a Party Fix-only
baseline with the main 1.01 archive and its two UE4SS modules. Include
the 1.005 UE4SS fix, RML 1.2.0, the supplied Modded Command Menu beta,
and Party Mod Manager 1.1.0. Leave optional BossWarpFix and animation
archives out. The test setup uses FFVIIHook 2.2i and a local Engine.ini
that selects Reunion's game instance. None of these plugins is required
by the core manager or merger.

1. Check the native trace for all five archives and the Blueprint game
   instance. Confirm PMM in the field and try a guest party change.
2. Use the [managed example](CookedMerge.md) to stage the original
   Party Fix, StreamGuardSword data, and GuardianBlade visual trio in the
   second profile. Keep the same loaders. Exclude the original loose
   Party Fix copy in this profile. Check Compatibility, the shared package,
   and the deployed row. Mount both generated trios and the companion.
3. Load the same chapter. Compare guest selection, movement, combat, and
   the sword's effects and sound. Compare live profile hashes after exit.
4. Disable the sword set and deploy again. Verify that all three original
   Party Fix files return and the merged report disappears. Enable both
   sword packages and compare the full deployment receipt.

### Observations

The initial solo profile mounted all five archives and loaded the
Chapter 13 Grasslands. Its title trace had a stock EndGameInstance and
the controller shortcut failed. With FFVIIHook, the title trace showed
BP_EndGameInstance_C and the isolated profile created a PMM save.
The tester confirmed Modded Command Menu and PMM's Active Party screen.

The paired test used the same deployment code as the exit companion in
an isolated offline harness. It reported seven scanned archives, no skips,
one shared package, and one deployed CharaSpec group. Independent reads
matched all 120,394 cells, the other 1,564 packages, both PAKs, and the
complete visual companion. Removing the two sword packages restored the
Party Fix originals. Re-enabling them reused the cache and reproduced
the original receipt. A live click-through of the exit prompt is a
separate check.

The first paired run mounted all seven archives but had no Mods row.
Both the stock and Reunion title traces had seven valid categories.
Only the parent differed. Recognize the observed numbered
BP_EndGameInstance_C parent alongside the numbered EndGameInstance
parent. Retain the MenuRenderingWorld route, the callback, list, and
frame checks, and the unknown-parent fallback. MenuTests covers both
parents, the field, and malformed names. Do not assume that acceptance
of a PAK implies that the corresponding Blueprint is active.

In the corrected Steam 1.005 run the game accepted all seven archives.
The MCM reused the verified CharaSpec cache, logged one shared package
(726EF95C69149A89), seven scanned, and zero skipped. It appended Mods
to the seven stock title rows. Nine entries registered. Compatibility
opened with six fields and Back returned to eight entries with focus
on the last one. The tested DLL SHA-256 was
`EEDA04CA327C218A420A2A5DFC6225D0C013CE1DB1E10E2C60BCED80E6970BC4`.

The tester confirmed that both the Grasslands and Party Mod Manager
worked with the corrected pair. All ten staged files matched the receipt.
The original trios matched their library copies. All 125 monitored files
in the normal Steam save and Saved/Config directories matched the pretest
snapshot at the final check. This establishes isolation for the monitored
paths, not general save compatibility.

Zack could not be selected in the solo test. No in-game result was
established for the guest battles, animations, materia, or Stream Guard
visuals and audio. Check the weapon on Zack. Cloud's Nail Bat is the
internal table reference and does not identify the visible recipient.
The corrected build was exercised with the standalone reFramework proxy.
The updated optional retroFITS pair was packaged separately and has not
been live-tested in this batch.

## Batch 3.6 independent Blueprint host

[The MVP release gate](Blueprints.md#acceptance-checks) remains open.
Keep the following regression checks even after legacy support expands.

- Run the standalone dependency scan and native Blueprint suites. Exercise
  malformed config, disabled-by-default startup, changed content, unsupported
  roots, multiple archives, missing dependencies, callback lifetime, and
  restart-only activation. Keep a negative graph test with an edge to a
  nonexistent second provider bundle and a positive two-bundle control.
- In an isolated Steam 1.005 profile with no third-party loader, enable an
  empty RFProbe actor and restart. Confirm one spawn under EndGameInstance.
  Reopen Options → Mods, inspect each entry and return to stock navigation.
- In a separate isolated lab, supply a matching empty parent for the original
  retroFITS preview actor. Strip any bundled Reunion packages from a copy
  first. Verify the child bytes and parent imports. Do not distribute either
  fixture. Validate source and destination export bundle indices. Never
  deliberately launch the invalid pair.
- Repeat the legacy acceptance checks with real mods before closing the gate.
  Verify field use and saved settings independently of the title test.

### Steam 1.005 results

The standalone RFProbe spawned without an alternate game instance or loader.
The first legacy trial stalled during synchronous preview class loading.
The child referenced provider bundle 1, beyond the empty parent's only
bundle 0. The validator now rejects unsupported pairs before the load.
With the independent parent split into two export bundles, the unchanged
cooked preview actor, and RFProbe each spawned once under EndGameInstance.
The preview actor SHA-256 was
`a7757918e523f2c5c19bff24f58b0136e6e98d214cb3e2d030c40202c7914e34`.
The archive and manifest changed for this experiment. The title trace
confirmed entry and return for both mod pages, framework settings, and
Compatibility. All 125 monitored original save and configuration files
matched after exit.

An offline inventory with the real PMM and command menu descriptors and
extracted snapshots showed five and three authored defaults respectively.
Both reported Reunion missing. These were read-only checks. They do not
demonstrate live configuration, PMM registration, guest selection, or
field use without Reunion. Steam 1.004 remains deferred.

## Batches 3.6 and 3.7 • Independent party preview and shared lists

Use [the isolated profile](PartyPreview.md). Never mount the original and
independent providers together. Retain a separate original-loader control.
Verify hash equality for the original save/config tree after every run.

- Run TestBatch.cmd. Include negative cases for changed packages, duplicate
  ownership, callback names, config snapshots, stale pages, reset rollback,
  and fresh-process replay. A failed contribution on a second surface must
  leave the first intact. Check disabled rows, duplicate IDs across owners,
  focus after replacement, member masks, and cleanup through 256 entries.
- Build the editor module and run its commandlet checks. Verify the provider
  against both original archives before every new cook enters the game.
- On 1.005, check the event probe and the exact two-client startup sequence.
  Follow the trace past registration. Expect the provider's extension
  callbacks before the actors activate, then a responsive field command UI.
- Change Member Control, cancel a second edit, and reopen. Reset one and
  reset all including decline. Restart, check readback, and repeat after
  travel. Check LB+A, guest movement and battle, return to title, reentry,
  and quit. Confirm one owner, no repeated input, and no stale callbacks.
- Enable two copies of the SharedLists sample with distinct manifest IDs.
  In Materia & Equipment → Party Members verify 200 rows under one entry.
  Scroll across 100/101 and to 200. Confirm selections remain independent,
  change character, detach one mod, then remove both. Check stock party,
  Changing Room, and equipment overflow with short and long lists. Compare
  two-column attributes, help bounds, and restored placement after exit.

### Steam 1.005 results

The first lifecycle trial rejected generic UObject dispatch for actors.
The corrected actor dispatch passed the event probe. On the independent
profile the unchanged clients registered as two actors and two exports.
With Party Fix, the native PMM page exposed four toggles. Changing Member
Control from Off to On wrote the matching profile. A fresh process replayed
it with successful readback and reached field command setup for six members.
The final provider cook passed 31 imported and 17 additional contract checks,
editor registration, extension, and Boolean tests. Both extension callbacks
ran in game before activation. Two native providers registered 100 rows
each. LB+A failed to open the menu on the first extension build.
Inspection then found that Get Mod Tools API references a parallel
ModActorClasses array. The revised build verified both class slots, bound
the command actor's Extension reference, and reached field command setup
with tick enabled. Both LB+A and LB+X still failed in the field.

After that failure the field adapter was changed to refresh the client's
own Cache Field Menus and enable input once per observed field widget and
controller pair. The first field trace recorded result=1 ready=1 input=1
component=1. Repeat on controller replacement and check there is no
second registration during ordinary party redraws.

In a separate diagnostic build, calling Toggle Modded Command Menu directly
created a visible original widget with a None heading and no entries.
Repeating with Populate Menu Entries, Check Field Menu Validity, and Mini
Menu Prepare still showed the empty widget. The provider's GetModLoader
returned a valid object, while the client's Get Mod Tools API returned
neither the expected singleton nor the extension. The cooked lookup casts
the game instance to BP_EndGameInstance_C and tests cast success before the
loader lookup. Both the launch argument and a disposable Engine.ini class
override retained EndGameInstance on Steam 1.005. No diagnostic auto-open
or game instance override is included in the build.

Keep the release gate open. Verify that a compatible Get Mod Tools API
lookup returns the exact actor and extension, check the two labels in the
original widget and only then repeat controller and guest tests. Recheck
the stock game instance, including field Options. All 125 original save
and configuration hashes matched after closing the isolated tests.

Open checks include controller interaction, guest gameplay, visual overflow,
live reset and cancel, repeated travel, quit callbacks, the original-loader
control, and the modern retroFITS pairing. Steam 1.004 stays deferred.


### Batch 3.6.1 • Command menu lookup on the stock instance

The empty-page result above is the baseline. Test against the exact
[Party Compatibility profile](PartyPreview.md). Keep the two original
clients, Party Fix, and the independent provider together in the isolated
Steam 1.005 profile. Exclude Reunion and all third-party loaders.

1. Run TestBatch.cmd. CommandLookupTests exercises a synthetic VM
   expression with different object identities, damaged instructions,
   a second cast target, an already-owned binding, restoration, and
   replacement of the function, buffer, or operand before teardown.
2. Verify the tracked descriptor and archive hashes. Launch and expect
   one client pair activation, with `Blueprint command lookup singleton=1
   extension=1` before activation. Enter the field. Require another
   successful lookup before a successful field cache and input binding.
   Check for the stock EndGameInstance in the field trace.
3. Open the original command menu. Verify both entries, select Party Mod
   Manager, and compare Active Party against the save. Repeat with a
   controller, then verify close, reopen, party changes, and travel. On
   observed normal teardown check for `Blueprint command lookup restored=1`.
   An external window close does not guarantee a quit callback.
4. Compare original saves, settings, and client archives after exit. The
   optional three-plugin set must be absent from the standalone install.

**Recorded Steam 1.005 evidence.** Lookup391A reproduced two missing
client references. Lookup391B displayed both named entries. Lookup391C
opened PMM's Active Party with Cloud, Tifa, and Aerith in front and Barret,
Red XIII, and Yuffie in back. These diagnostic runs called the original
Toggle Modded Command Menu and Switch Command Menu actions directly.
Lookup391D exercised the guarded adapter. Lookup391Release used the
packaged DLL without diagnostic input. Both release lookups passed, the
field cache and input component were ready, and both settings providers
registered. All twelve descriptor and archive hashes matched. See the Batch 3 field checks below for subsequent controller,
guest, and Reunion results. Keep Steam 1.004 for finalization.

### Party controller shortcut on Steam 1.005

1. Run TestBatch.cmd. PartyInputTests covers shortcut choice, blocked
   states, reconnect, cancellation, long holds, and consecutive openings.
2. Start the isolated Party Compatibility profile without Reunion. Confirm
   the command lookup and field cache, then look for
   `Blueprint field controller available=1`.
3. In free roam hold LB, tap X, and release both with SquareMenuTrigger
   enabled. Enter Party Mod Manager, check Active Party, back out with B,
   and repeat twice. Look for one `Blueprint controller command opened=1`
   per fallback. Opening once and retaining a hidden widget must allow
   another opening.
4. Repeat with SquareMenuTrigger off using LB+A. Verify the other shortcut
   leaves gameplay alone. Exercise a paused game, combat, background focus,
   disconnection, travel, and return to title. Never use a test pad DLL for
   physical checks.

Pad393A confirmed controller entry into Active Party and return to the
field with the diagnostic LB+A binding. Its object-existence check blocked
reopening. Pad393B used the client's configured LB+X binding, which the
tester confirmed. The trace recorded three openings. The final refactor
extracted the same binding and field predicates for offline tests. A live
test with SquareMenuTrigger off, combat and focus transitions, other
controller types, the glyph flicker investigation, and Steam 1.004 remain
open. Guest checks follow below.

### Batch 3 field and ownership checks, Steam 1.005

* B3Independent ran the prepared clients on EndGameInstance without
  Reunion, UE4SS, or FFVIIHook. The tester used PMM to add Zack and
  fought as him. Repeat after travel, save reload, and with the combined
  loadout before extending that result to other guests or profiles.
* B3Reunion used a separate installation. Seven archives mounted,
  the original Blueprint game instance retained ownership, and Options
  listed nine entries. The CharaSpec deployment matched the Party Fix
  and StreamGuardSword merge. This control checked startup and Options.
  Verify the replacement in the field separately.
* Run prepare_party.py with --check-only against both profiles. Expect
  the independent profile to pass and the Reunion installation to decline.
  Confirm renamed copies are covered by the package ownership tests.
* A lab patch fixture using real archives exercised activation, failed
  commit rollback, removal, and reactivation. Compare receipt and deployed
  bytes at each step. Repeat with a published compatibility patch.
* B3Roster showed eleven characters clear of Attributes. With two
  100-row providers, select row 200 and switch members. Verify provider
  two receives index 199 and the other member retains independent focus.
  B3Height showed ten complete picker rows above the two-column panel.
  Force four character rows in a lab build only to check overflow with a
  normal party. Rebuild with measured capacity before packaging.
  B3Edge confirmed the native left bar beside the portraits with seven
  members and four visible rows. Check visibility after the opening
  animation settles. The right placement put the bar over the game world.
  Enter a character's equipment, back out, and verify the roster keeps
  its position. Leave the screen and verify the original layout returns.
* B3White showed the white native thumb at the last member of the
  four-row test viewport. B3Full used the packaged DLL and recorded
  seven, then eleven members with capacity eleven and no forced bar.
  The picker reported ten rows. For future checks compare the settled
  screen with the opening transition and confirm the bar disappears when
  the roster fits. Keep custom thumb colors and the MCM styles intact.

## Dual-mode startup

Run ArchiveTests with a root proxy and nested DLLs sharing the same
filename. Check explicit enable, changed digest, disabled clients, page
ownership, and failed registration rollback. Verify the release ZIP has
only one client DLL and no player state. Test that DLL beside the game
and under reFramework/Mods in separate profiles. On Steam 1.005 both
placements reached the title screen. Managed startup reported one handler
and eight settings. Save and restore Outfit Sort. Verify field equipment
and archive conversion with actual packs before release.

## Registered SDK settings pages

Build the current matched pair and check for exactly one retroFITS entry,
five preferences, and three cache actions. Verify a live edit survives
reopening Options, cancellation leaves the INI intact, and Reset All skips
actions. Check title-only recapture and the field menu separately. Run
standalone to check that no client page appears without registration.
The equipment bridge must reject mismatched binaries. The retroFITS
repository owns the preference tests run by BuildModern.

In the isolated Steam 1.005 title menu, the registered page appeared
once with eight rows. Canceling and then saving Unlock All Modded
Outfits left it On after reopening the page. Recapture Now appeared
in the cache menu. Canceling that menu and confirming Reset All
restored UnlockModdedOutfits=0 in retroFITS.ini.

## Modded outfit unlocks in the matched retroFITS build

On an isolated Steam 1.005 installation, use a copied save with one purchased
outfit and unearned outfits from a chest, a shop, and a quest.

1. Open title Options → Mods → retroFITS. Check that **Unlock All Modded
   Outfits** starts Off. Cancel an edit, then enable it, and return to Options.
   Check for no restart prompt and confirm the choice persists after relaunch.
2. Load the copy. Check FITS, Outfit Appearance, and a changing room for the
   eligible outfits and variants. Check appearance-only and hidden entries,
   vanilla unlocks, weapons, and Beachwear restrictions. Verify the shop
   cannot charge for an already available outfit.
3. Turn the option off in the field. Reopen the lists and check the original
   requirements and prior purchase. Repeat with Reset All. Verify the cache
   controls still work and the toggle alone leaves save ownership unchanged.

## Batch 4.0 • Matched retroFITS preview

* Build the regular framework and run TestBatch.cmd. BuildModern.ps1
  adds a separate test using the actual retroFITS INI adapter. Confirm
  stale edits and read-only files fail without publishing new values.
  Reset both settings and verify unrelated favorites survive.
* Compare standalone startup before shipping a pair. B4SoloFits ran
  retroFITS 1.3.0 on Steam 1.005 with the managed packs parked outside
  Paks. Six entries registered without reFramework.dll loaded. B4SoloRF
  reached the field and equipment screen with the framework provider
  active, retroFITS absent, and two shared clients registered.
* In the isolated Steam 1.005 lab, B4Cold and B4Warm accepted 20 archives
  each. The first run converted 16 and used four originals. The second
  reused 16 cached copies. Both registered 12 playable entries. The
  PC0002_TifaSkin archive mounted but had no resolved appearance.
  Compare original pack hashes and live save/config hashes before and
  after the run. Never use a conversion count as a visual pass.
* In Options → Mods → retroFITS choose Name and disable Favorites First.
  B4Warm read back those values after relaunch. Check the FITS shortcut
  and MCM in both directions. Use copies of saves for outfit changes.
* With two test providers, select Cloud and open Party Members after
  FITS. B4Warm opened all 200 rows, returned to category five, rebuilt
  Cloud's model after a FITS selection, and reopened Party Members.
  Ocean Chocobo appeared in the equipment row. Check both ends of the
  list at rest, including the circular icon borders, white scrollbar
  on the left, no horizontal shadow, and no partial next row.
* B4Edges verified the earlier v1 layout on Steam 1.005 at 2560 × 1440.
  The native box showed four rows, with offsets 0 and 41 for five
  entries. Weapon, FITS, and Party Members had complete circular icons
  after the edge correction. Keep coverage for both stops and the
  middle of longer lists in NativeUITests.

### Shared layout ownership

* Run NativeUITests and RetroFitsTests through TestBatch.cmd. Require a
  single FITS row before registered pages, capacity-based overflow, and
  rejection of incompatible equipment bridges.
* Compare the same equipment views with and without the current pair. Verify
  the two columns, the roster ending above Attributes, and the taller
  picker. Check the first and last category icons. A five-entry list
  should fit when the measured capacity is at least five.
* Visit Set Materia and return. Compare the header and socket centers
  with the overview. Both must stay put, with the action prompts clear
  of Attributes. Keep both stat columns and the FITS and provider rows.
  Confirm the FITS comparison, character switching, and Party Members.
* Visit the booth. Confirm one host layout request for the description
  on attachment, uncut text, working variants, and no second expansion.
  Standalone retroFITS must retain its original layout and import list.

Steam 1.005 results at 2560 × 1440

* B401Pair measured capacity for six categories, showed all five entries,
  and sized the picker for ten. The outfit list opened and closed.
  Tifa's Loveless Songstress portrait and description appeared with one
  host layout request. This run also exposed a single column in Set Materia.
* B401Materia kept two columns while selecting Elemental Materia.
  It still moved the sockets up and hid two categories on entry.
  This intermediate behavior was superseded by a fixed layout.
* B401Fixed showed the same Materia header and socket positions before
  and during Elemental Materia selection. All five categories remained
  visible. The Remove and Swap prompts cleared the two-column Attributes
  panel. Back returned to the overview without changing equipment.
* B401RF reached the title screen with the framework provider active,
  two shared clients, and no retroFITS. Standalone retroFITS passed the
  import checks for nine proxy names. These checks did not repeat the
  earlier standalone field runs.

### Changing Booth and first load after restart

Use a copy of a Chapter 13 save in Costa del Sol. Redirect both the
game's user directory and the process's LOCALAPPDATA to separate test
directories. Copy any required ShopOwnership records there. Keep the
path short enough for the nested hashes and temporary file suffix.
Run retroFITS tests/SaveState.cmd from the project root.

1. Open the booth before opening FITS in the equipment menu. Check the
   LOVELESS portraits. The original B4BoothFirst run logged failed
   imports for Cloud, Barret, and Tifa. B4BoothReload28 showed Tifa's
   portrait with the booth widget supplying world context. No embedded
   portrait import warnings appeared on that run.
2. Select Cloud's infantry uniform, Helmet On, and Equip FIT. Save in a
   free slot. In the lab, slot 28 contained the helmet key but no
   override for Tifa. On the old build, a first load reported an
   unavailable or locked FIT. Reloading in the same process could
   conceal this failure.
3. Keep Cloud's helmet. On Tifa, keep Majestic Glamour equipped, hide
   the Loveless Songstress tiara, and choose Use as Appearance. Save to
   another free slot. Slot 29 held the helmet equipment key and Tifa's
   stock appearance key. The tiara preference belongs to retroFITS.ini.
4. Exit the process, then Continue directly into the latest save. In
   B4BoothReload29 on Steam 1.005, Cloud wore the helmet on the first
   field load. The log recorded restoration for player 0 with no locked
   FIT warning. The tester confirmed Tifa wore Loveless Songstress
   without the tiara while Majestic Glamour remained equipped.
5. Check the original files. All 245 monitored saves, configuration
   files, ownership records, and archive inputs matched their baseline.
   Verify again after any changes to loading or sidecar storage.

Keep upgrade, removal, additional display scales, and the Steam 1.004
pass in release testing. The booth run used a limited outfit collection.
