# Updating reLink

Older packages use the reFramework name. Keep the existing updater filename and update folders unchanged.

The default game installation makes no update checks. To opt in, download
`reLink-<version>-Updater.zip` from [GitHub Releases](https://github.com/SkylerWallace/reFramework/releases/latest).
Close the game and extract it into the game folder. You should see
`reFrameworkUpdater.exe` next to `D3DCompiler_43.dll` in `End/Binaries/Win64`.
Keep the updater separate from the player package in Vortex. To opt out,
close the game, wait for the updater to finish, and remove the updater EXE
or disable its package. Restart and mod management work either way.

**Every update needs your approval.** Open **Options → Mods** at the title
screen. When a newer stable version is available, look below **reLink Settings**. The action
depends on who manages your installation.

You can ignore the offer indefinitely. Opening Mods, changing profiles,
restarting for another mod, or exiting without accepting leaves the files
alone. Approval is good for one version and one game session. A crash
cancels the request. Reopen Mods to refresh the status.

If you installed the earlier 1.1.0 ZIP with a separate notices file, replace
the player ZIP and any optional updater or extension you use with the
reissued downloads. The updated signature format covers one DLL. The
updater leaves unrelated files alone.

## Which installation do you use?

- **Vortex** — Select **Update available (vX.Y.Z)** to open the
  [Nexus Files tab](https://www.nexusmods.com/finalfantasy7rebirth/mods/2635?tab=files)
  in your default browser. Close Rebirth, use **Mod Manager Download**
  for the standalone package, then install and deploy in Vortex. Check
  that only the new version is enabled in the intended Rebirth profile.
  Opening the page does not authorize a download or change any files.
- **Manual** — Select **Update to
  X.Y.Z** to approve **Update on Exit**. After you approve,
  the companion downloads the standalone ZIP, verifies it, and waits for
  the game to close. Reopen the game manually after the update finishes.
  The old files go under
  `End/Binaries/Win64/reFramework/Updates/<run>/previous`.
- **Optional Vortex extension** — If you installed the matching
  `reLink-<version>-VortexExtension.zip` and the bridge is connected, the menu offers
  **Update on Exit** instead. Keep the Rebirth profile
  active, deploy any pending changes, and leave Vortex open before starting
  Rebirth. Use the original standalone package with the DLL under
  the Binaries mod type and hardlink deployment. The extension imports
  the approved ZIP, enables the replacement in the active profile, and
  deploys through Vortex. Wait for **reLink updated** before launching
  again. Vortex keeps the old package disabled for that profile.

**Check installation** means reLink could not verify the installed
files or ownership. Resolve file conflicts in the original manager.
Manual copies mixed with managed files, modified packages, and unsupported
deployments require an ordinary [upgrade](Installation.md). Never copy
over managed hardlinks.

## Recovery

If a manual replacement fails, the companion tries to restore the old
files. If power was lost during the swap
or the backup is incomplete, reinstall the DLL from a trusted release before launching. For Vortex, check the active profile, enable
the original package, disable the replacement, and deploy if needed.
Keep the original ZIP for recovery.

## Availability and privacy

The companion reads the installed DLL version and checks for signed release
metadata in the background at the title screen and requests metadata for
the installed version if a newer release exists. Those requests expose
the usual connection information and potentially your framework version
to GitHub. No save, profile, account credentials, or mod inventory is sent.
The ZIP download starts only after approval. Missing, offline, or
unverifiable metadata produces no offer.

The release process and key requirements are in the
[maintainer guide](Release.md#signed-stable-releases).
