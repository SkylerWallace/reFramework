# Batch 5.7 · Steam compatibility

December 16, 2026. Windows x64. Tested the matched pair from the
[1.0.0-dev.56 standalone ZIP](Regression.md#batch-56-offline-rehearsal).
The package was built before documentation updates in `d74dfec`.
The same player binaries ran on both builds.

| File | SHA-256 |
| --- | --- |
| Framework DLL | `a1481215ddb8806fdcd4669a82422ff0a45f8b50c85fbdc5275f12b0d9c3890f` |
| Companion | `0b93875597c0d71ecb087dc94a0eb35e54b4f3157554f65e073a7bcf3ef87152` |
| Steam 1.004 game | `76bd4d539878a8759433f1cd7c7b47d5e3abda0ef41572a664d2d606a9f09dc8` |
| Steam 1.005 game | `752807180c4ed919667ff0ec163046410187e873888dd75248e78aaa72e363dc` |

## Procedure and results

Use separate portable test trees, copied saves, and a dedicated external
library outside each installation. Start a fresh process with the game
visible, bring it to the foreground, and acknowledge the title prompt if
needed. Compare archive names, origins, outcomes, and counts against the
[previous full loadout](Steam1005Validation.md). Count title readiness
separately from a healthy checkpoint.

| Scenario | Steam 1.004 | Steam 1.005 |
| --- | --- | --- |
| Full set including StoryStepsCore and the managed retroFITS client, including the restored runs | 3/3 titles, retroFITS declined startup | 2/2 titles, retroFITS started |
| Same set with only the managed client removed | 1/1 title, checkpoint withheld | Not run |
| Clean control with StoryStepsCore set aside and only supported clients enabled | 1/1 title, saved checkpoint | 1/1 title, saved checkpoint |
| Resume copied save with full set | Field command input initialized | Costa del Sol loaded, field command input initialized |

All eight visible sessions detached cleanly in the traces. Both Blueprint
clients registered once per session. All 23 expected archives mounted once,
including 14 external packages. Where present, the original StoryStepsCore
trio produced exactly one rejected archive due to an invalid Zlib container
header. Both restored runs cleared the startup marker, withheld a new
checkpoint, and retained the previous checkpoint byte for byte. No crash
reports appeared in the isolated profiles. All 6,956 monitored source,
installation, configuration, and save files matched after cleanup.

A separate initial 1.005 setup attempt ran hidden with the library inside
the game tree. The framework saw generated deployment names. No game
window was available for input and no title callback arrived before the
test process was stopped. Its marker was set aside in the disposable
profile. This attempt is excluded from the visible-session counts.
Windows also reported “failed to activate captured window” on the first
visible 1.004 run. The next process accepted input.

## Menu checks and limits

- **1.004** opened Mods, reFramework Settings, Load Order, and Compatibility.
  Later dismissed the restart prompt and returned to Options. Back restored
  the title menu. The managed retroFITS client used in this run required 1.005.
  The [updated client passed on both versions](Regression.md#native-packages-in-endmods).
  Its entry remained pending after restart. The trace identified the
  inactive client as one reason for withholding a checkpoint. The blocked
  archive independently caused an incomplete startup. Keep these two
  conditions separate when diagnosing reports.
- **1.005** opened Mods and the profile page. Moving GuardianBlade from
  first to second within Archives and undoing returned focus to its
  original position. The list wrapped to row 36 and the retroFITS editor
  opened three levels deep. No edits were applied.
- **Follow-up**. Fast mouse clicks sometimes activated the previously
  selected item. The title click on Options opened the Continue prompt
  and a click aimed at retroFITS opened ZCaitPIB. Recheck with a physical
  mouse after hover settles to distinguish game behavior from automated
  pointer timing.

## Batch 5.8 with a tester

1. On both builds check physical mouse selection, controller glyphs,
   navigation, and Back through title and field Options. Check the live
   shortcut, reset, cancellation, and persistence.
2. Exercise PMM reopen, guest switching, movement, and combat. Check
   equipment scrolling and Set Materia. Use the supported managed pair
   for the 1.005 outfit, linked Materia, passive, and progression checks.
3. Exercise real Vortex changes, recovery choices, and restart. Verify
   original Reunion separately. Keep incompatible providers apart.
   See the [remaining release criteria](Steam1005Validation.md#remaining-checks).

### Steam 1.005 controller results

The isolated full loadout included the Setting Controls sample. Three
launches each recorded 23 successful archive mounts and one rejection
of StoryStepsCore for an invalid Zlib header. The original saves and
mod files matched the preflight hashes after the companion restart.

- **5.8.1** Favorites, the Enabled filter, clearing filters, Load Order
  undo, conditional Zoom visibility, thumbstick adjustment, and single
  reset worked. The tester reported Reset All worked. The trace confirmed
  cancellation but did not independently confirm the positive Reset All
  path. D-pad left and right failed on Zoom. The Steam floating keyboard
  did not open. The fallback picker appeared. A screenshot showed
  overlapping button guides around the reset dialog. Disconnecting the
  Keychron stopped unsolicited switches to keyboard prompts in this run.
- **5.8.2** Field Options showed a readable header. Holding Menu opened
  live settings. Show Grid persisted through restart, and Back returned
  control to the player. The field list lacked the divider below View
  Settings.
- **5.8.3** LB + X opened and reopened Party Mod Manager with Rebirth
  focused. Enabling Member Control exposed Missing Party and allowed
  guest selection. Seven characters fit above Attributes. The Party
  Members preset list scrolled cleanly and Set Materia retained its
  position and both Attributes columns. Actual roster overflow and guest
  combat remain unverified in this pass.
- **5.8.4** After party changes and a booth visit, field B/X/Y stopped
  working while movement and pause-menu controls still worked. Reloading
  the original save stalled. A fresh process loaded the unchanged save.
  A direct booth visit and same-session reload preserved Cloud's helmet.
  The Outfit Editor accepted Fire Lv. 1 linked to Magnify Lv. 2, Regen,
  Common rarity, and a Rank 2 cap. After restarting, retroFITS loaded six
  overrides and reported one pair and one upgrade at 1,000 AP.
  The tester reported success on the post-restart check. Regen onset,
  multi-target Fire, and an earned rank increase were not individually
  confirmed.

Restart Game Now returned to Mods three times without requesting a
close. Focusing Rebirth before confirming allowed the companion to
restart it. Retest controller confirmation without focus. To isolate
the intermittent field failure, compare a direct booth visit, a party
change alone, and the combined route on fresh copies of the same save.
Check interaction and reload without saving over the baseline.

### Steam 1.005 controller follow-up (5.8.5)

The isolated full loadout mounted 23 archives, rejected StoryStepsCore's
invalid Zlib header, and started two verified Blueprint clients. The title
browser showed 34 rows. The separate compatibility host and loader entries
were gone. The single retroFITS row retained its star and exposed Enabled
above a divider and the Outfit Editor.

The 210-choice Materia dropdown used the native scrollbar with a six-row
window. The tester confirmed D-pad jumps and accepted the final UI after
the Zoom and button-guide retest. The physical keyboard and Steam keyboard
are the remaining text input paths. Steam overlay availability and an
unfocused controller restart still need live verification. The earlier
field interaction and reload issue remains open.

### Steam 1.005 keyboard follow-up

On the full Windows loadout, Steam reported the overlay enabled but declined
floating text input. In Setting Controls → Subject, one F2 press opened the
Steam Input desktop keyboard after one automatic retry. While it was visible,
Down did not change selection. Keyboard input narrowed nine choices to five
and then one for “ti”. After dismissal, navigation resumed and clearing the
search restored all nine choices. The keyboard action was in the footer.

The controller tests simulated button and stick isolation and a held B on
dismissal. The right-stick shortcut, typing on the virtual keys with a
physical controller, Big Picture, Steam Deck, and the live field route still
need hands-on verification.

## Release follow-up

Before publishing, distinguish an unsupported managed client from a
change that can take effect after a restart. Keep the saved choice and
startup diagnostics. Reproduce the two pointer selection cases with
a physical mouse before changing input handling.

This pass did not certify every mod, standalone retroFITS on 1.004,
controller behavior, in-battle effects, chapter jumps, or a final release ZIP.
