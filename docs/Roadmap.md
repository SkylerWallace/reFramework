# reFramework roadmap

## 1.1.0

The [player package](DllOnly.md) uses one DLL. Keep [updates](Updates.md)
optional. Continue Steam 1.004, Proton, and managed loadout validation
separately from the Windows release and offline rehearsal tests.

## Historical 1.0.0 plan

Use 0.3.0 as the feature baseline. Prioritize regression fixes, live
verification, documentation, and cleanup. Record the exact game build,
loadout, and results for each release check in the [regression plan](Regression.md).

Keep development private through validation. At 1.0.0, prepare a single
initial commit for the public repository. Before changing visibility,
review the files, assets, licenses, tags, and releases that would become
public. Preserve a private backup of the development history.

### Release preparation

- 5.4 [Local packaging and installer rehearsal](Release.md). Verify the
  standalone pair and author kit separately. Retain the tested hashes.
- 5.5 [Player instructions](Installation.md) and [offline author guide](../AuthorGuide.md).
  Keep checkout-only tasks separate from the kit.
- 5.6 [Source cleanup and public repository audit](PublicReadiness.md).
  Keep the development history and old releases private.
- 5.7 [Cross-version startup, menus, and field entry](SteamCompatibility.md).
  Both Steam builds reached the field. The updated managed retroFITS client supports both versions.
