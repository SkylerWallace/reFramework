# reFramework · Native Options prototype

**Title screen → Options → Mods**

This historical first prototype predates mod registration. For the current build see [Management](Management.md).

The last category opens a native page with one focusable message, **No mod
settings available**. Back or Confirm returns to Options and highlights MCM.
The page uses the game's list, heading, gear, highlight, and help area. It has
no configurable mods yet. The labels supplied by reFramework are in English.

## Try it in an isolated game copy

1. Close the game. Use a disposable Steam test copy and a separate `-UserDir`
   profile. Keep the normal installation and saves separate.
2. Extract the package and place only its `D3DCompiler_43.dll` beside
   `End\Binaries\Win64\ff7rebirth_.exe`. Never replace another mod's DLL or
   a Windows system file. The proxy forwards only the compiler entry point
   these two executables import. The proxy loads the real compiler from Windows System32.
3. Open **Options** directly from the title screen. From Gameplay, press Up
   to wrap to MCM. Check the gear, full label, and **Configure your installed
   mods.** Press Enter. Check the page heading and **Return to Options.**
4. Press Esc once. Check that the original heading, all stock entries, and
   exactly one highlighted MCM entry return. Press Down twice, then Enter
   to open Camera. Press Enter on its first slider. Cancel without changing
   it, back out of Camera and return to the title screen.
5. Reopen Options. Open MCM again and press Enter on the message. Check the
   restored selection, then quit. To uninstall, remove only the prototype DLL
   you placed in the isolated copy after the game closes. Never hot-unload it.

The runtime requires no UE4SS, RebirthUI, retroFITS, controller adapter, or
extra loader. This is a development build for the **title screen only**.
The in-game System route stays observational. The field pause shortcut is
unresolved. Its experimental input DLL is excluded from the package.

## Verification on 14 December 2026

One Windows x64 DLL was tested on stock Steam game assets, using keyboard
navigation and separate profiles. The tested SHA-256 is
`6be4e5e01a2b62b085f12b6b30687bd26c17351d4aa5fff1563dd977e50c637a`.

| Observed result | Steam 1.004 | Steam 1.005 |
| --- | --- | --- |
| Original count → extended count | 7 → 8 | 7 → 8 |
| Empty page, then Back to MCM | Passed | Passed |
| Camera controls and first slider press | 15, passed | 15, passed |
| Second opening and Confirm to return | Passed | Passed |
| Callback count and completed MCM visits | 135, 2 | 135, 2 |
| Changes to 52 monitored live profile files | 0 | 0 |

All 175 lines matched after removing timing, process and thread IDs,
instance indices, and generated object suffixes. Visual checks covered
the page text, the gear, the focus highlight, and the help area. The
bottom-right control guide was blank on the framework rows in keyboard
testing. The prototype clears the button guide to avoid carrying over
another category's text. The stock controls remain available.

Mouse and physical controller navigation, device switching, pending edits,
localization, other mods, Epic, and future patches still need separate tests.
The prototype assumes a stable native category set for the lifetime of one
title menu. It does not coordinate other mods editing the same list.

## Build and regression checks

Run `Build.cmd` from the project root with Visual Studio x64 C++ tools and a
Windows SDK. It runs the native tests, builds the observer as before, and
writes the interactive DLL separately to `build\Prototype\D3DCompiler_43.dll`.
The diagnostic DLL in the parent folder only observes callbacks. Run these
development checks from the project root.

```powershell
python -B -m unittest discover -s tests -v
.\build\InspectBuild.exe "path-to-game\End\Binaries\Win64\ff7rebirth_.exe"
python -B tools/check_mcm.py "path-to-completed-prototype.log"
```

The game writes `%TEMP%\reFramework-Settings-<pid>.log`. The checker expects
the title steps above, including Camera at index one with 15 controls on
these builds. It checks decoded frames, matched returns, page transitions,
requested focus, a stock slider press, and clean shutdown. Check the actual
selection and help visually as well. Logs contain no raw input or save data.

## Implementation notes

- The original registration and frame checks still apply. The title
  instance's outer name, menu type, category, and option delegates, widgets,
  and method signatures must agree. Setup is repeated during scrolling and
  reuse. Append after the first stock selection, using the observed count.
- The menu coordinator handles its own setup, selection, and press locally.
  It copies the gear index from the native first category. Reusing the
  entire native Gameplay setup brought its help text along with it. The
  framework now assigns its own label and help. The game owns stock rows.
- Opening changes the left list view while keeping the underlying native
  category data and right-hand settings intact. Publish the view before
  changing the count because the scroller can call back synchronously.
  Back restores the captured heading and last list slot.
- The key adapter locates a named sibling handler, checks the corresponding
  native Options implementations, and validates the mapped Back comparison.
  The slot differs between these builds. No executable address or fixed
  virtual slot selects a handler. Unsupported shapes can disable the row.
  Compatible engine layouts are still required.
- The first build uses the existing early registration bootstrap and writes a
  diagnostic log. Review startup cost, additional listeners, and lifetime
  handling before widening the scope.

The native discovery library is rebirth_addr 2.0.0 by CaitGPT (MIT). The
RebirthUI project's native widget and key handling work by CaitGPT informed
this implementation. The prototype ships no game assets.
