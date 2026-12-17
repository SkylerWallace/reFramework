# retroFITS installation

Close Rebirth and back up your existing loader and retroFITS.ini.
Use one of these modes with the same DLL.

* **Managed on Steam 1.004 and 1.005**. Use the current reFramework
  1.1.0 download with embedded notices or a newer version. Extract the
  retroFITS ZIP at the game root. Its only file is
  `End/Mods/retroFITS/D3DCompiler_43.dll`. The DLL embeds its manifest.
  A separate `reFramework.json` takes precedence if present.
  Move the old `End/Binaries/Win64/reFramework/Mods/retroFITS` folder
  outside the game first, or uninstall the old package through Vortex.
  Keep the framework proxy beside the executable. Launch the game.
  In Default, **retroFITS** starts before outfit packs on first
  launch and after updates. Replace the nested package with the game
  closed. A saved Off stays off. Remove packs requiring conversion before
  disabling the loader. Open **retroFITS** for settings and Enabled.
  The same entry stays available when the DLL is off. Older builds
  showed a separate **retroFITS Loader** row.
* **Standalone**. Extract just the nested DLL beside ff7rebirth_.exe.
  Never overwrite another proxy or activate both copies.

To switch modes, exit the game and remove the previous installation.
Keep the INI and outfit packs. Managed activation and load order belong
to reFramework. The client owns its settings, outfit effects, and cache actions.

## Managed settings

* Open Options → Mods → retroFITS. **Outfit Sort** defaults to Rarity and
  **Favorites First** defaults to On. Changes apply when the outfit list
  is next built. Switching off Favorites First preserves your stars.
  The FITS sort shortcut shares the same setting. Reopen Options if a
  change outside the page makes it stale. Reset All restores the five
  preferences and leaves cache actions alone.
* **Loveless Outfits Override** keeps selected outfits for the play. It
  starts off. **Force In-Game Portraits** replaces Dresscode artwork with
  screenshots for supported outfits after a game restart.
* **Unlock All Modded Outfits** skips chest, shop, and quest requirements
  immediately for all saves. It defaults to Off. Turning it off restores
  normal requirements without changing purchases. Vanilla outfits, weapons,
  and story restrictions are unchanged.
* **Clear In-Game Screenshot Cache** removes old generated files on the
  next launch. Title Options also offers **Recapture Now**. The System
  menu offers only **On Restart**.
* **Override Cache Location** switches at the next launch. Choose a local
  folder or return to the game folder. Move files to reuse them, or leave
  them where they are. A conflicting file prevents a move. **Keep Current**
  cancels a pending switch.
* **Open Cache Folder** opens either active cache in File Explorer. Use
  Properties for the size. There is no automatic size scan.
* In Materia & Equipment select a character and choose FITS below
  Accessories. Other installed equipment pages follow FITS. reFramework
  uses the space above the two-column Attributes panel for complete rows.
  A white scrollbar appears on the left only when the list overflows.
  In FITS Info use **I** to scroll up and **K** to scroll down, or use
  the right stick. The native prompt follows the input device. The
  Changing Booth retains Page Up and Page Down.
  Party Members requires a provider. No demo providers are bundled.
* Manage supported packs separately in Mods. Changing the loader requires
  restarting the game. Leave a requested restart pending only if you want to
  continue with the currently loaded packs.

## Outfit Editor in the development builds

With the matching V2 builds, open **Options > Mods > retroFITS > Outfit Editor**.
Pick a character and an equippable FIT. Cosmetic appearances stay separate.
The editor requires the updated retroFITS client and reFramework host. The
0.3.0 player release predates this feature.

- **Stats** sets percentage modifiers. **Combat Passives** offers opening
  statuses and accessory effects. Individual effects still need battle checks.
- **Materia** lets you fill eight slots and link up to four pairs.
  Put Magnify in slot 1, put Fire in slot 2, and turn on **Linked** below
  them. Each switch controls the pair immediately above it. Reset the
  switch to inherit the original pairing. For Elemental, choose
  **Elemental (Weapon)** for attack damage or **Elemental (Armor)** for
  protection. Link it to a compatible spell. A matching link on the
  actual weapon or armor takes priority over the FIT on that side.
- **Rarity & Progression** sets the starting rank, maximum rank, and extra
  AP for each step. Select a rank to change its Materia independently.
  Existing AP counts toward the new thresholds.

Back out one level to reset a larger group. Reset All on a rank clears
that rank's Materia overrides. Reset All on an outfit restores all its
categories. Stats, Materia (including rank-specific slots and links), and
passives update live. Opening statuses take effect at the next battle.
Restart to apply rarity, maximum rank, and AP costs. Back up `retroFITS.outfits`
beside `retroFITS.ini` in Win64. These overrides span saves and loadouts.

## Changing Booth and saves

Select a portrait and choose a variant if the outfit offers several.
**Equip FIT** changes equipment. **Use as Appearance** changes the look
and keeps the current FIT's effects. **Match Equipped Outfit** clears
that override. **Customize** changes supported parts such as Tifa's
LOVELESS tiara.

Keep the game saves and `%LOCALAPPDATA%\retroFITS\ShopOwnership`
together when backing up or moving a playthrough. retroFITS matches
the outfit record to the slot and save contents. A copied save alone
can lose the selected variant or appearance override. Keep retroFITS.ini
for shared preferences such as part visibility, favorites, and sorting.

## Troubleshooting

In managed mode reFramework handles mount order. retroFITS checks models, creates
converted copies under End/Mods/.retrocache, and registers appearances
after a successful mount. Source archives stay in place. A mounted pack
can still have no usable appearances. Compare the reFramework and
retroFITS logs in the temporary directory for the same session. If
startup fails, restore the previous files as a set before retrying.

On Steam 1.004, use a current managed client with shared archive support.
Older builds that declined startup on this version need a client upgrade.
The standalone DLL uses the same proxy filename
as the framework. Never install the two proxies over each other.
