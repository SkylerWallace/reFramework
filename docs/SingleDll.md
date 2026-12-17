# Standalone distribution

Since 1.1.0 the [player DLL](DllOnly.md) handles profile validation, direct
mounts, folder selection, and restart. The separate [updater](Updates.md)
can replace the DLL after exit and is the only component that checks GitHub.
The following design notes describe the earlier deployment host.

## Historical design

**Decision for 0.3.0** — Ship `D3DCompiler_43.dll` and `reFrameworkHost.exe`
together in one ZIP. The companion can finish work after the game exits.
Keeping it beside the game avoids a second executable cache, extraction
failures, and a dependency on Windows COM surrogate registration.

The standalone release could distribute a single DLL if another process
hosted its post-exit work. A DLL running only inside Rebirth loses execution
when Rebirth exits. Preserve the ability to finish a deployment on **ordinary
exit**, even when the player does not immediately restart.

## What must survive the change

| Operation | Current implementation | Requirement |
| --- | --- | --- |
| Select a library or profile | [Picker.cpp](../src/Picker.cpp) | Keep success, cancellation, and failure distinct. Restore input focus and keep the Wine desktop chooser fallback. |
| Prepare a change | [Restart.cpp](../src/Restart.cpp) and [Host.cpp](../src/Host.cpp) | The worker verifies the game process and signals readiness before accepting work. Fail safely on timeout. |
| Switch and deploy | [Libraries.cpp](../src/Libraries.cpp) and [Archives.cpp](../src/Archives.cpp) | Wait for the original game to exit. Revalidate staged changes and preserve rollback. Never relaunch into a failed deployment. |
| Restart or recover | [Startup.cpp](../src/Startup.cpp) and [Host.cpp](../src/Host.cpp) | Respect explicit restart requests, the original launch arguments, Safe Mode, and the last known good loadout. A normal quit must stay closed. |
| Install and remove | [Manage-Install.ps1](../tools/Manage-Install.ps1) | Recognize old and new layouts, reject mixed versions, preserve recovery records, and handle the paired retroFITS proxy separately. |

## Offline evidence

At commit `09b3994`, a disposable Windows x64 test runner loaded a test
DLL from a synthetic `Game/End/Binaries/Win64` directory. The runner was in a
different directory. It linked the framework's management objects and used
the dummy Palette packages from [ProfileTests.cpp](../tests/ProfileTests.cpp),
a private Local AppData directory, and simulated worker readiness.

1. The unmodified [GameBin](../src/Layouts.cpp) resolved the runner's folder.
   In a scratch copy, resolving the loaded module's path instead found the
   expected Win64 folder. A production worker must also verify the sibling
   game and keep the original install's profile identity.
2. Deploy the gold variant under Default and stage a switch to Party Fix.
   Hold the deployment directory open without delete sharing. Calling
   `FinishLibraries(false)` failed, retained Default and gold, and left the
   change pending. Closing the handle and retrying completed the switch.
3. Repeat in a clean tree holding only the deployed PAK open without delete
   sharing. The same failure and successful retry occurred.

These results demonstrate a real Windows sharing constraint with simulated
files. They do not establish which handles Rebirth holds. The runner was a
test executable. It did not exercise Steam, the game DLL entry point, a
Windows surrogate, interactive dialogs, crash recovery, or Proton.

## Options

- **Keep the matched DLL and host.** Lowest maintenance cost and the
  reference for behavior. One player ZIP can install both files together.
- **Use a Windows COM surrogate.** Windows can host a DLL in a separate
  process. [Surrogate activation](https://learn.microsoft.com/en-us/windows/win32/com/registering-the-dll-server-for-surrogate-activation)
  requires registration. Valve's [Proton 11 Wine implementation](https://github.com/ValveSoftware/wine/blob/proton_11.0/dlls/combase/combase.c#L3403-L3408)
  returns `E_NOTIMPL` from `CoRegisterSurrogate`. That leaves process
  lifetime uncertain on Steam Deck. No Deck test has confirmed a failure.
- **Embed and extract a matched helper.** One download artifact still
  creates an executable at runtime. Adds cache integrity, version cleanup,
  and install-path handling. Exclude this if the requirement is no extra EXE.
- **Apply pending work on the next launch.** Requires durable transactions
  and an early safe point before Unreal enumerates archives. Changes the
  behavior on ordinary exit and leaves automatic relaunch unresolved.
  Do not wait or deploy inside [DllMain](https://learn.microsoft.com/en-us/windows/win32/dlls/dynamic-link-library-best-practices).

Avoid relying on [rundll32](https://devblogs.microsoft.com/oldnewthing/20130104-00/?p=5643)
for a long-lived worker. [Application restart registration](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-registerapplicationrestart)
does not provide a general post-quit transaction or restart on demand.

## Checks for future packaging changes

Before shipping a replacement, repeat the [regression checks](Regression.md)
with the full Steam 1.005 loadout. Cover both pickers, cancel, ordinary
exit, immediate restart, held files, failed deployment, a real startup
failure, Retry, and Restore. Repeat on the paired build and check upgrade,
removal, and rollback against the previous ZIP. Verify Steam 1.004 at
finalization and track Proton separately.
