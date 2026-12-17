# Working on reFramework

reFramework is a standalone Windows x64 mod manager and native UI framework for
Final Fantasy VII Rebirth. It must work with no other mods installed.

## Where to start

- For an existing mod, use the [porting walkthrough](docs/Porting.md)
  and [author guide](AuthorGuide.md). Prefer a change in the mod when the
  existing SDK covers the behavior. Check the live result separately from
  package validation.
- For framework work, read [current status](docs/Roadmap.md) and the
  [build instructions](README.md#test-the-development-build). Use the
  current code and regression cases to check historical prototype notes.
- Keep the author kit, player binaries, and framework source distinct.
  Ship only the [standalone DLL](docs/DllOnly.md) with embedded notices.
  Keep the [optional updater](docs/Updates.md) in a separate ZIP.
  Verify contents of the actual player ZIP before describing a build as
  installable. Do not infer compatibility from discovery alone.

## Before editing

1. Read [the regression plan](docs/Regression.md) and identify the behaviors your change touches.
2. Inspect the current implementation, nearby tests, and working tree. Preserve unrelated edits.
3. Reproduce the bug or define the expected behavior. Run the relevant baseline tests first.
4. Keep the change focused. If a proposal conflicts with a project decision below,
   flag the conflict and keep the existing behavior unless the maintainer changes that decision.

## MVP development and testing

- Group related changes by user workflow. Define the batch's success criteria
  and the focused test before editing. Cover each behavior in automated tests.
- Run `TestBatch.cmd` from the project root once per code batch. It runs the
  Python suite and calls `Build.cmd` once for native tests and the prototype.
  Reuse that DLL for live checks. Rerun affected checks after fixes.
- For menu changes use one focused Steam 1.005 title Options session per batch.
  Check changed behavior, cancellation, persistence, and return to stock as
  applicable. Add field, startup, or restart checks when that path changes.
  Documentation-only work needs no game launch.
- Follow [the regression plan](docs/Regression.md#mvp-iteration) for broader
  milestone checks. Defer Steam 1.004 to finalization. Record unverified
  behavior separately and keep known failures open until retested.

## Project decisions

- **Standalone by default.** A clean build, launch, Settings, mod management, and native UI
  must work without UE4SS, Reunion, RebirthUI, retroFITS, or any other installed mod.
  Isolate UE4SS integration under `bridges/ue4ss/`. Its absence, failure, or removal
  must leave core features usable. Keep its SDK out of public headers.
- **Reunion independence is an MVP release requirement.** Keep the framework
  and supported legacy Blueprint workflows independent of Reunion Mod Loader
  (RML), UE4SS, FFVIIHook, and GameInstanceLoader. Test unmodified Party Mod
  Manager and Modded Command Menu with Party Fix on a clean profile. Include
  startup, field use, guest switching, persistence, shutdown, and coexistence
  with a separate RML installation. Check for embedded copies of RML as well
  as installed plugins. A mounted PAK, preview, or empty actor cannot close
  this gate. See [the acceptance checks](docs/Blueprints.md).
- **One owner per shared resource.** Coordinate native menu changes and archive mounts.
  Reuse RebirthUI features where useful, preserve attribution, and support coexistence
  during migration. Avoid installing two handlers for the same operation.
- **Shared layouts.** In a current matched pair reFramework measures Attributes,
  the roster, category rows, picker, and Changing Booth. Keep FITS content,
  comparisons, and outfit actions in retroFITS. Do not add a second layout
  callback or require either standalone build to load the other.
- **Archive ownership.** Preserve a single native mount per request and the
  original on-disk package. Keep mesh inspection, conversion, and generated
  assets in retroFITS. Never substitute a legacy original after a required
  handler fails. Test both standalone and paired startup when changing the
  [archive service](docs/Archives.md).
- **Survive game updates.** Resolve functions and fields by reflection, names, and validated
  runtime discovery. No hard-coded executable addresses, fixed RVAs, or unchecked layout
  assumptions. Validate before modifying game state. On missing or ambiguous matches,
  leave the affected game behavior intact, disable dependent features, and log the reason.
- **Native UI.** Preserve Options → Mods → Mod → Settings.
  Shared UI enhancements are always enabled on supported screens. Keep mod-specific
  behavior in the mod. Preserve stock navigation and input when extending a screen.
- **Predictable loading.** Resolve dependencies and ownership before native mounts.
  Distinguish initialization order, asset precedence, and menu order. Allow live changes
  only when supported. Otherwise request confirmation and stage them for restart.
  Legacy DLLs require tested adapters.
- **Stable SDK.** Use a versioned C ABI with C++ helpers and declarative JSON settings.
  Lua support is optional. Preserve existing clients, IDs, configs, and saves. When
  embedding the framework, select one highest compatible, validated implementation
  before installing shared hooks. Keep standalone distribution supported.

## Write for the next reader

- Use the Oxford comma in lists of three or more items throughout first-party
  English text, including menus, documentation, examples, and code comments.
  Preserve game text, third-party quotations, and machine-readable values.

- Use descriptive domain names and short functions with a single responsibility.
  Make ownership, lifetime, thread requirements, and error paths clear.
- Keep game-specific discovery and memory access behind narrow adapters. Separate
  policy and data transformations from game calls so they can be tested offline.
- Prefer direct control flow over clever abstractions. Name constants and explain
  non-obvious game constraints, their evidence, and how to recheck them.
- Follow nearby conventions. Keep examples in sync with public APIs. Avoid unrelated
  rewrites, generated dumps, game binaries, personal paths, and machine-specific test data.

## Before handing off

- Verify the batch checks above. For documentation-only changes run
  `python -B -m unittest discover -s tests -v` from the repository root.
  Python is a development tool only.
- Add a regression test for each fix and coverage for each new behavior. Show that
  the test catches the original problem when practical. Record game-only checks with
  reproducible steps. Preserve existing tests and their assertions.
- Never hide a failure by weakening expectations, skipping checks, removing a feature,
  or silently introducing a required dependency. Fix the cause or report the blocker.
- Review the diff. Report what changed, which checks passed, failed, or were skipped,
  and what still needs a real game run. Keep this file for durable instructions and
  the regression plan for observable behavior. Neither is a session diary.
