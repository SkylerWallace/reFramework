# Automatic PAK and IoStore support

In the development build, authors can ship ordinary Rebirth archive files.
For example, keep `MyOutfit_P.pak`, `MyOutfit_P.utoc`, and `MyOutfit_P.ucas`
together. Players unpack the download and launch the game.
A standalone PAK works too. No manifest, code, or changes to the cook are
required for enable, disable, and load order.

## Choose one install location

| Location | First discovery | What changes on restart |
| --- | --- | --- |
| `End\Content\Paks\~mods` | On in Default, off in fresh named profiles | An early startup check lets the game load the set in place or skips it. |
| `End\Binaries\Win64\reFramework\Mods` | On in Default, off in fresh named profiles | The loader mounts new local sets in place. Existing deployments load once from `~reFramework`. |
| `Mods` in an [active external directory](ExternalLibrary.md) | On in Default, off in fresh named profiles | New sets mount from the library. Existing deployments load once from `~reFramework`. |

Place the files directly in the chosen folder or in one subfolder.
In either dedicated Mods library, reFramework also recognizes
`MyOutfit\Packages`, `MyOutfit\End\Content\Paks\~mods`, and
`MyOutfit\Content\Paks\~mods`. It does not extract ZIPs or search arbitrary
trees. Avoid installing copies of the same archive in multiple places.

Open **Options → Mods**, select the mod and change **Enabled**. On long
lists, use the left or right arrow key or D-pad to jump ten entries.
Highlight a shortened name to read it as it scrolls. Use **Load Order** to
rearrange archives, apply the changes, and restart. Each file stem is a
separate entry. A matching IoStore pair travels with its PAK. For example,
a main mod and optional add-on with different stems have separate toggles.
No archive is unloaded in the middle of gameplay.

## Ownership and updates

- reFramework leaves the source files in place. Without reFramework or
  when early mount control is unavailable, the game can load files in
  `~mods` even if a profile previously disabled them.
- Vortex can keep deploying files. For in-place archives in `~mods` and
  eligible plugins in `End\Mods`, reFramework stores the switch in the
  active profile and skips disabled archives at startup. Vortex still
  shows them as installed. The files and their hardlinks stay in place.
- An eligible plugin has one content-only descriptor and one matching
  PAK, UTOC, and UCAS set under `Content\Paks\WindowsNoEditor`. This
  covers ordinary copies and deployments verified against one Vortex
  package. Plugins with code, scripts, or declared dependencies, and
  recognized Reunion loaders and clients, have separate requirements.
- Mixed or uncertain claims, incomplete sets, empty files, redirected
  paths, and invalid IoStore headers prevent management. These checks
  cannot guarantee that a mod is game-compatible.
- The framework checks the source again before saving changes or staging
  copies. Reopen Options if a download changed while the menu was open.
- [Profile storage](Profiles.md) keeps the choice separate from the files.
  Verified deployments use a path-based ID. Simple local IDs use the lowercase stem, including any `_P`, with `loose.` for
  in-place files and `auto.` for library sets. Other stems get a stable
  hash. Renames can change identity. Duplicate IDs are reported and skipped.
- Recognized plugin and manifest folders keep their existing loaders.
  Automatic archive discovery never launches a DLL or selects a compatibility
  patch based on its filename.

## Optional archive metadata

In the development build, place [TravelOutfit_P.reFramework.json](../examples/ArchiveMetadata/TravelOutfit_P.reFramework.json)
beside `TravelOutfit_P.pak` to customize its entry. Match the entire stem
including `_P`. Each file describes one eligible automatic archive.

```json
{ "name": "Travel Outfit", "icon": "outfits", "author": "Example" }
```

Use any subset of `name`, `author`, `version`, `description`, and `icon`.
See the [display limits and icon list](Registry.md). The version is also
available to version checks. Leave out fields to retain automatic defaults.
Invalid text, malformed JSON, or unknown properties cause the entire
metadata file to be ignored. The log identifies the archive.

Changing a display name preserves the generated ID, order, and enabled state.
The file cannot specify paths, settings, code, or loading policy. It stays
beside the original archive. To expose controls for a mod that reads its
own configuration, see [short manifests](Declarative.md#short-manifests).

## When to include a manifest

Use a [managed package](Management.md) for a stable author ID, explicit icon,
dependencies, or mutually exclusive variants. Add [declarative settings](Declarative.md) for custom controls.
An archive's load priority alone cannot combine competing edits to a Data
Object. See [Compatibility](Compatibility.md) for supported merge workflows.
