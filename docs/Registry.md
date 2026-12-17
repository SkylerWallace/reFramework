# Register a mod with reFramework

**Options → Mods → your mod**

Open Options from the title screen or via Main Menu → System in a loaded
save. Both routes share the same mod settings. See [Controls](#controls)
for input instructions and test coverage.

For entries in Materia & Equipment and shared UI helpers, see the
[native UI SDK](NativeUI.md). The MCM refreshes its category list when
you enable a compatible external directory in reFramework Settings.

New mods can use [reFramework.json](Declarative.md) for native settings,
INI or JSON bindings, and optional SDK notifications. This guide covers
existing schema 1 `settings.json` pages and the controls shared by both.
Schema 1 pages use [shared player settings](Profiles.md). The mod is
responsible for applying changes. Archive loading is unchanged.

## Install and try

Use an isolated Steam installation with copied saves. With the game
closed, install the matching standalone DLL and reFrameworkHost.exe
beside `ff7rebirth_.exe` in `End\Binaries\Win64`. Keep existing proxies
intact. Install only the example folders you want. [reFramework Settings](ExternalLibrary.md)
stays first even with no packages.

Each mod gets a direct child folder. Inside the project, the same files live
under `examples`. Keep your ID stable across releases. Install or remove
manifests with the game closed. Preserve player-owned values during updates.

```text
reFramework/
  Mods/
    AtlasCamera/
      settings.json
      banner.png
      values.json     (optional legacy seed)
    EchoMusic/
      settings.json
```

## Write your first page

Save this as `reFramework\Mods\MyWardrobe\settings.json`. The name and
description appear in the native header. The name also labels the row.
Version, author, icon, and banner are optional.

```json
{
  "schema": 1,
  "id": "yourname.wardrobe",
  "name": "My Wardrobe",
  "version": "1.0.0",
  "author": "Your Name",
  "description": "Choose when outfit tips appear.",
  "icon": "outfits",
  "settings": [
    {
      "id": "hints",
      "type": "toggle",
      "label": "Outfit Tips",
      "help": "Show tips when choosing an outfit.",
      "default": true
    }
  ]
}
```

* Use 1–64 ASCII letters, digits, dots, underscores, or hyphens for the mod ID.
  A leading dot is invalid. Mod IDs are compared without ASCII case.
  The registry skips every valid definition of a duplicated ID. An invalid
  manifest or incompatible save affects only that mod. Look for its folder
  name in the process log under `%TEMP%\reFramework-Settings-<pid>.log`.
* Keep name, version, author, and description within 28, 24, 40, and 128 UTF-16
  units. Supply the version without a leading v. Text must be nonempty and
  single-line. Avoid control characters, a leading dollar sign, and `<`.
* Settings appear in array order. Use 1–128 rows per mod within the 64 KiB limit. Each needs a unique
  case-sensitive ID (40 units), label (32), help (128), type, and default.
  Use short text for readability. Check long strings in the actual menu.
* A `toggle` takes a boolean. A `slider` takes integer `min`, `max`,
  positive `step`, and a numeric default on the grid. Use up to ten equal
  intervals with integer inputs between −100000 and 100000. A `dropdown`
  takes 2–128 unique strings in `choices` (24 units each) and a
  matching string default. See [Sample Mod](SampleMod.md) for all three.
* Each JSON file can use up to 64 KiB. On confirmation, the framework writes
  all current values to a temporary file and replaces the player’s
  `values.json`. Automatic preferences are shared by mod ID by default. An absent value uses the
  manifest default. Store the actual value, such as `70` or `"Acoustic"`,
  independently of its position in the menu. If a known value changes on
  disk during editing, the save fails. Close the game and back up the file
  before resetting or migrating it.
* Mods sort alphabetically, with ID as the tiebreaker. The native list shows up to 14
  rows. With more mods it scrolls continuously and shows Rebirth's own
  scrollbar on the left. This order is for display.

## Controls

| Device | Move through lists and choices | Change an open slider | Open or save | Cancel or go back |
| --- | --- | --- | --- | --- |
| Keyboard | Up/down | A/D | Enter | Esc |
| Mouse | Wheel | Wheel up increases, down decreases | Left-click | Right-click |
| Controller | D-pad or left stick up/down | D-pad or left stick left/right | Confirm | Back |

The mouse acts on the highlighted item. Use the wheel to select it first.
Mouse input follows the game's focus model and does not support dragging
a gauge. Back cancels an open draft before leaving the page. A saved change
applies to this installation. The stock game reset action
is blocked inside MCM.

### Restore defaults

Highlight a setting with its editor closed. Follow the lower-right glyphs.

| Action | Keyboard | Xbox | PlayStation |
| --- | --- | --- | --- |
| Reset highlighted setting | R | Y | Triangle |
| Reset All for this mod | G | X | Square |

Reset restores one value directly. Middle-click also resets the highlighted
setting. Reset All asks for confirmation. Restart-only changes still ask
before saving. Neither reset changes package activation, priority, or variant.
See [Mod management](Management.md) for loading and restart behavior.

No manifest changes are required. Both actions use the existing `default`
properties. One file replacement preserves unknown keys. If saved settings
or the field definitions change while the menu is open, reFramework refuses
the stale save. Reopen Options to load the current state.

### Restore action checks

Steam 1.005, title Options, DLL SHA-256
`69f82cfffa1aab41e91854456f152eb902e659fe1f07d5efc5046091615b397c`

Before the dedicated buttons were added, the keyboard shortcut opened the native menu on Effect Intensity. Restoring
that row changed 6 to 5 and preserved Off and Emerald. Middle-click opened
the same popup. The wheel and left click reached the second prompt with
Cancel selected. Cancelling kept all three values. After editing 5 back
to 6, confirming the full reset saved On, 5, and Azure. Reopening Options
reloaded those values. Camera remained accessible and the four sibling
mods' settings files were unchanged. Controller routing was tested offline.

### Input checks before restore actions

Steam 1.005 DLL SHA-256
`066f18bad6618e8228caaf0b9dec67063a33ee14abb2e4f3871a89d4fd524b46`

* Passed in title Options with keyboard and mouse. The wheel navigated the MCM list and the 36-setting Aether HUD page,
  including a wrap to row 36. Changing a slider from 70 to 60, reopening
  it, and saving 70 worked. Right-click cancelled toggle, dropdown, and
  slider previews. Back restored stock navigation and Camera opened.
* Native tests cover D-pad, left-stick, held Confirm, Back, wheel bounds,
  and opening the eight-category System menu twice. The game polled the
  simulated XInput packets without navigating stock menus. A controller
  still needs live verification. No controller emulator ships with the DLL.
* The System route uses the `MenuRenderingWorld` owner observed in an
  earlier in-game trace. Opening MCM there with this DLL remains a live
  check. Repeat on Steam 1.004 at finalization. Epic is untested.

## Scrolling within a mod

Use the existing schema and list settings in display order. The panel shows
up to 12 rows between the header and the help strip. Longer lists use
Rebirth's built-in scrollbar on the **right**. The mod selector keeps its
own scrollbar on the **left**. No extra manifest keys are needed.

Open **Aether HUD** for a 36-setting example. The 12 groups each have a
toggle, opacity slider, and color dropdown. The example saves preferences
only. It does not change the game HUD. Press Up on the first row to reach
the last. A tall dropdown near the bottom opens higher to keep every
choice visible. Save or cancel to return to the same setting. Back returns
to the selected mod. Opening a settings page starts at its first row.

### Repeat the long settings test

1. In an isolated profile install only the five schema 1 examples and start Aether HUD
   with no saved values. Open title Options, MCM, and Aether HUD. Wrap up
   from Show Compass to Subtitles Color. Confirm the right scrollbar.
2. Cancel Azure, then save Emerald. Move up to Subtitles Opacity, cancel
   60, and save 80. Move up to Show Subtitles, cancel Off, then save Off.
3. Back out, open Atlas Camera, and check its two rows and banner. Return
   to Aether HUD, move down 13 times, and cancel a decrease on Action Bar
   Opacity. Back out twice. Open stock Camera's first slider, cancel, and exit.
4. With the game closed add 15 copies of Echo Music with unique IDs and
   names AA Test 01 through AA Test 15. Restart and open the MCM. Press Up
   five times to select Aether HUD in position 16 of 20. Enter, wrap up,
   open the last dropdown, cancel, and back out to the same mod. Exit.
5. Verify the final three values and all other defaults. From the project
   root compare the two logs with the command below.

```powershell
python -B tools/check_fields.py edit.log restart.log
```

## Icons and optional artwork

Select a [native sprite with the visual catalog](NativeIcons.md) using a case-sensitive
`native:` key (up to 64 units), or use one lowercase category key below
(up to 32 units). Related categories share
the game's own artwork. With no key, the menu retains any detected icon
or shows a white hexagon. An unknown key falls back to the stock gear.
The adapter reads the available image count from the current cell and
checks the gear anchor. The author kit includes [the offline catalog](IconBrowser.html).
The player build uses the installed game’s sprites.

| Native symbol | Manifest keys |
| --- | --- |
| Sliders | `gameplay`, `balance`, `combat`, `difficulty`, `cheats`, `progression`, `materia`, `magic`, `abilities`, `summons` |
| Outgoing arrow | `travel`, `exploration`, `map`, `world`, `mounts`, `vehicles` |
| Checkmark | `fixes`, `patch`, `qol`, `accessibility` |
| List | `ui`, `hud`, `menus`, `inventory`, `quests` |
| Gears | `system`, `tools`, `framework`, `utility`, `performance`, `misc` |
| Movie camera | `camera`, `photo`, `cutscenes`, `animation`, `video` |
| Waveform | `audio`, `music`, `sound` |
| Speech | `voice`, `dialogue`, `localization`, `subtitles`, `language` |
| Gamepad | `input`, `controller`, `controls`, `minigames` |
| Mouse | `keyboard`, `mouse` |
| Download | `save`, `saves` |
| Swap arrows | `appearance`, `outfits`, `costumes`, `clothing`, `skins`, `characters`, `party`, `models`, `hair`, `cosmetics`, `equipment`, `weapons`, `accessories`, `swaps` |
| Diamond | `items`, `crafting`, `economy`, `shops` |
| Landscape | `graphics`, `textures`, `lighting`, `visuals`, `effects`, `reshade`, `environment` |

For [additional controls and focus previews](Declarative.md#setting-controls)
use a reFramework.json manifest. For a picture set `"banner": true` and
place a 512 × 160, 1024 × 320, or square 64–512 pixel PNG
beside the manifest as `banner.png`. Use 8-bit RGB or RGBA up to 512 KiB.
Atlas Camera includes an original example. No path or URL is accepted.
A missing or rejected image leaves the text header usable. If the required
native header widgets are unavailable, the mod name stays on the settings
tab. The header uses native text and image widgets removed on Back.

## Repeat the four-mod regression test

Use the same interactive DLL on both builds. Install Atlas Camera, Echo Music,
Sample Mod, and Wardrobe only. Leave Aether HUD out of this baseline.
Start Atlas Camera, Echo Music, and Wardrobe at default values. The legacy
Sample Mod can have any valid existing values.

1. Open title Options and MCM. Check camera, waveform, gears, and swap
   arrows in order. Inspect the name, version, author, description, and
   picture on Atlas Camera. Cancel Off, then save Off. Save opacity at 70.
2. Back out and open Echo Music. The picture should be gone. Save Acoustic.
3. Visit Sample Mod without editing. In Wardrobe cancel Off and set the
   preset to Beach. Hints must remain On despite sharing an ID with Atlas.
4. Check focus after every Back. Leave MCM, open stock Camera, and open
   the first slider. Cancel it, return to the title, and exit.
5. Restart, reopen all four pages in the same order without editing,
   then return to the title and exit. Compare the sibling value files.
   In the project, run the following against the two process logs.

```powershell
python -B tools/check_registry.py edit.log restart.log
```

## December 14, 2026 test record

### Long settings pages

Interactive DLL SHA-256
`b418e5ca61cedc7e74a368b731e59dd3cac38f38f33d2dbec52258c127fcd0f9`

The same standalone DLL ran on Steam 1.004 and 1.005 using keyboard
input through title Options. Each build displayed 12 rows of Aether HUD's
36 settings with the scrollbar on the right. Both templates reported
the native right-side position. The separate mod picker uses the left side.

Both builds saved Off, 80, and Emerald on the last three settings, left the
other 33 unchanged, and restored stock Camera. Restarting with 20 mods
retained the values and Back returned to Aether HUD in position 16.
The native tests also cover the 128-row limit and rejection at 129.
The live runs used 36 rows. The 64 KiB JSON limit applies independently.

### Original four-mod test

Four-mod baseline DLL SHA-256
`f0de6f1ebb0e5f3024bb0e0b4d5180a602731e2a2677dc0b14917a1325ac6143`

| Isolated title Options, keyboard | Steam 1.004 | Steam 1.005 |
| --- | --- | --- |
| Images in native category set | 18 | 19 |
| Four registry entries and correct icons | Pass | Pass |
| Page header, optional banner, and Back focus | Pass | Pass |
| Toggle, gauge, and dropdown with independent saves | Pass | Pass |
| Camera slider after leaving MCM | Pass | Pass |
| New process, all four pages reopened | Pass | Pass |
| Monitored live profile files changed | 0 of 52 | 0 of 52 |

An early check required exactly 19 native images. That left 1.004 showing
gears. The tested DLL checks the individual slot against the live count.
Recheck the actual symbols after a game update since an asset can change
without its index changing.

The two builds produced the same 73 MCM edit events and 50 restart events
after removing process and time prefixes and normalizing the image count.
All four sample values files were checked. Atlas saved Off and 70, Echo
saved Acoustic, the legacy Sample retained Off, 6, and Emerald, and Wardrobe
saved On and Beach.

These earlier results cover title Options with keyboard input on the
two Steam executables tested. See the lower-right glyphs for resets and the lower-left help for editor input.

## Native scrolling

Mod-list baseline DLL SHA-256
`2ba34ea417a6e5f8f4521004b06990199ebf2579f4f33fba996a8c7e8c712d00`

The reusable `ui::ScrollRegion` adapter changes the desired number of rows,
scrollbar side, and vertical culling of an existing `EndVirtualScrollBox`.
The game handles selection, animation, input, and scrollbar drawing.
The mod list shows 14 rows and the settings panel shows 12. Short
lists retain stock geometry. Back restores the template's original
settings and resets the offset. Other screens need separate validation
of the list, row spacing, selection callbacks, and available height.

To repeat the long-list test, start with the four-mod baseline and add 21 copies of Echo Music with unique
IDs and names Visual Test 01 through Visual Test 21. Open the MCM from
title Options. Press Up to wrap to Wardrobe, open it, and back out. Move
Down to Atlas Camera, open it, check the banner, and back out. Move down
15 times, open the selected mod, back out twice, and check Camera.

Both isolated Steam 1.004 and 1.005 runs showed the native scrollbar to
the left of the icons. The list contained 25 mods and 14 visible rows.
Both builds reported a maximum scroll offset of 605 design units, reached
offset 605 at Wardrobe, and returned to 0 at Atlas Camera. Moving down
through the viewport reached Visual Test 13 at offset 112. Back restored
each selection and the stock Options layout. The stock Camera slider
opened on both builds. All 52 monitored live profile files were unchanged.
