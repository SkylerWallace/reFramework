# reFramework · Sample Mod

**Options → Mods → Sample Mod**

Open Options from the title screen or Main Menu → System. See the
[controls and current test coverage](Registry.md#controls).

This optional example exercises three of Rebirth's native Options controls.
It edits its own settings. It adds no gameplay effects or external loader.
The example ships as a UTF-8 JSON file. Mod authors can edit the example
without building a DLL. The [manifest registry](Registry.md)
also discovers other mods and supports page metadata, icons, and artwork.

## Installation

Use a closed, isolated Steam test installation with a disposable `-UserDir`.
Keep the profile and the installation separate from your normal game.
Check for a conflicting proxy before copying anything. Never overwrite
another mod's files or put this DLL in a Windows system directory.

Copy these items from the ZIP into `End\Binaries\Win64` beside
`ff7rebirth_.exe`, preserving the directory structure.

- `D3DCompiler_43.dll`
- `reFramework\Mods\SampleMod\settings.json`

The DLL forwards the one compiler function imported by the tested games.
It uses the Windows JSON runtime and rebirth_addr (MIT, CaitGPT). No UE4SS,
RebirthUI, retroFITS, Python, or controller emulator is required to play.
The DLL by itself retains the empty MCM. Close the game before adding or
removing the manifest. To uninstall, close the game and remove the files
you installed. Keep [player settings](Profiles.md) to retain edits.

## Controls and data

Press **Enter** to open a row. **Enter** confirms that one change and
**Esc** cancels the draft. Outside an edit, Esc goes up one level.

| Setting | Widget | Keys | Initial value |
| --- | --- | --- | --- |
| Show Hints | Native Off/On selector | Up and Down | On |
| Effect Intensity | Segmented gauge, 0–10 | A and D | 5 |
| Color Theme | Native dropdown | Up and Down | Azure |

The horizontal arrows did not reach the slider on the test keyboard profile.
To reset a value, highlight its row without opening it. Press **R** on the
keyboard, **Y / Triangle** on a controller, or click the **middle mouse button**.
This resets just that row. Press **G** or **X / Square** for **Reset All**.
Confirming restores On, 5, and Azure for Sample Mod only. The bottom-right
guide uses the game's glyphs. Both actions use the existing JSON defaults.

In the project, start with `examples/SampleMod/settings.json`. For the baseline test keep
`schema` at 1 and `id` at `sample`. Pick a new ID for your own mod. Each setting needs a unique `id`, a
`type`, a short `label`, a `help` sentence, and a typed `default`.
The page order follows the array order. The supported types are

- `toggle` accepts a JSON boolean.
- `slider` requires integer `min`, `max`, and positive `step`. The step must
  divide the range exactly. The gauge supports up to ten intervals.
- `dropdown` requires 2–128 unique strings in `choices`. Supply a listed
  string as the default. The stored name survives reordering the choices.

A manifest supports 1–128 rows within the 64 KiB file limit. Test longer text and larger layouts
visually before distributing a customization. The example has three rows.
A confirmed edit writes `Settings/mod-sample/values.json` under the
[active data root](Profiles.md). Different saves share the file.
After the test it should contain the equivalent of

```json
{"hints":false,"intensity":6,"theme":"Emerald"}
```

The framework checks for incompatible values and writes through a temporary
file. Malformed input disables the sample and leaves the files intact.
If the directory is read-only or the values changed externally, the page
reports a save failure. Back up and move the values file while the game is
closed to return to defaults.

## Reproduce the two-process test

Install only Sample Mod for this test. Start with no saved sample values in a disposable installation.

1. Open title Options. From Gameplay, press Up and Enter to enter MCM.
   Confirm Sample Mod. Inspect the three labels and their defaults.
2. Open Show Hints, choose Off, and cancel. Reopen and verify On.
   Choose Off again and confirm.
3. Open Effect Intensity and press D. Cancel. Reopen at 5, then press
   A, D, D. Check the number and gauge at 6 and confirm.
4. Open Color Theme, choose Emerald, and cancel. Reopen at Azure,
   choose Emerald again and confirm.
5. Back out twice. From MCM, press Down twice, enter Camera, and open
   its first slider. Cancel without changing it. Exit the game.
6. Start a new process. Return through Options to the sample. Verify Off,
   6, and Emerald. Back out to the title and exit.

Build with `Build.cmd` using Visual Studio x64 C++ tools and a Windows SDK
with C++/WinRT. The interactive DLL is under `build\Prototype`. Keep the
separate observer in the parent folder out of this test. Use the two
`%TEMP%\reFramework-Settings-<pid>.log` files in chronological order.

```powershell
python -B -m unittest discover -s tests -v
python -B tools/check_sample.py edit.log restart.log
```

## Original single-mod build verified on December 14, 2026

Both Steam versions ran the same Windows x64 DLL in isolated installations.
The SHA-256 of the tested DLL is
`df71cb57daceae8a2f71993767d0fc5b287ea4a752607fd9e41da5189dfb5f0b`.

| Title-screen keyboard check | Steam 1.004 | Steam 1.005 |
| --- | --- | --- |
| Native callback and key discovery | Passed | Passed |
| Cancel and confirm Off, 6, and Emerald | Passed | Passed |
| Camera's first slider after the sample | Passed | Passed |
| Restore all three values after process restart | Passed | Passed |
| No sample installed, two empty MCM visits, and Camera | Passed | Passed |
| Edit run / restart run callback counts | 159 / 84 | 161 / 86 |
| Live save and configuration files changed out of 52 monitored | 0 | 0 |

All MCM transitions matched after normalizing the log prefixes. In each
1.005 process the stock choice list set up index 7 twice more during
initialization. That accounts for the difference in callback totals.
The sample uses its own choice count. Neither the stock category count nor
the size of a stock choice list sets a limit on the example's settings.

The native menu adapter reuses SettingList, SelectList, and Gauge. Setup
is routed by the active screen and validated delegates. The game binds
the gauge lazily, so the adapter also refreshes its named child widgets.
The menu uses the panels' color alpha to show and hide them. Altering
Widget visibility instead interfered with Camera in an early build.
Keep the stock Camera check when changing this code.

These earlier results cover title-screen keyboard input. Per-save configs,
changes to pending game edits, localization, Epic, and future
builds require separate tests. Native layout spacing follows the tested templates.
