# Prepare a reLink release

Use a Windows x64 checkout with the [build prerequisites](../README.md#test-the-development-build).
Close the game and wait for the companion to finish. The installer refuses
to work while either process is active, including in another installation.

## Build the packages

In the repository root, run this command with the path to a trusted
previous standalone ZIP. Verify its published checksum first. Give each
attempt a fresh version label.

```powershell
python -B tools/package_release.py 1.1.0-dev.1 --previous .\reFramework-0.3.0-Standalone.zip
```

The label sets the Windows file and product versions for the DLL, companion,
and Author Kit checker. Local builds default to `2.0.0-dev`. The build
checks each binary's name, description, and version. The player download
uses `reLink.zip`. Packaging uses the label for the other ZIPs.
It does not set a tag, change repository
visibility, publish a release, or identify a source revision. Record the
revision and any uncommitted edits alongside test results. Use a clean
checkout for the final candidate.

The command runs TestBatch.cmd once. It checks imports for the standalone
DLL, host, and checker, creates three ZIPs, and reads them back. The installer
runs in a temporary game tree using an inert game file. The previous ZIP
enables upgrade, rollback to the old pair, and removal checks. Without
`--previous`, only clean installation, removal, undo removal, and removal
again are exercised. Test copies of unrelated settings and mods must
survive every step.

Only a successful run creates the named folder under `build/packages`.
Keep these four files together.

| File | Audience | Contents |
| --- | --- | --- |
| `reLink.zip` | Players | One DLL with embedded notices |
| `reFramework.zip` | Existing updaters | Byte-for-byte copy of `reLink.zip` |
| `reLink-<version>-AuthorKit.zip` | Authors | Checker, guides, SDK, examples, templates, icon browser, and notices |
| `SHA256SUMS.txt` | Both | SHA-256 digest for each ZIP |

The player ZIP contains no client mods or profiles. Follow the [installation instructions](Installation.md). The author
kit is for use outside the game. Its local Markdown links are checked
against ZIP members. Online references and heading anchors require separate
review. Never use source-only archives as player downloads.

## Signed stable releases

This step requires Node.js with P-256 support in addition to the ordinary
build prerequisites. Establish one long-lived P-256 signing key, protect it
outside the checkout, and back it up securely. For example, in a restricted
key directory use `node tools/update.cjs key <private-key-path>` from the
checkout with an absolute destination. The tool also produces a public PEM.
Never publish the private key or reuse disposable rehearsal keys.

```powershell
python -B tools/package_release.py 1.1.0 --update-key $env:RFW_KEY_PATH --previous $previousZip
```

Use a stable numeric version. The packager compiles the public key into a separate
updater, runs the signed offline rehearsal, signs the exact player ZIP,
and includes these additional assets in the checksums.

- `reLink-<version>-Updater.zip` contains only `reFrameworkUpdater.exe`.
  The updater reads the installed DLL version on each launch. It persists
  across player updates and never replaces itself.

- `reFramework.update` contains the version, SHA-256 of the ZIP, the
  stored DLL range and its SHA-256 digest, and a P-256 signature.
- `reLink-<version>-VortexExtension.zip` contains the optional Vortex
  bridge and the public key. Install it through Extensions.

Publish the unchanged assets under `v<version>` on the public
`SkylerWallace/reFramework` repository. Mark the stable release latest.
Publish both player filenames with the same checksum. The README button,
signer, and installed updaters still use `reFramework.zip`. Preserve the
repository path and `reFramework.update` feed for older clients. Each GitHub release tag supplies the version.
Keep the previous signed releases accessible. The companion verifies both
the new offer and the metadata of the installed release. A key change
requires a manual upgrade and matching extension. Private assets are
inaccessible to the anonymous updater.

For Vortex users, put the matching standalone ZIP on the
[reLink Files tab](https://www.nexusmods.com/finalfantasy7rebirth/mods/2635?tab=files).
Use the same `reLink.zip` on both sites. Keep the explicit `End/`,
`End/Binaries/`, and `End/Binaries/Win64/` entries for Vortex's Root Folder
installer. Verify that `Win64` contains only the DLL with embedded notices.
Verify the public listing before marking the GitHub release latest.

To repeat the signed tests independently, run `Build.cmd --rehearse-updates` to exercise
disposable signed releases, offline feeds, and rollback under `build`.
This requires Node.js and hardlink support. Never distribute those builds.
The [update tests](Regression.md#framework-updates) describe the live checks.

## Before public release

Complete the [source and asset review](PublicReadiness.md) before
preparing a public snapshot. Keep the MIT license in the repository and in distributed packages.

- Use the same package hashes for live checks and publication. Record the
  storefront, game version, build hashes, and outcomes in the
  [regression plan](Regression.md#standalone-release-check).
- Test standalone and paired Steam 1.004 and 1.005 with copied saves.
  Repeat startup recovery, normal restart, external deployment, and
  removal. Keep the [outstanding field checks](Steam1005Validation.md#remaining-checks)
  separate from the packaging results.
- Review third-party notices, licensing, embedded assets, source, and
  release history. Check the actual author ZIP for content intended
  for distribution. Keep private traces, test saves, and downloaded mods
  outside the repository and packages.
- Preserve a private backup before preparing the public single-commit
  history. Confirm the public repository and release plan before changing
  history, visibility, or published assets. Update player-facing version
  links when the new release is available.
