# Steam 1.005 release checks for Batches 5.1.3 to 5.3

December 16, 2026. Windows x64, Steam 1.005, starting revision `458ebb7`.
Framework DLL SHA-256 starts with `BBD02B7494EA` and the companion
with `FD8E034B0B94`. These are development binaries. Repeat release
checks on the packaged pair.

## Startup and recovery

Start Steam and use a disposable portable copy with a separate user directory,
copied saves, and isolated external library. Start a new process per trial.
Keep the original [StoryStepsCore files](Regression.md#storystepscore-startup-investigation)
in place except for the stated controls. Confirm the marker is empty on
entry to a normal trial. Compare the complete set of successful mount
names with the [5.1.2 reference](Regression.md#batch-512-archive-integrity).
Check the title, exit the test process, and check for orphaned processes.
Keep timed-out attempts in the denominator. Start recovery tests separately.

| Configuration | Reached normal title | Median | Range |
| --- | ---: | ---: | ---: |
| Full loadout, original StoryStepsCore present | 30/30 | 12.375 s | 12.265–12.500 s |
| Same loadout with only the StoryStepsCore trio set aside | 10/11 | 12.852 s | 12.297–13.453 s |
| Standalone framework, no mod archives or handlers | 5/5 | 11.407 s | 11.406–11.500 s |

Timings run from the first framework log entry through title readiness
for successful launches. The full-loadout 95th percentile was 12.485 s.
The groups ran sequentially, so differences include machine state and
cache effects. Do not use these timings to estimate the cost of the
validator alone.

- The full loadout had exactly one Zlib rejection per run. All other
  archives mounted once each, including all 14 external packages. The
  framework cleared the startup marker and retained the last healthy
  checkpoint. Successful runs with the trio set aside saved a healthy
  checkpoint. Standalone had zero archive mounts.
- **Historical timeout.** See the [focus investigation](#title-prompt-and-window-focus).
  The third trial without StoryStepsCore mounted all 23
  archives and connected field settings. It did not log title readiness
  within 47 seconds. The harness closed the process and Steam recorded
  exit code 0. No new crash XML or matching Windows fault was found.
  The last archive recorded in the marker does not identify a culprit.
  The next launch entered Safe Mode, skipped 24 archives with the trio
  restored, and offered Restore. After archiving the marker in the closed
  lab, eight additional trials without the trio succeeded within 14 seconds
  each under a 95-second deadline. On recurrence, capture the visible
  screen and thread waits before closing the process. Keep this separate
  from the earlier null read.

- **Guarded failures.** Run the [test-only abort fixture](../tests/AbortStartup.cpp)
  at UI Ready in the isolated game. Limit the guard to that exact executable
  for the child process. Repeat five times, retaining each failed marker.
  All five failures exited with code 3 after 23 mounts and two client
  registrations. Each marker named `test.abort`. All five fresh launches
  automatically entered Safe Mode, skipped 24 archives, showed the native
  dialog with Restore available, and preserved the marker and checkpoint.
  The harness closed each game and archived the marker offline between
  cycles. It did not exercise the Retry or Restore buttons. Remove the
  fixture before continuing.

### Title prompt and window focus

December 16, 2026. Retested Steam 1.005 with the optimized pair from
`68a7bfb`. The original timeout stopped after two command HUD callbacks.
The first title list callback had not arrived. That callback starts
the UI and Blueprint clients. The last archive named in the marker
had already mounted successfully.

To reproduce, switch to another window about seven seconds into a
launch and leave it in front past the usual deadline. Compare with
a launch left in the foreground. In both the full and stock games
we saw **Press Any Button to Continue**. Returning focus advanced
both to the title menu without an explicit button press. The stock
control used the same executable and copied save with the framework,
companion, plugin directories, managed archives, and external library
configuration set aside.

| Configuration | Results |
| --- | --- |
| Full loadout, ordinary launches | 6/6 ready in 12.094 to 13.516 s. |
| Full loadout, focus moved away | Returned focus around 51 s. Title ready at 52.922 s. |
| Without the StoryStepsCore trio | 10/12 ready in 12.328 to 13.750 s. Two focus trials interrupted. |
| Safe Mode after each interrupted trial | Both reached the dialog, skipped all 24 restored archives, and offered Restore. |

The full focus trial spent 42.516 s between the last HUD callback and
the first title list callback. Once title setup started, readiness took
0.500 s. Both Blueprint clients registered once. All full launches
rejected only StoryStepsCore_P, mounted the same 23 other archives,
and preserved the checkpoint.

The two interrupted controls reached the 110 s test limit. Each
responded to all 42 window checks and exited normally when closed.
The first focus intervention had no confirmed result. On the second,
the button prompt was visible but Windows declined activation twice.
Both left recovery markers. The last recorded archive differed between
these runs.

Window focus and input explain the reproduced wait. The original run
lacks a screenshot or focus record, so its exact cause remains unknown.
Keep the original timeout in the results. The archive crash is a separate
issue. Leave recovery active until the title menu actually initializes.

## Compatibility

- [Independent provider](Blueprints.md#acceptance-checks). The read-only
  `prepare_party.py --check-only` test accepted all 133 independent
  packages and declined the separate original Reunion control. Across the
  40 successful normal launches with mods above, the command menu and PMM
  each registered once, exposed two and four live settings, and completed
  all five startup callbacks. Both shared-list providers registered 100
  items each. retroFITS registered 12 outfits. Party Fix mounted.
- [Original Blueprint clients](ReunionClients.md). Add a verified manual
  copy of Get Lei'd 1.0.1 from the Vortex test package, leaving its plugin,
  archive trio, and icon unchanged. Keep the two-client group's saved On.
  Both enabled trials registered all three clients once and exposed 13
  additional settings. With the previous group's Off, all three clients
  stayed inactive despite their content mounting. The original guide and
  Compatibility help incorrectly promised a second approval. Corrected
  the wording and extended the optional `ReunionTests.exe --reference`
  test. Only run it in a disposable tree with copies of the audited plugins.
- **Chapter Select Plus remains unverified.** Reintroduced the optional
  UE4SS test runtime and four components for one separate launch.
  Both independent clients registered and the game reached the title.
  StoryStepsCore 0.3.5 Lua started and Chapter Select Plus 1.0.5 offered
  137 steps despite the archive rejection. The native helper reported
  that its Lua channel was unavailable (`KismetMathLibrary:Abs_Int`).
  The log does not establish why. Treat the scripts, helper, and archive
  as separate checks. Do not rely on chapter jumps until a corrected
  archive and working helper are tested together. Removed the optional
  runtime from the active lab afterward.

## Performance

After the wording correction, the DLL and companion hashes started with
`55FA379E6767` and `FDA3A31751B6`. Captured Microsoft-Windows-DXGI
Present start and stop events for just the game process at 2560 x 1440
with the 90 FPS cap. The menu session had 21,704 paired events and zero
lost events. Sample idle intervals after warmup and outside transitions.
Use successive Present start times for FPS and the 99th percentile gap.
CPU is process CPU seconds per wall second. It includes the entire game.

| Idle screen | Sample | FPS | p99 gap | CPU cores |
| --- | ---: | ---: | ---: | ---: |
| Title | 30 s | 89.90 | 12.40 ms | 0.59 |
| Mods | 12 s | 89.89 | 13.38 ms | 0.68 |
| Load Order | 20 s | 89.91 | 13.00 ms | 0.70 |
| Reopened Load Order | 16 s | 89.90 | 13.32 ms | 0.68 |

The earlier optimized title rerun measured 89.91 FPS and 11.93 ms p99.
The title and menu overlay showed 78 to 87 FPS in spot checks.
Present events measure application submissions. Displayed frame rate and
continuous foreground focus were not independently measured.

The original optimized comparison used 20 archives and 20 Load Order
entries. This run mounted 23, listed 36 browser rows, and ranked 21 entries.
The following first-open gaps include the entire game frame. Each is one
observation, so small differences need a matched follow-up.

| Menu | Earlier optimized captures | Current |
| --- | ---: | ---: |
| Options | 165.7 and 206.93 ms | 195.92 ms |
| Mods | 88.4 ms | 101.87 ms |
| Load Order | 47.78 to 53.24 ms | 50.36 ms |

Load Order setup measured 21.49 ms and 5.64 ms on reopen, compared with
17.68 and 6.74 ms in the original optimized run. The reopen frame gap was
34.59 ms. Private memory varied by less than 1 MiB between the endpoints
of each menu sample. The short samples cannot establish long-term stability.

For read-only component timings, use two warmups and 25 iterations per
block, two blocks in reverse order. The original 24 source archive checks
took 2.45 and 2.56 ms median per complete pass. Two got full supported
header checks, 21 received range checks, and one had an invalid Zlib header.
These warm timings exclude replacements, conversion, and actual mounting.
The legacy inventory scan took 7.95 to 8.07 ms for 18 isolated findings.
The separate installed tree yielded 107 findings including 54 Managed by
Vortex rows in 53.76 to 54.24 ms. The historical 4.5.4 scan measured
47.59 to 47.80 ms for 99 findings. Different inventories prevent a
like-for-like regression claim. No Vortex purge or deployment was run.

### Field comparison

Load the same copied save with Continue. Leave Cloud facing the Royal
Coast hotel behind the striped floats in Costa del Sol. Start the capture
24 seconds after launching the process. Use seconds 2 through 17 for the
title and 60 through 90 for the stationary field. For stock, set aside
the framework, host, plugins, mod packages, and external library settings.
For the standalone framework, keep the DLL and companion installed with
a fresh portable profile. The first stock capture reached the field too
late for this window and was repeated.

| Configuration | Title FPS | Field FPS | Field p99 | Gaps over 22 ms | CPU cores in field |
| --- | ---: | ---: | ---: | ---: | ---: |
| Full, first run | 89.90 | 78.65 | 25.83 ms | 130 | 2.95 |
| Stock | 89.90 | 83.15 | 19.90 ms | 0 | 2.90 |
| Full, second run | 89.90 | 78.30 | 26.34 ms | 131 | 3.01 |
| Standalone framework, before | 89.91 | 79.39 | 25.54 ms | 116 | 3.01 |
| Full, optimized | 89.91 | 89.91 | 14.51 ms | 0 | 2.75 |

The pre-change full runs averaged about 5.6% fewer submissions than the
stock sample. The standalone framework also showed recurring gaps. The
pattern warranted checking what runs in the field with the menu closed.

### Field menu optimization

The field menu polls for availability every 100 ms. The check verifies
the current owner and calls four native functions when the menu is
available. Reused the existing read and widget batches for the duration
of that one check. This shares memory region and reflection lookups.
No data from a previous poll determines current eligibility. The input
mapping, polling interval, checks for battle and pause state, and the
native fallback are unchanged.

In a separate instrumented full run, switched from the original path
to the batched path after 275 eligible checks. Timed every twentieth
eligible check, including the first. Median time for a successful check
fell from 5.39 ms (14 samples) to 2.10 ms (20 samples), about 61%.
Two 23.5-second windows on either side of the switch measured 89.30 and
89.90 FPS, with p99 gaps of 18.81 and 14.77 ms. Even the original path
ran faster in this session than in the earlier runs. Machine state,
focus, and scene timing can affect the frame results. Use the per-check
timings to assess this change. Avoid promising a fixed FPS increase.
The final DLL starts with `A28C2EBA436A` and uses the same host. The
diagnostic switch and timing code were confined to the lab build.

## Test environment and cleanup

Before the field optimization, `TestBatch.cmd` passed, including 60 Python
tests, native checks, and the SDK examples. The optional Reunion reference
test passed separately. The optimized build passed the native field input
checks, integration tests, and prototype DLL restart check.
The updated help text was visible in Compatibility. The full field runs
reached Costa del Sol with both clients registered and command input
available. The captures did not exercise a controller shortcut.

After closing the tests, all 236 protected files and 256 monitored lab
sources matched their original hashes. The lab had one additional
retroFITS discovery cache file. The external library comparison found
no changes. Restored the library configuration and verified the original
checkpoint hash, empty startup marker, and absence of new crash reports.
The tested DLL and host remain in the isolated lab.

## Remaining checks

- Follow the [slow startup procedure](Regression.md#slow-startup-or-missing-title-callback)
  on future missed deadlines. Investigate any stall that persists with
  the game focused after the prompt has been acknowledged.
- Repeat controller navigation, guest selection, combat, outfit changes,
  and persistence with a tester. Keep chapter jumps on hold pending a
  known-good archive and working native helper.
- Repeat the release candidate on Steam 1.004 and 1.005. Include real
  Vortex deployment changes, recovery choices, original RML coexistence
  in a separate profile, and the [Blueprint checks](Blueprints.md#acceptance-checks).
