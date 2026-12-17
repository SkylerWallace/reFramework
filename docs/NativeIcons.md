# Choose a native mod icon

Open **Options → Mods** to see the icon beside a mod name. Set the optional
top-level `icon` string in `reFramework.json` or an archive's
`Name_P.reFramework.json` sidecar. This minimal sidecar uses the shirt.

```json
{
  "name": "Travel Outfit",
  "icon": "native:U_Icon_Costume"
}
```

If you omit `icon`, reFramework keeps any recognized archive category or
registered settings page icon. Otherwise it uses the game's white hexagon
(`native:U_Icon_Craft_Other`). An explicit manifest icon takes priority.

## Browse the catalog

Extract the kit and open [IconBrowser.html](IconBrowser.html) offline.
Search by character, asset name, or atlas. Select **Shortlist** for common
choices. Select a tile to see the resource path and original dimensions,
then choose **Copy JSON field**. Paste the field into your manifest object,
adding commas between fields. Check the sprite in **Options > Mods**.

The catalog ships names and dimensions for 1,192 sprites. The game supplies
the artwork at runtime. Include only the icon key in a mod. The
[JSON catalog](NativeIcons.json) is available for tools.

The private 0.3.0 kit predates this change and embeds previews. Keep that
file and any locally generated previews outside public packages. The
optional local preview view supports 24, 32, and 64 pixel comparisons.

| Use | Example value |
| --- | --- |
| Outfits | `native:U_Icon_Costume` |
| Models or character changes | `native:U_Icon_Chara_00` (Cloud), `native:U_Icon_Chara_02` (Tifa) |
| Weapons | `native:U_Icon_Weapon_00` |
| Graphics | `native:U_Icon_GraphicSetting` |
| Mounts | `native:U_Icon_Chocobo_2` |
| Moogles | `native:U_MoogleCapture_Icon_MoogleNormal` |
| Materia | `native:U_Icon_Materia_Green` |
| Card cost variants | `native:U_CardGame_CostIcon_00:resident` or `native:U_CardGame_CostIcon_00:minigame` |

## Validation and compatibility

Use the exact case and spelling from the catalog. The two card cost sprites
share a name and require the suffix shown above. Only catalog keys are loaded.
The limit is 64 UTF-16 units for `native:` values and 32 for
[existing category aliases](Registry.md#icons-and-optional-artwork).
Run `reFrameworkCheck.exe` with your manifest or sidecar path. The checker
reports unknown native keys. If a specified icon is unknown or cannot
load, the menu falls back to the stock gear on supported rows. Use a legacy alias for
older builds without native icon support.

This catalog covers 1,192 icon-named Paper2D sprites in 29 menu atlases.
901 are in the Resident folder. The 17 Options references are a subset.
Other sprites can trigger loading an additional atlas when first shown.
The inventory comes from installed game data. It does not certify every
sprite on every build. Check your row at the title and in game, scroll
away and back, and verify the stock icons after closing Mods.
