# Phase 0 · Native Settings and the MCM

**Recommendation** — Prototype a framework-owned row at the end of the existing
Settings category list. Keep the mod list and settings pages in a separate navigation
stack made with native controls. The game should only ever receive its own category IDs.

**Scope** — This page records the original static analysis on two Steam executables.
See [the standalone diagnostic report](SettingsDiagnostic.md) for live observations,
including the difference between descriptor size and dispatch size.

## What changes between builds

| Windows x64 executable | Category enum | Callback groups sharing names | Groups matching all six shapes |
| --- | --- | --- | --- |
| Steam 1.004 | Seven values, IDs 0–6 | 2 | 1 |
| Steam 1.005, build 23447986 | Eight values, including `GameBooster` at ID 7 | 2 | 1 |
| Epic 1.005 | Untested | Untested | Untested |

Both binaries define `GamePlay`, `CameraController`, `Sound`, `Language`,
`Graphics`, `Gamepad`, and `Keyboard`. The local project header
`EMenuItemCategory.h` still ends at Keyboard. Assigning ID 7 to MCM based on
that header would collide with GameBooster on 1.005.

The enum describes possible categories. The menu builds a separate, ordered array
of category IDs. Both builds show Graphics being inserted before Sound in the
initialization code. The number and order of visible entries must come from the
current list. No fixed position, enum length, translated label, or assumed last category
is a safe insertion point.

## Following the native menu

The local FF7R2UProj headers under `Source/EndGame/Public` identify two potential
hosts. `EndMainSystemMenu.h` and `EndStartMenu.h` both declare an `OptionsMenu`
of type `UEndMainOptionsMenu`. `EndNewOptionsMenu.h` declares a subclass.
The generated private method bodies are stubs. Verify the in-game System path
first. Treat the title screen, Extra Options, minigame menus, and Battle Settings
as separate contexts.

### Independent checks on both executables

1. **Ownership.** The reflected function records group the three `OnCategoryList*`
   callbacks and the three `OnOptionList*` callbacks under a single outer function.
   A second owner shares the category trio. Both binaries contain the qualified
   category delegate names for `UEndBattleSettingWindow` as well as
   `UEndMainOptionsMenu`. A global name lookup could modify Battle Settings.
2. **Registration.** The Settings class has a 20-entry function link array and a
   corresponding native name/function table on both builds. All 20 names match
   in order and each constructor leads to the same outer function. Its class construction
   path references `EndMainOptionsMenu` and `/Script/EndGame`. The corresponding
   property descriptors include `_CategoryItems`, `_OptionItems`, and
   `_BillboardImagePaths`. Twenty is an observation, never a compatibility gate.
3. **Widgets.** Tracing the qualified delegate references back to widget lookup
   and name initialization identifies `LeftMenu_ScrollBox` for categories and
   `SettingList` for options. Both receive the same initial count through the
   same setter. The count write and delegate fields agree with the reflected
   `EndVirtualScrollBox` layout. Confirm the concrete type and bound owner on
   each live instance before using it.
4. **Dispatch.** The callback thunks lead to the behavior below. These are static
   code paths. They do not establish which input devices reach them or whether
   another path bypasses them.

| Category callback | Reflected arguments | Observed path and implication |
| --- | --- | --- |
| `OnCategoryListSetupItem` | Object `ItemWidget`, int32 `CellIndex` | Checks index, reads a category byte, then indexes the label list. A synthetic row needs its own setup and recycled-cell cleanup. |
| `OnCategoryListSelectedIndexChanged` | int32 `CellIndex` | Stores the index on the menu. Preserve the last real selection and keep MCM focus separate. |
| `OnCategoryListPressedItem` | int32 `CellIndex` | Enters a path that changes state before validating the index. Consume MCM confirmation before any stock press handling. |

The corresponding `OnOptionList` events have the same argument shapes.
`EndMainOptionsMenu.h` further identifies the object parameter as `UWidget*`.
The offline check establishes its object kind only. The setup parameter block is
16 bytes and the single-index block is 4 on these builds. Verify types, field
names, dimensions, and sizes at runtime, including return and output parameters.

## Proposed prototype

| Approach | Trade-off | Recommendation |
| --- | --- | --- |
| Framework row in the native category scroller | Preserves stock navigation and overflow. Requires control over every consumer of the extra index. | First choice if live checks pass. |
| Separate native button alongside the list | Keeps category count untouched. Requires explicit directional navigation, alignment, and focus restoration. | Prototype if any stock path bypasses the row handlers. |
| Insert a new stock enum value and edit the options map | Depends on internal category handling, persistence, and special cases that change across builds. | Reject for this project. |

