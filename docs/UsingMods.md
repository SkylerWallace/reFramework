# Using Mods

Open **Options → Mods** at the title screen or **System → Options → Mods**
in game. The examples below use a development build with extra mods
installed. A fresh installation has a shorter list.

For a mod without a custom title, reLink looks for a verified Vortex
package name. If the name is generic or shared, it uses the filename and
adds word spacing. For example, `ChapterSelectPlus_P.pak` appears as
**Chapter Select Plus**. Search accepts both the displayed name and the
original filename without its extension.

## Find a mod

Open **Search & Filter** and type a name, author, or ID in **Search**.
The count updates as you type. Choose **Clear Search & Filters** to
restore the full list.

![Search & Filter with all 98 entries available](screenshots/search-filter.png)

## Check a mod that did not start

Choose **Search & Filter** and select **Conflicts**. Highlight a mod marked
**[Failed]** to see why it could not start. **[Blocked]** indicates a problem
with the saved loadout. Use [Compatibility](Compatibility.md) to check
skipped packages and archive warnings. **[Pending]** means a saved change
still needs a restart. A failed mod can have a separate pending change.

## Favorite a mod

Highlight a mod in the list and press **G** on keyboard, **X** on Xbox, or
**Square** on PlayStation. The ★ marks a favorite. Press the same button
to unpin it. The bottom-right guide shows **Favorite** or **Unfavorite**.

Favorites appear first within the current search and filter. They carry
across loadouts in the same installation. Pinning keeps the selected mod
highlighted and leaves its enabled state and load order unchanged.

In the full **All Mods** list, failed starts appear directly below favorites.
A failed favorite stays in the favorites group and appears only once.
Each group keeps its usual sorting. Other filters and the field menu keep
their existing order.

## Pick a loadout

Open **reLink Settings**. Use **Loadout Profile** to switch between
sets of choices. **External Mod Directory** shows whether a library is
configured. Use **Create Bug Report** to gather details for a mod author.
See [profiles](Profiles.md) and [external libraries](ExternalLibrary.md).

![Default loadout with no external directory configured and Create Bug Report available](screenshots/profiles.png)

## Move an archive

Open **Load Order** and pick up an entry. The title changes to **Moving**
and the row lifts forward. Move it within its section. Numbering starts
again in each section. **Undo** returns the held item to its previous
position. **Place** drops it into the draft. Choose **Review** and then
**Apply Order** to save it for the next launch.

![retroFITS in Before Archives, followed by the numbered Archives list](screenshots/load-order.png)

## Open a mod's settings

Select a mod under **All Mods**. Some entries only report what the game
or another loader owns. Others offer settings, including submenus.
The path above the panel shows where you are. Back returns one level.

In free roam, **hold Pause** (Menu on Xbox or Esc on keyboard) to open
**Live Only**. Select **retroFITS → Outfit Editor**, then choose a character
and an outfit. The [retroFITS guide](retroFITS.md) explains the editor.

![Live Only menu showing retroFITS settings and Outfit Editor in Costa del Sol](screenshots/live-mods.png)

## Investigate an incomplete startup

**Compatibility** lists archive checks and recognized clients. A
**Warning** means reLink found something it could not verify and let
the game try loading the archive. A warning alone leaves startup
recovery unchanged. A **Blocked** row explains why a load failed or
was skipped. **Shared** rows identify overlapping packages.

The screenshot below shows an earlier version that blocked
**StoryStepsCore_P**. An unreadable Zlib header now produces a warning.
If the game crashes, disable the affected mod and retry.

![Compatibility showing an incomplete startup and a blocked archive](screenshots/compatibility.png)

Check the affected download and its game version before retrying. If
you use Vortex, correct the package there. An incomplete launch preserves
the previous healthy checkpoint. See [startup recovery](Installation.md#startup-recovery)
if the game exited before the title menu appeared.
