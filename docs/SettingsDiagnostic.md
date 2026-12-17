# Phase 0 · Standalone Options diagnostic

This Windows x64 DLL observes the game's native Options menu for the
[proposed MCM row](NativeSettings.md). It adds no rows and changes no settings.
It logs calls and forwards the original arguments to the game once.
Use it for short diagnostic runs. It is unsuitable for a general mod loadout.

## Repeat a run

1. From the project root on Windows, run `Build.cmd` with Visual Studio C++
   x64 tools, a Windows SDK, and vswhere installed. This runs the registration
   tests and builds `build\D3DCompiler_43.dll` and `build\InspectBuild.exe`.
   A binary package already contains the DLL. The runtime needs no Python,
   UE4SS, Reunion, retroFITS, or RebirthUI.
2. For a local, trusted game executable, run the following development checks.
   The inspector maps the file as data at its preferred base. It never starts
   the game. If the base is unavailable, retry from a clean process.

   ```powershell
   python -B -m unittest discover -s tests -v
   python -B tools/probe_settings.py "path-to-game\End\Binaries\Win64\ff7rebirth_.exe"
   .\build\InspectBuild.exe "path-to-game\End\Binaries\Win64\ff7rebirth_.exe"
   ```

3. Use an isolated copy with stock assets and a disposable user directory.
   Keep the game closed while installing. Verify that Windows has the real
   `D3DCompiler_43.dll` in System32. These Steam builds import only
   `D3DDisassemble` from that DLL. This test proxy forwards just that export.
   Confirm imports again on a different build. Never overwrite another mod's
   DLL or replace a system file. Copy the diagnostic DLL beside
   `End\Binaries\Win64\ff7rebirth_.exe` in the test copy only.
4. Launch with Steam running and use a separate `-UserDir` profile. Look for
   `%TEMP%\reFramework-Settings-<pid>.log` from the game process.
   At the title screen open **Options → Camera**, open the first slider, and
   back out of the slider, Camera, and Options without changing the setting.
5. Continue a disposable save. Open **Main Menu → System → Options**.
   Repeat Camera and the first slider. Back out to System, reopen Options,
   then back out, and quit. Record the menu labels, input device, and approximate
   action order separately. A trace cannot establish visual focus by itself.
6. After process exit, use the [trace checker](../tools/check_trace.py).
   Use `--require-system` to demand a full sample after a System menu press.
   Remove only the test DLL when finished. Never unload it from a running game.

   ```powershell
   python -B tools/check_trace.py "path-to-trace.log"
   python -B tools/check_trace.py --require-system "path-to-trace.log"
   ```

The checker requires a complete session, one observed callback thread, matching
returns for non-setup calls, all six list callbacks, and at least two positive
count pairs on one menu instance in one interval. Interval zero begins at startup. Each System press
starts another interval. A press may select something else in System. Always
pair the trace with the manual steps. A missing marker makes that route
inconclusive. The checker rejects partial sessions and undecoded frames.

## How it works

- [Bootstrap](../src/Bootstrap.cpp) forwards the compiler call on demand.
  The observer starts during process attach, before Unreal copies its native
  registration tables. Discovery runs synchronously under the loader lock.
  This is a diagnostic trade-off. Avoid loading libraries or waiting on other
  threads there. Revisit the bootstrap and startup cost before shipping.
- [Discovery](../src/Discovery.cpp) uses the vendored MIT-licensed
  [rebirth_addr 2.0.0](../third_party/rebirth_addr/LICENSE) by CaitGPT,
  copied from the local retroFITS source. It checks class-scoped registration
  tables, name uniqueness, parameter names, kinds, offsets, sizes, flags,
  PE sections, and that registration has not already happened. No executable
  address, version switch, or build hash selects a callback.
- [Registration](../src/Registration.cpp) exchanges the six Settings function
  pointers one at a time in registration data. A conflicting pointer triggers
  rollback of earlier changes in the group. The two context groups are
  independent. The program does not patch game instructions or the disk image.
- [Observer](../src/Observer.cpp) checks the live frame against the current
  function and object before decoding parameters. It confirms named
  `EndVirtualScrollBox` instances and matches setup delegate names and target
  object indices. `left` is the count for `LeftMenu_ScrollBox` and `right`
  for `SettingList`. They are sampled at callback entry, before the original
  function runs. A value of `-1` means unavailable or unsampled. Setup events
  only sample counts at index zero. A return marker with the same sequence
  number brackets nested activity for selection and press callbacks.
- The log contains uptime ticks in milliseconds, thread IDs, event sequence
  numbers, class and object names, object indices, parameter sizes, and counts.
  Object indices may be reused. They do not establish lifetime or provide a
  persistent weak handle. `outer` describes UObject ownership, which can
  differ from the visible parent. The DLL records no setting values, raw
  keystrokes, save contents, or memory dumps.

## Recorded observations · 14 December 2026

