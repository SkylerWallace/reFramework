# Real mod compatibility on Steam 1.005

See the [December 16 retest](Steam1005Validation.md#compatibility)
before using the earlier results below. Archive validation now blocks
StoryStepsCore_P. The scripts can still start independently.

December 14, 2026. Windows x64. Isolated test install, copied profile,
stock archive hardlinks, dedicated writable Paks folder. No separate
RebirthUI candidate. The embedded equipment provider remains part of
the tested framework and retroFITS adapter.

- Framework SHA-256 `A0C16FA68EC543E8319A24B5959AB235D93A30D2850E09D874B7857DB5E50B53`
- Companion SHA-256 `85ACC5A0EAC8FB428194C8005C06C2C62C81E67BE9FF59C45B82C49038D80F54`
- Adapter built from the pinned retroFITS export at
  `c52c742f02f301824afb4d9071f5c6d4687ad530`. The current development
  checkout and the installed proxy were not replaced.
- Test scope was title Options, discovery, deployment, and startup.
  No field rendering, equipment selection, changing room, save reload,
  asset winner, chapter jump, Steam 1.004, or Proton claim.

## What the real packages showed

1. **Legacy meshes can crash at startup.** The 16 managed archives and
   loose Cait package failed with the adapter (Fits31) and without it
   (Standalone). Original names under `~mods` also failed (Original).
   The 14 managed cosmetics alone reproduced the same access violation
   before the title menu (Cosmetic31). With only their converted
   equivalents substituted, the same 14 reached the MCM (Converted31).
   This isolates a compatibility problem in the original asset set,
   without identifying a unique offending mod or a single invalid mesh.
2. **Conversion is not automatic in managed deployments.** The test
   driver called the pinned retroFITS `mod_containers::Prepare` with the
   1.005 target, using local Oodle and zlib decoders. It produced 29 mesh
   conversions across 14 of 17 sets. The adapter recognized local
   End/Mods outfits and logged a conversion for Nanaki. Its recipe-based
   loose replacement path looks under `~mods`. A managed archive goes
   under `~reFramework` and misses that route. Keep originals intact and
   validate compatible cached copies before any deployment.
3. **A manifest alone cannot relocate every mod.** Chapter Select Plus
   1.0.5 and StoryStepsCore 0.3.5 initialized through UE4SS. The scripts
   reported 137 offered steps but refused jumps with the renamed managed
   StoryStepsCore archive. The core checks for
   `End/Content/Paks/~mods/StoryStepsCore_P.utoc` by name. With both
   gameplay sets restored to their original paths and removed from the
   managed library, the missing-archive warning cleared. Leave these
   sets with their existing owner until fixed-path support is available.
4. **The installed UE4SS setup blocks the MCM.** UE4SS 3.0.1 Beta,
   UE4SS 1.005 Fix 1.2.0, the two gameplay mods, BP loader helpers, and
   Keybinds ran in the isolated tree. The game loaded the dwmapi and
   retroFITS D3DCompiler proxies plus the sibling framework DLL.
   Complete31 reached Options but did not append the MCM. In Coexist31
   a logging-only build recorded verified row, owner, list, and heading
   with dispatcher=0. The native UObject::ProcessEvent resolver returned
   no verified target. Stock Options remained usable. This finding
   applies to the combination tested. No single UE4SS plugin has been
   isolated as the cause. Preserve the runtime validation guard.
   Control31 used the release DLL and the same assets without the UE4SS
   stack. The MCM listed 22 entries. The last row opened at index 21
   and the scrollbar reached its 440-unit limit. Back restored the
   eight-row Options list including the MCM.

## Reproduction and regression checks

Use disposable copies only. Do not deliberately load unconverted legacy
files in a player install. Preserve a clean test profile and original
archive hashes. One archive set here means a PAK, UTOC, and UCAS trio.

| Check | Procedure and observed result |
| --- | --- |
| Local inventory | Copy Nanaki_CanyonDuds, PC0002_TifaSkin, and RemakeDressCloud into End/Mods. FitsOnly listed all three. Nanaki and Tifa opened as read-only pages. |
| Managed loadout | Supply individual schema 2 archive manifests for Guardian Blade, Yuffie Bahamut Mantle, Red XIII Rubber Harness, seven collar packages numbered 851–857, Aerith Sunny Robe, Barret Fiery Cape, Cloud Maritime, Tifa Zangan Style, Chapter Select Plus, and StoryStepsCore. Use short display names. Keep ZCaitPIB_P loose. The first 13 listed cosmetics and Cait required conversion. Tifa and the two gameplay archives did not. |
| Ownership | Place a renamed copy of Guardian Blade’s UTOC under a separate End/Mods test folder. Validation blocked the same container ID. Remove the fixture before launch. |
| Load plan | Declare Chapter Select Plus at order 0 with a dependency on StoryStepsCore at order 1. The framework staged the dependency first. A new process read 16 active receipts. All 48 file hashes matched the selected sources. Asset-level priority remains unverified. |
| Restart workflow | In Converted31, open Aerith Sunny Robe and disable it. Confirm and choose Later on leaving the MCM. After a normal exit the receipt fell from 14 to 13 and the archive was absent. The test driver restored it before the larger run. |
| Real INI | Bind General / UseCache in a private copy of UE4SS-settings.ini. Toggle 1 to 0 through the framework, rediscover, and restore 1. The file matched the original hash. The restored file was copied to the isolated UE4SS directory for startup. Direct writes to a DLL’s unrelated fixed path and live reload were not tested. |
| Proxy support | The pinned bridge avoided competition for D3DCompiler_43.dll. A separate dwmapi.dll started UE4SS. This does not establish arbitrary same-name proxy chaining. |

The offline driver linked the framework’s own registry, settings,
planning, and deployment objects. It and the mesh scanner are test tools,
not part of the released DLL. All 28 Python checks passed. After the
nine runs, the original 52 monitored save and configuration files
matched the hashes captured for each run. No player loadout was edited.
The isolated tree remains in the Control31 configuration.

## Recommended follow-up

1. Add version-aware mesh validation and cached conversion before
   deployment. When a required conversion fails, preserve the previous
   deployment and identify the package in the MCM.
2. Test optional UE4SS compatibility with just the loader, then add the
   1.005 fix and other plugins individually. Require validated dispatch
   and preserve standalone startup.
3. Detect path-dependent content, keep it inventory-only by default and
   support opt-in adapters that respect loader and Vortex ownership.

## Legacy compatibility matrix

Steam 1.005, Windows x64, December 15, 2026. Based on `f5034c6` with
Batches 4.5.5 and 4.5.6. Framework DLL SHA-256 prefixes were `02BB33F6ED87`
and `2F08095A3611` respectively. These runs used the paired retroFITS
1.3.0 build and a copied profile. See the [repeat procedure](Regression.md#batches-455-and-456).

| Target | Verified | Scope remaining |
| --- | --- | --- |
| Deployed Vortex packages | Read-only inventory kept 48 attributions across 99 findings. Seven same-title plugin rows became distinct. Two were checked in the native menu with lab links. | A real purge and redeployment was not performed. |
| FFVIIHook 2.2i, original Reunion and its menu 1.2.0, Dresscode | Exact proxy or descriptor matches. Dresscode's 1.2.3 archive contains a descriptor reporting 1.2.2. | Discovery only in this independent profile. The [subsequent original Reunion run](ReleaseCandidate.md#dresscode-ownership) verified Dresscode actor startup on Steam 1.005. |
| Modded Command Menu beta and Party Mod Manager 1.1.0 | Independent provider verified 133 packages, registered both clients once, completed five callbacks each, and exposed two and four live settings. The command cache and input became ready in the field. | Controller interaction, repeat travel, and guest combat need a current retest. |
| Party Fix 1.01 | Base archive mounted. Main and optional animation indexes and both native DLL pairs matched offline. Wrong-folder and absent companions raised warnings. Restoring the warp helper cleared its warning in the game trace. | The library DLLs stayed unloaded. The animation add-on and native gameplay effects remain unverified. |
| Chapter Select Plus 1.0.5 and StoryStepsCore 0.3.5 | Both archives mounted. The separate UE4SS run started both scripts, offered 137 steps, and reported the native helper ready. The same game reached the field. | Selecting a chapter step and checking the result is deferred. |
| UE4SS, 1.005 fix, Kismet Debugger | Original loader, fix, debugger, and Chapter Select Plus DLLs were resident in the control process. Removing the proxy and runtime restored independent startup and scanning. | This exercised the original loader. No third-party DLL was certified for direct InitializeASI loading. |
| External content and retroFITS | Fourteen managed external packages, three native plugins, and twelve playable outfit entries registered. | Visual correctness of every item was not checked. |

All 20 built-in filename and SHA-256 pairs matched reference files across
the two provider trees. On the installed copy, 11 rows had exact descriptor,
index, or DLL matches and 23 remained unlisted. Findings include components
and group headers. Counts do not measure gameplay compatibility.

Four full runs covered independent field startup, the corrected menu, field
startup alongside UE4SS, and recovery without it. Each mounted the same 24
archives as the 4.5.4 baseline with no failed outcomes and logged detachment.
The menu displayed 35 browser rows and 25 Compatibility rows. Confirm left
the last row read-only. Mouse Back restored Compatibility focus and then
stock Options. All 614 distinct monitored inputs, settings, and saves
retained their hashes. Steam 1.004 remains scheduled for finalization.

The optional loader logged the same FUObjectHashTables lookup warning
as the pre-existing installation. The tested clients still initialized.
The earlier isolated startup crash was not reproduced. Its cause remains open.
