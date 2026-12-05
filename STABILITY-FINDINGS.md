# Stability findings

## EBR-STAB-001 · Medium · Startup recovery can discard a previous recovery copy

- **Affected source.** v2.1.0 `src/app.cpp:361–373` and `src/windows_services.hpp:71–85`. Settings and timer loads treat I/O failures and decode failures as corruption. The recovery rename uses one fixed name with replacement enabled. The caller ignores a failed rename and may later replace the original with runtime defaults.
- **Reproduction and evidence.** In a new test directory create a synthetic `settings.ini` and a distinct `settings.ini.corrupt`. Invoke the published quarantine helper on the first file, then read the second. The baseline fixture returned the new damaged bytes at the backup path and the older copy was gone. The new Windows fixture also checks exclusive read refusal, readable data that cannot be renamed, and complete retention of oversized and successive corrupt copies. All 21 candidate assertions passed.
- **Impact.** The only preserved copy from a prior recovery can be lost. A temporary access problem could also let defaults replace valid data once the file is available again. The backup overwrite was reproduced directly. The transient-access-to-later-save sequence was established by the source flow and verified at the candidate recovery helper, with the full app interaction still blocked.
- **Correction.** Distinguish missing, readable, oversized and unavailable files. Keep previous recovery copies and use the first available numbered name. Allow writes only after a recoverable file loads or moves successfully. An unavailable settings file also protects its dependent timer checkpoint until restart. No on-disk format changed.
- **Release impact.** Both installed and portable v2.1.0 are affected. Include the correction in the next maintenance build. [Published storage helper](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/blob/67d60d33680b43c8c59e2fd86b7fc6c4bab3ac43/src/windows_services.hpp#L71)

## EBR-STAB-002 · Medium · Transient writes can lose changes without a retry

- **Affected source.** v2.1.0 `src/app.cpp:301–315`, `2703`, `2909`, and `2927`. Settings clear their dirty flag even on write failure. History sets a failure flag but a checkpoint or graceful exit does not use it to retry the write.
- **Reproduction and evidence.** A synthetic sharing lock causes the actual atomic save function to fail while preserving the original bytes. The published settings and history call paths establish which retries are missing. Release the lock to prove the underlying write is possible again. The candidate storage test passed the lock, preservation and successful-save checks. A full runtime fault and recovery test for each app call path is blocked.
- **Impact.** Settings can remain unsaved after access returns. A recorded break can remain in memory until another history event, and can be lost on exit. Successful atomic writes and explicit user-confirmed deletion follow their existing code paths.
- **Correction.** Keep settings dirty after failed saves. Retry failed history writes from the regular checkpoint and when saving during graceful exit or Windows end-session handling. A forced termination before a successful checkpoint can still lose pending in-memory changes.
- **Release impact.** Both installed and portable v2.1.0 are affected. Include the correction in the next maintenance build. [Published save handlers](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/blob/67d60d33680b43c8c59e2fd86b7fc6c4bab3ac43/src/app.cpp#L301)

## EBR-STAB-003 · Medium · Visible countdown stalled in the long-run qualification

- **Affected source.** v2.1.0 `src/app.cpp:2233` (presentation refresh), `2491–2499` (render timer) and `2909` (timer dispatch). These are diagnostic locations. The root cause has not been determined.
- **Reproduction and evidence.** The historical `established-resource-soak` job used the exact published executable. All 110 break cycles completed. On cycle 111, immediately before the hidden-tray measurement, the visible selected Timer page stayed at 60 seconds for a measured 7,912 ms. The runner recorded the countdown at 53 seconds after a single diagnostic render timer notification. That notification was explicitly marked diagnostic. A later focused run with the same hash passed 15 assertions across all tray modes and lifecycle checks, with zero break cycles in that run. This campaign did not rerun the long soak.
- **Impact.** A user can see a stale visible countdown after prolonged operation. The observed correction when refreshing indicates elapsed time was still available. Whether reminders themselves are affected in other circumstances is unresolved.
- **Correction.** Keep open. On a disposable host, rerun the established sequence once with focused telemetry for render timer registration, timer delivery, UI queue activity and WebView2 presentation transitions. Preserve the current thresholds and use naturally delivered ticks for the gate.
- **Release impact.** Observed on the published executable. Plan a maintenance fix after cause and correction are verified. [Historical failed soak job](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47396217096) · [Focused follow-up and retained evidence](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47436960383)

## EBR-STAB-004 · Low · Update completion can be lost when notification delivery fails

- **Affected source.** v2.1.0 `src/app.cpp:1425–1443` and `2914`. The worker relinquishes its result only on successful message posting. The worker can return while the UI state remains Checking. There is no completion polling in that version.
- **Verification and impact.** Follow the failed-post branch to the end of the worker and check the UI state transitions. The branch discards its only result and a subsequent check is ignored while Checking. Queue saturation was not induced in a live app.
- **Correction.** Retain the pending result until the UI takes it. The normal notification wakes the UI and the existing checkpoint supplies a fallback. A runtime test for failed message posting remains outstanding.
- **Release impact.** Installed and portable v2.1.0 have the same code path. The maintenance update that carries EBR-SEC-001 also carries this correction. [Published update worker](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/blob/67d60d33680b43c8c59e2fd86b7fc6c4bab3ac43/src/app.cpp#L1425)

## Maintenance follow-up for EBR-STAB-003

The elapsed-time source remained coherent in the published failure. The visible Original-mode renderer depended on natural WM_TIMER delivery between engine deadlines. Dynamic tray modes separately requested periodic scheduler updates. A delayed callback, failed registration and queue starvation all fit the original observation. The archived evidence lacks measurements that can distinguish those triggers.

The candidate maintains an independent two-second monotonic deadline for an active visible countdown. Recent render ticks suppress redundant refreshes. The worker retains and retries a rejected scheduler post. The deterministic regression ran four independent 250-cycle sequences with alternating missing and healthy ticks and ordinary and accelerated clocks. A disposable test build can disable the real render timer and record the fallback's monotonic time, cycle, Windows message age and UI thread. The legacy resource thresholds remain in force for the separate desktop soak.

The first comparative hosted run reproduced the exact visible failure on both binaries at cycle 251. The published image stayed at 60 for 7,901 ms and the first assessment image for 7,913 ms. Both reached 53 after one diagnostic message. That failure showed that a second scheduler callback alone was insufficient. The harness had restored an actual tray-hidden window through Windows while the app still held its own hidden flag. Both the original timer predicate and the first fallback depended on that flag. Commit `f3e02ce` reconciles app state on native show/restore, checks real window visibility when deciding whether to render, and discards a delayed minimize-to-tray message after a restore. The focused regression waits until the window is genuinely tray-hidden, restores it without the app's activation message, and requires a natural countdown tick. [Comparative reproduction](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47514565439) · [Exact restore-fix validation](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47515891254)

The final comparison again reproduced the visible stall on published bytes at cycle 251. The exact repaired executable passed the focused native test and all 622 assertions in the 250-cycle run. The native restoration trigger is fixed within that tested scope. The original archival trace does not record every Windows message. The owner later revised the v2.1.1 plan to remove an automatic 24-hour run; prior desktop evidence is reused for unchanged timer/restore code, while exact r3 desktop execution remains untested.

### EBR-STAB-005 · Low · Scheduler could outlive its resources

The published destroy handler stopped waiting for the scheduler after three seconds and closed the thread handle even on a timeout. Cleanup could then free events and the critical section referenced by the worker. No use-after-free was reproduced. Commit `088a26d` joins the worker before those objects are released, including when the native message loop returns unexpectedly. The worker has no synchronous call into the UI.

### EBR-STAB-006 · Medium · Setup reported a locked-file replacement as success

Hosted run 47514939267 locked a disposable installed executable and ran the published setup. Setup returned 0 and left the previous payload hash unchanged. Preferences, history and the recovery copy survived in that case. An unattended caller could interpret the failed replacement as a successful install.

Commit `7dca49b` stages the executable beside its destination and uses a write-through replacement. On failure the installer removes the temporary file, returns code 22 and skips registration. Fresh timer deletion follows successful required file writes. Ancillary files are written individually, so this guarantee is for the executable rather than the whole installer transaction. The updated test runs the corrected installer against a locked published executable, verifies unchanged payload and data, then verifies replacement after releasing the lock. [Published behavior in hosted test](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47514939267)

## v2.1.1 maintenance candidate

Local 2.1.1 deterministic and persistence helper regressions passed. The real client soak, cancellation, mid-write termination and disk-full gates remain open. [Release readiness and evidence](docs/V2.1.1_RELEASE_READINESS.md)

## Additional source review — 2026-12-05

### EBR-STAB-007 · Medium · Setup could fail after replacing the executable

- **Affected component.** `installer/setup.nsi` required-file section; published v2.1.0 installer.
- **Evidence.** Before correction, setup replaced `EyeBreakReminder.exe` and then extracted required documentation and wrote `Uninstall.exe`. A later disk or file-operation failure followed the error path after the new executable was already live, so setup could return failure while the application had changed. This is source-confirmed; no disk-full or interactive fault injection was performed on the host.
- **Correction.** Stage all required payloads and the uninstaller on the destination volume first. Commit documentation and uninstaller before the executable, then commit the executable last with `MoveFileExW` replacement/write-through flags. Failure and abort callbacks remove remaining staged files. This prevents a later payload-extraction failure from replacing the executable. A later ancillary-file rename failure can still leave some documentation updated; this change does not claim an atomic multi-file transaction.
- **Verification.** NSIS compilation passed for r2; `tests/installer_transaction_tests.py` passed 23 contract assertions. Interactive cancellation, disk-full and rename-failure runtime tests remain **BLOCKED** pending a disposable Windows desktop.
- **Release impact.** v2.1.0 is affected. A maintenance update is appropriate; source and package checks do not establish that the new installer passed runtime gates.

### EBR-STAB-008 · Low · Persistence warning stayed suppressed after recovery

- **Affected component.** `src/app.cpp:138,302`; published v2.1.0.
- **Evidence.** One boolean was shared across settings and timer saves and remained set after any error. Following a reported error and subsequent successful save, a later independent failure could be silently suppressed for the rest of that process. Retry paths were separate and remain in place.
- **Correction.** `SaveWarningState` is independent for settings and timer data; success resets the corresponding state, and failures suppressed during lock/sleep/shutdown do not consume a user-visible warning.
- **Verification.** Six focused core assertions cover first warning, coalescing, independent streams, reset after success, and deferred reporting. Full UI retry and error-notification behavior remain **NOT TESTED**.
- **Release impact.** v2.1.0 is affected. Include the correction in the maintenance update.

### EBR-STAB-003 current disposition

The late visible countdown stall was reproduced on published bytes during the historical 250-cycle comparison. Native show/restore state reconciliation in `f3e02ce` passed 14 focused restoration assertions and 622 desktop assertions over 250 cycles. The current source also passes 1,000 deterministic state cycles. The owner removed the automatic 24-hour soak requirement. No exact r3 interactive desktop run was performed; the previous desktop evidence is reused only for unchanged countdown/restore/tray code. Current r3's isolated save-warning change has six helper assertions but no live error-dialog test. Status: **NOT REPRODUCED** in current deterministic tests; exact-candidate interactive behavior **NOT TESTED**. This is not a claim that r3 was run on a desktop.


## Current risk-based verification update — 2026-12-05

This file preserves its original assessment history. Its earlier current-status statements are superseded by the evidence snapshot in [V2.1.1 final campaign update](docs/V2.1.1_FINAL_CAMPAIGN_UPDATE.md) (or V2.1.1_FINAL_CAMPAIGN_UPDATE.md from within docs). That record identifies the current branch and product source, successful hosted CI, bounded desktop/resource run, Windows 11 ARM64 emulation smoke, tested and untested cases, exact candidate hashes, and owner-controlled signing handoff. No 24-hour soak was run or required. Published v2.1.0 and the personal installation remain untouched.