- 5.8 [Hands-on checks](SteamCompatibility.md#batch-58-with-a-tester).
- 5.9.0–5.9.3 [Framework updates](Updates.md). Automatic checks, explicit
  approval, manual installation, the Vortex Nexus Files link, and optional
  bridge deployment and rollback rehearsals.
  Verify the public feed and stock Rebirth extension before release.
- 5.10 [Steam candidate checks](ReleaseCandidate.md) cover standalone,
  independent, and original Reunion installations, search, and recovery.
- 5.11 [Package rehearsal](ReleaseCandidate.md#511--package-rehearsal)
  covers the matched pair, author SDK, and upgrade from 0.3.0.
- Before 1.0.0, finish [hands-on and publication checks](ReleaseCandidate.md#before-public-release).
  Preserve the private repository and prepare a separate reviewed source snapshot.

### Nested mod settings

- 5.3.1 [Declarative submenus](Declarative.md#nested-settings) organize existing settings by path.
- 5.3.2 [Dynamic pages](CppSDK.md#dynamic-pages) let native clients build a branch on demand with scoped resets.
- 5.3.3 The retroFITS Outfit Editor uses these pages for per-FIT preferences.
  See [verification and remaining checks](Regression.md#nested-mod-settings).

### Steam 1.005 validation

- 5.1.3 [Startup and recovery](Steam1005Validation.md#startup-and-recovery).
  All 30 original full launches reached the title. The
  [focus test](Steam1005Validation.md#title-prompt-and-window-focus)
  reproduced the apparent timeout at the native title prompt. Check
  focus and input before classifying a slow launch as a hang.
- 5.2 [Compatibility](Steam1005Validation.md#compatibility). Verified
  independent client startup and group preferences. Chapter Select
  Plus and controller gameplay still need confirmation.
- 5.3 [Performance](Steam1005Validation.md#performance). Compared idle
  menus, first opens, archive checks, and a stationary field scene.
  Reusing lookups within a field menu check reduced its median cost by 61%.

### Batch 5.1 reliability

- 5.1.2 [checks archive headers before mounting](Archives.md#archive-integrity-before-mounting)
  and reports blocked files in Compatibility.
- 5.1.1 keeps startup independent of logging, protects recovery checkpoints,
  checks companion readiness, and fixes INI and Blueprint value handling.
  [Verification and open startup crash](Regression.md#batch-511-startup-and-settings)

### Batch 5.0 UI review

- 5.0.1 uses one right-aligned action strip with native button icons.
- 5.0.2 separates help text from controls and distinguishes read-only pages.
- 5.0.3 clarifies search results, filter choices, profiles, and directory state.
- 5.0.4 shows available Load Order actions, phase limits, and pending changes.
- 5.0.5 restores prompts across dialogs and menu transitions and aligns
  live field input with the displayed controls.

- 5.0.6 adds checkbox, switch, and single-choice radio presentations.
- 5.0.7 adds bounded number entry, decimal sliders, and editable text.
- 5.0.8 adds automatic legacy thumbnails, square artwork, and focus previews.
- 5.0.9 adds collapsible groups, conditional visibility, searchable choices,
  and registered native action buttons.
- 5.0.10 adds SDK support, author checks, and a
  [control example](../examples/SettingControls/reFramework.json).

Track live coverage and follow-up checks in the
[UI regression checklist](Regression.md#batch-50-mods-ui).

## 0.3.0 private test release

- Hold Pause in free roam to open [live mod settings](Management.md#live-mod-settings).
- Review [automatic startup](Installation.md) before upgrading from 0.2.0.
- Use the author kit for [native icons](NativeIcons.md), [dual-mode plugins
  and mod-owned pages](CppSDK.md).
- [Get Lei'd 1.0.1](ReunionClients.md#get-leid-101) supports the original
  descriptor, verified Vortex hardlinks, and automatic settings. Additional
  legacy clients still require review and an exact content fingerprint.

The [standalone package](https://github.com/SkylerWallace/reFramework/releases/latest)
ships the [DLL and matched companion together](SingleDll.md).
Use the [porting walkthrough](Porting.md) for a mod and the
[regression plan](Regression.md) for framework changes.

| Area | Available on this branch | Remaining checks |
| --- | --- | --- |
| Mod management | [Load order and filtering](Management.md), [profiles](Profiles.md), [automatic archives](AutomaticArchives.md) | Repeat physical controller navigation and live Vortex deployment with the release build. |
| Authors | [Templates and checker](../AuthorGuide.md), [C++ SDK](CppSDK.md), [Blueprint settings](BlueprintConfig.md) | Validate each port in game. Automatic extraction is limited to supported clients. General manifest generation from an editor Blueprint is a proposal. |
| Compatibility | [Legacy loader support](LegacyDiscovery.md), [Reunion clients](ReunionClients.md), [Data Object merging](CookedMerge.md) | Extend the [real mod matrix](RealModValidation.md) with exact versions and observed behavior. |
| Recovery and distribution | [Installer, rollback, and native startup recovery](Installation.md) | Before wider distribution, repeat the checks for startup failure, recovery, normal restart, upgrade, and removal with the final binaries. |
| Release validation | Steam 1.005 is the iteration target. | Verify standalone and paired builds on Steam 1.004 and 1.005. Track Proton separately. |

## Field evidence

In the [retroFITS preview](retroFITS.md), reFramework owns the shared
equipment and Changing Booth layouts and startup archive routing.
retroFITS supplies outfit content and mesh conversion. The booth
and cold reload checks passed with an equipped variant and a separate
appearance override.

The [independent party preview](PartyPreview.md) and [shared native lists](NativeUI.md)
ran in the field on Steam 1.005. The tester opened Party Mod Manager
with LB+X, added Zack, and fought as him without Reunion. The separate
Reunion control kept the original host. Two shared page providers supplied
200 rows, with the last selection reaching the second provider.
Follow the [Party Fix checks](Regression.md) for remaining coverage.
Compare Zack, Sephiroth, Vincent, and Cid across movement,
party changes, battle transitions, and the sword's presentation. Keep
guest-specific failures separate from baseline or deployment problems.
The opt-in merger now handles source profiles, cache invalidation, rollback,
and status reporting. Unrecognized asset formats still need author review.

## Batch reference

| Batch | Scope |
| --- | --- |
| 4.4.0 | Automatic recognition and management of conventional mod distributions |
| 4.4.1 | Simplified manifests, optional metadata, and configuration bindings |
| 4.4.2 | Native C++ SDK refinement and examples |
| 4.4.3 | [Blueprint SDK and configuration integration](BlueprintConfig.md#direct-actor-settings) |
| 4.4.4 | [Author documentation, templates, and validation](../AuthorGuide.md) |
| 4.5.0 | [Read-only legacy discovery and compatibility database](LegacyDiscovery.md) |
| 4.5.1 | [Legacy DLL interoperability with per-profile approval](LegacyDiscovery.md#use-an-original-dll-or-asi) |
| 4.5.2 | [Legacy Blueprint discovery, registration, and lifecycle](ReunionClients.md) |
| 4.5.3 | [Automatic Blueprint settings extraction, editing, and persistence](BlueprintConfig.md#original-reunion-clients) |
| 4.5.4 | [Vortex package identification](LegacyDiscovery.md#vortex-deployments) |
| 4.5.5 | [Real-world compatibility matrix and additional fingerprints](RealModValidation.md#legacy-compatibility-matrix) |
| 4.5.6 | [Companion checks, repeated deployment titles, and loader coexistence](Regression.md#batches-455-and-456) |
| 4.6.0 | [Installation and recovery with the full loadout](Regression.md#batch-460-installation-and-recovery) |
| 4.6.1 | [Startup recovery, Safe Mode, and last known good profiles](Installation.md#startup-recovery) |
| 4.6.2 | [Automatic Safe Mode and native title-screen recovery](Installation.md#startup-recovery) |
| Post-MVP | Graphical author tool and optional UE4SS bridge |

## Batch 3.6 • Reunion independence

The MVP requires an independent Blueprint host and compatibility with
the [legacy test set](Blueprints.md). Keep the base game launch and native
Options independent of third-party loaders. Track these milestones separately.

1. Map [cooked imports and signatures](BlueprintContracts.md). Confirm event order in game.
2. Discover and start opt-in Blueprint actors. Verify world changes and cleanup.
3. Supply compatible parent classes, interfaces, config types, and event dispatch.
4. Bridge supported configuration to Options. Validate saved values and resets.
5. Exercise command menu input, PMM registration, and guest switching.
6. Run the legacy set without RML, then repeat with RML present to check ownership.

Defer general binary merging, a world overlay, and additional loaders beyond
the MVP. Keep Steam 1.004 live testing for release finalization.