Both isolated Windows x64 Steam tests used the same DLL, SHA-256
`b7e5b4c5e75647af2007865e2564b3c4f1912af08086a9fedaaa40c87eb70e91`.
The [original research](NativeSettings.md#evidence-and-limits) identifies both
game executables by SHA-256. The check used stock game assets, separate copies
of an existing test profile, and no other mod DLL. No assets or saves belong in
the repository. Static inspection, live observation, and a future MCM insertion
test answer different questions.

| Check | Steam 1.004 | Steam 1.005 |
| --- | --- | --- |
| Offline discovery, three callback groups, and two engine globals | Passed | Passed |
| Title → Options → Camera → first slider | Six callbacks decoded | Six callbacks decoded |
| Title initial counts → Camera counts | 7/7 → 7/15 | 7/7 → 7/15 |
| System → Options | Passed, including reopening | Passed, including reopening |

### What the title trace establishes

The 1.004 title test and the separate 1.005 title test followed the same
sequence through the first 52 calls after excluding timing, thread, instance,
and generated name suffixes. The later manual 1.005 trace includes only the
first 30 title callbacks, which also matched. All list callbacks on each
build were on one thread. The runtime class was
`MainMenu_OptionsTop2_C`, with an `EndGameInstance` outer. The optional
`EndStartMenu.OnOptions` registration succeeded but did not fire for this
keyboard path. Its absence cannot identify gameplay.

| Sequence | Observation |
| --- | --- |
| 1 and 8 | Repeated setup of category zero with the same `MainMenu_Cell_C` object. Seven categories. Right count unavailable. |
| 15 | First `MainMenu_Options_Btn2_C` setup. Both counts now seven. |
| 21 and 31 | Category selection changed from zero to one. |
| 32 | Camera category pressed while both counts were seven. |
| 36 and 46 | Option setup at zero and initial option selection happened inside the category press, before its return. The right count was now 15. |
| 52 | First option pressed and returned. |

On 1.004, backing out of Camera and moving up twice produced indices zero then
six. Pressing six opened the separate keyboard binding screen, with no subsequent
normal option press needed. A stock category may have its own navigation path.

The original diagnostic rejected setup events because the static descriptor
allocates 16 bytes while live `UFunction::ParmsSize` is 12. The widget occupies
the first eight bytes and the index ends at byte 12. Selection and press each
report four bytes. The revised checks accept only the expected field shapes and
either the unpadded or aligned row size. The recorded results use the revised
DLL. The initial bad trace and a launch with zero callbacks do not count.

### In-game comparison

Both manual **System → Options → Camera** runs passed `--require-system`.
Each covered the six list callbacks on a single in-game Options instance,
a press on the first Camera control, a return to System, and a second opening
of Options. Both sessions ended with a matching callback total and all expected
returns. The same 52 monitored save and configuration files in the live
profile matched both pre-run snapshots.

| Observation | Steam 1.004 | Steam 1.005 |
| --- | --- | --- |
| Whole session, including title and System | 142 callbacks | 124 callbacks |
| System presses that opened Options | #56, #111 | #31, #89 |
| List callbacks on first opening / reopening | 54 / 30 | 57 / 34 |
| Initial category / option counts | 7 / 7 at #77 | 8 / 8 at #54 |
| Camera press, zero-based category index | 1 at #88 | 2 at #68 |
| Camera rows and first option press | 15 rows, index 0 at #110 | 15 rows, index 0 at #88 |
| Reopening, right count at first setup → category selection | 15 (#112) → 7 (#131) | 15 (#90) → 8 (#111) |

Compare the two intervals starting at the System presses. The full sessions
include different amounts of title navigation. The first Camera visit also
includes extra option selections on 1.004 (0 → 14 → 0) before the first slider
press. No equivalent detour appears on 1.005. Neither trace captures input
devices or setting values.

**Routing.** Both builds reported `MainMenu_System_Test_C.OnLeftMenuPressedItem`
at index zero before each opening. The same Options class as at the title
screen, `MainMenu_OptionsTop2_C`, ran under `MenuRenderingWorld` in-game.
The title instances had an `EndGameInstance` outer. The observed outer and
System press are useful cross-checks. Neither a class name nor a particular
System index establishes the route by itself.

**Category order.** The 1.005 title list had seven categories and the in-game
list had eight. Camera moved from the second position to the third in-game.
This is consistent with the additional `GameBooster` enum member in the
[static analysis](NativeSettings.md#what-changes-between-builds). The observer
logs positions and counts, so the extra row's label and enum ID remain unverified.

**Rebuilding and reuse.** Both builds selected the first option before the
Camera press callback returned. Further setup events followed the return.
On reopening, the right list briefly used the old count of 15 and set up
index 14 before resetting. Additional setup calls followed the initial
category selection and the System press return on both builds. None of
those individual events proves that the rebuild is finished.

Each build reported the same Options object index across openings. All seven
or eight category widget names reappeared, with some assigned to new positions.
For example, the name at category zero on the first opening appeared at the
last category on reopening (#57 → #118 on 1.004 and #32 → #97 on 1.005).
Treat every setup as a fresh binding. Clear framework styling and actions
when a cell returns to a stock position. Widget names and object indices
alone cannot prove lifetime.

## Implications for Option A

Derive the proposed MCM position from the validated stock left count on
each opening. The first unused zero-based positions in these in-game runs
were 7 and 8. Hard-coding position 7 would intercept a stock row on 1.005.
Keep the framework key separate from the game's enum. Repeated setup calls
rule out appending once per setup event. A framework press must be intercepted before native handling
begins, since the original can synchronously rebuild and select the other list.
Keep a separate record of the last real selection.

The traces do not establish that changing the left count alone is safe. Before
enabling a visible row, test controller and mouse routing, focus after Back,
a pending stock edit, instance expiry, recycled cells, scrolling, and repeated
opening. Compare Battle Settings and Extra Options. Check for direct readers
of the selected index, and confirm that no stock listener sees a synthetic
position. Verify Epic and future patches separately. Engine layout checks reduce
risk but cannot guarantee compatibility after an update.
