# Public repository readiness

## Batch 5.6 decision

Keep the development repository private. Prepare the public repository from
a reviewed snapshot with one initial commit. The private repository has
older tags, release assets, and commit identities that should stay private.
Rewriting the main branch alone would leave other material to review.

### What the audit covered

On 2026-12-16 the private baseline was `c8143cb`. The audit covered the
working tree with Batch 5.6 applied, 823 distinct file blobs reachable from
local refs, and GitHub release and repository metadata. There were 37
commits, three release tags, and nine release assets. There were no retained
Actions artifacts at the time of review. The history scan used the same
file markers as [the source check](../tools/audit_public.py). It flagged
the old embedded icon sheet. No other marker matched. The scan does not
inspect every historic download, workflow log, deleted ref, or credential
format.

- The old `docs/IconBrowser.html` and private 0.3.0 author kit contain
  game previews. The new [browser](IconBrowser.html) ships searchable
  metadata for 1,192 icons. The game supplies its own sprites at runtime.
  Keep local sheets, old kits, and the old paired distribution private.
- [Third-party notices](../ThirdPartyNotices.txt) cover the vendored
  RebirthUI, rebirth_addr, and puff sources. Automated checks compare the
  notices with those sources and verify both ZIPs. Preserve attribution
  and describe local changes when updating vendored code.
- The [MIT license](../LICENSE) covers the framework, SDK, and examples.
  Retain the license in the player and author notices, as well as in the
  optional Vortex extension. The icon catalog contains metadata only.
- The [README](../README.md), [installation guide](Installation.md), and
  [roadmap](Roadmap.md) now use the latest release link. Verify the target
  repository, the [compatibility link](LegacyDiscovery.md), and download
  links as a signed-out visitor before announcing the release.
- Keep retroFITS separate. The standalone build and author kit do not
  require the private development checkout or an installed client.

## Screenshots and Nexus listing

[Using Mods](UsingMods.md) and the installation guide use original
game captures. Review the screenshots for publication and keep them
out of the standalone and author ZIPs. The source check pins each
reviewed image by path and SHA-256. Recheck the contents of any
replacement before updating its digest.

The [Nexus description](Nexus.bbcode) uses the retroFITS layout.
Use the [daytime hero](../.github/assets/hero.png) as the cover and the
[night banner](../.github/assets/banner.png) at the top of the description
once the artwork is hosted on Nexus. Check the four header links while
signed out after the repository becomes public.
Use the gallery for the screenshots. Suggested order is Load Order,
Options, Profiles, Search & Filter, Live Only, and Compatibility.
Identify retroFITS as a separate mod. Check
public links and the actual download names before publishing.

## Repeat on the final source tree

1. Run `python -B tools/icon_catalog.py` to regenerate the metadata-only
   browser from the catalog. Review any diff. The optional
   [local preview generator](../tools/Preview-Icons.py) takes a game
   installation and a decompressor. Use `docs/IconBrowser.local.html` for
   its output. Never stage that file.
2. Run `python -B tools/audit_public.py` at the root of a full Git checkout.
   It reads tracked and non-ignored untracked files on disk. It reports
   filenames and categories for likely private data, binary content,
   credentials, local paths, and embedded artwork. A missing project license
   is a warning. Review the staged file list, ignored files, author identity,
   and private URLs separately. Repeat in the clean candidate checkout.
3. Export only approved files. Keep backups of the development history,
   tags, and earlier release assets private. Verify the candidate has one commit and only intended
   refs. Check the repository description, visibility, workflow permissions,
   links, and release defaults before publication.
4. Run the [package rehearsal](Release.md) from that candidate. Inspect
   both ZIP inventories and notices. Record hashes for the exact artifacts
   used in [live verification](Regression.md#standalone-release-check).
   Publish only after the remaining release checks and maintainer review.