### Live verification before adding a row

1. Start from an isolated, standalone profile with no UE4SS or other mods. Observe
   the in-game System → Settings flow without changing counts. Record the actual
   menu class, parent context, widget path and type, weak instance identity,
   bound delegates, count changes, focus, and callback order on the game thread.
   Compare with title Settings, Battle Settings, and Extra Options as controls.
2. Confirm that setup, selection, and press are routed through the expected
   delegates. Check mouse hover/click, keyboard, controller, Back, reopening,
   a pending stock edit, and switching input devices. Look for polling, shortcuts,
   direct native calls, and other listeners that read the selected index. A second
   listener cannot cancel an already-delivered press.
3. Identify when the stock list finishes rebuilding. Measure current item count,
   visible capacity, and scroll state independently. Verify that changing only the
   category list is possible without a coupled access in the option list. Verify
   focus capture and restoration. `EndListBox` and `EndVirtualScrollBox` expose
   different `SetSelectedIndex` signatures, so resolve by actual class and shape.
4. Proceed only after confirming the full route. For a stock count N, present
   one additional framework entry at position N with a stable internal key.
   Never append to the game's ID array or forward that position to native category
   logic. Let original rows retain their original handlers. Reset mod styling on
   reuse. Recompute from each fresh stock population to prevent duplicates.
5. Open MCM → sample mod → one toggle using native controls, help, and prompts.
   Keep drafts separate from stock Apply/Cancel. Back should unwind one page,
   then restore focus and scroll without committing or discarding a stock edit.
   On teardown, restore only state still owned by this instance and release weak
   references. Test with both Steam builds before calling the route supported.

If any prerequisite is missing, ambiguous, or already owned by an incompatible
handler, leave Settings untouched and log the failed capability. Keep unrelated
features available. Treat the separate button as a distinct design to validate.
Do not silently activate an untested fallback after an update.

## Reproducing the static checks

From the repository root with Python 3.10+ and local copies of the game, run

```powershell
python -B tools/probe_settings.py 'path-to-first\ff7rebirth_.exe' 'path-to-second\ff7rebirth_.exe'
python -B -m unittest discover -s tests -v
```

The [probe](../tools/probe_settings.py) reads PE sections, the counted category
enum, qualified delegate literals, and Unreal function metadata. It groups callbacks
by outer function and checks the six parameter layouts. Widget literals are hints.
It exits nonzero on an inconclusive structural check. An updated compiler or engine
could move the records or change their format. This is an offline diagnostic,
never a runtime dependency, version allowlist, or proof of a working menu.

The [synthetic tests](../tests/test_settings_probe.py) cover relocation, new and
duplicate IDs, unrelated menus, missing or ambiguous groups, changed types, missing
qualified names, and invalid input. See [the regression plan](Regression.md).

### Evidence and limits

- Steam 1.004 SHA-256 `76bd4d539878a8759433f1cd7c7b47d5e3abda0ef41572a664d2d606a9f09dc8`.
  REA PE identity record `ev_1569611b659013b729d47d88b201f4854eff902be9e58f12b54e4075e0a017e3`.
- Steam 1.005 build 23447986 SHA-256 `752807180c4ed919667ff0ec163046410187e873888dd75248e78aaa72e363dc`.
  REA PE identity record `ev_b78fd60df06d8153056232841af09e0d2fc6f0a7192d2eb2577b7a8cde09aa88`.
- The REA records establish file identity. The probe and separate targeted
  disassembly establish the metadata and code observations. To repeat the manual
  trace, follow the qualified UTF-16 delegate references into the shared initializer,
  match the widget lookup name globals to their ASCII initializers, and compare
  the count setter and delegate fields with the reflected list descriptors.
  Cross-check the native table against the class function links. Follow each
  category thunk through argument unpacking to its store or final menu call.
- For layout definitions see the local Unreal 4.26 `CoreUObject/Public/UObject/UObjectGlobals.h`
  (`FEnumParams`, `FFunctionParams`, `FPropertyParamsBaseWithOffset`, `FClassParams`),
  `Class.h`, and `CoreNative.h`. Epic's [native registration documentation](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/CoreUObject/FNativeFunctionRegistrar)
  describes the class/name/function relationship. Newer engine docs cannot establish
  Rebirth's binary layout.
- The local retroFITS `rebirth-ui` branch at `c52c742` provides related precedents in
  `third_party/RebirthUI/src/rui_resolve_names.cpp` and `rui_screen.cpp`.
  Reuse the independent cross-checks and cell cleanup strategy. Its equipment
  row assumptions do not establish Settings behavior.
