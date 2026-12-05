# Security test results

**Assessment date** 2026-12-05. **Branch** `security/v2.1.0-assessment`. This record retains historical campaign results, including its initial local candidate build from `e641c7f5880730980cd9f60bcc2a01097039616d`; those results do not qualify the later v2.1.1 working tree. PASS and FAIL refer to observed results. BLOCKED identifies a missing prerequisite. NOT TESTED identifies a scenario outside the executed coverage.

## Published baseline and frozen source

- Tag object `fe7119842742564ef76a6bffba0ec1a81c9f9bf9` resolves to GitHub-verified merge commit `67d60d33680b43c8c59e2fd86b7fc6c4bab3ac43`.
- The executable was built from freeze commit `29e295f74966743bb2c1a24c9a3a8e8fd6793c76` with reviewed parent `61525ea9b40fe8f7a6e63ba66fb29377d9fe77fb`. A comparison of the full build and tag Git trees found one build-only file, `release-inputs/v2.1.0/freeze.json`. All 136 tagged build inputs, tests, scripts and assets matched the public source archive after text line-ending normalization. [Frozen run](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47396217096) · [Finalization evidence](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47436960383)
- The published portable ZIP and the application extracted with 7-Zip from the published setup both contain the exact standalone EXE. Both published executables returned `NotSigned` for Authenticode. The detached update signature authenticated against the embedded trust key in both OpenSSL and Windows CNG. The signed manifest was issued on 2026-12-04 at 21:57:14 UTC and expires on 2027-02-02 at 21:57:14 UTC. [Published release](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/releases/tag/v2.1.0)

All seven locally computed SHA-256 digests matched the corresponding GitHub release digest. The four distributable file digests also matched the distributed checksum list and frozen candidate provenance.

| Published asset | SHA-256 |
| --- | --- |
| EyeBreakReminder.exe | `d4c60c457c0c59433df4c901008bf108d8da298da41e87c237751af101459174` |
| EyeBreakReminder-Setup-x64.exe | `b1a2cda61c6878caa73a0467557bb53fa50f3f3d6e14a3f0644ac89dccc720f5` |
| EyeBreakReminder-Portable-x64.zip | `eb0aef7a4cd4314abe619028e99849f032b9dbd997db19eb10654ee6f47f9485` |
| EyeBreakReminder-Source.zip | `7d641c5c531cd430bf1c421ae3aace2ba3bc5917286ec7f41d2e3304609a021a` |
| EyeBreakReminder-SHA256.txt | `458acc31869f35cba2b12669b78dd38a988d8e0266906c9005e35175e76b7614` |
| EyeBreakReminder-UpdateManifest.json | `c4ebe94e74bb949ca7360d73fc66c54b825bd39b11848c7837db4bc6abb9a44d` |
| EyeBreakReminder-UpdateManifest.sig | `e3735448cc1f0beb23e30e49aef58451b44ce37cfe4a00a9c74b34cf17529cf0` |

## Current campaign executions

| Status | Test | Evidence |
| --- | --- | --- |
| PASS | Baseline and corrected `make windows-test` | 10,576 core assertions, 81 statistics/history checks, 102 metadata and asset-policy assertions, 302 tray assertions and 310 generated icons destroyed on each run. Packaging source policy, signing tool and standard-user event-contract tests passed. Signing tests used disposable metadata keys. |
| PASS | Windows storage recovery | 21 assertions for missing/locked/oversized/corrupt data, distinct backup retention, failed replacement preservation and a successful later write. The separate baseline reproducer showed replacement of the earlier recovery copy. |
| PASS | MSVC AddressSanitizer, storage target | All 21 assertions passed with no AddressSanitizer diagnostic, with the compiler's runtime available on PATH. |
| PASS | MSVC static analysis executed, storage test translation unit | SDK annotations/GDI+ warnings and two existing project diagnostics were emitted. The existing startup registry read uses about 65 KiB of stack and the audio resource load does not explicitly check `LoadResource` before `LockResource`. These diagnostics were reviewed as open hardening leads. A production crash or boundary violation was not established. |
| PASS | Windows CNG and production URL policy | 11 CNG fixture assertions including signature failures and 8 production URL-policy assertions. CNG also authenticated the real published v2.1.0 manifest with v2.0.7 as the installed version. |
| PASS | Updater invalid temporary root | Existing test rejected an unusable synthetic root. |
| PASS | Repeated payload verification and telemetry | 100 hash fixture iterations with 104 handles at baseline, maximum post-call and finish, and zero residual stage entries. 8 PowerShell telemetry assertions passed. |
| PASS | Windows WebView2 package build and verification | MSVC C++17, CI-pinned NuGet SDK, existing MSYS2 x86 NSIS 3.11, and repository package/verify scripts. 469 static checks included x64 GUI application, x86 Unicode loader, package/archive contents, unsigned state and checksums. Installer contains a packaged application and the portable archive matches the standalone executable. Runtime behavior is tracked below. |
| PASS | Candidate package identity and local rebuild | 7-Zip extracted the setup payload without launching the installer. Its SHA-256 matched the standalone and portable payloads. A second compile of the committed source into a fresh output directory produced the same standalone SHA-256. |
| FAIL | Initial local DNS retry execution | The sandboxed WinHTTP online retry failed with 12029 and no response. DNS failure handling and handle samples were observed. See the network-enabled retry below. |
| BLOCKED | MinGW UndefinedBehaviorSanitizer | Local toolchain lacks the linker runtime `libubsan`. MSVC AddressSanitizer and analysis provided separate coverage. |

Initial environmental failures were retained in the narrative. The first MSYS2 run could not write to its default temporary directory and passed after using a workspace temporary directory. The x64 MSYS2 NSIS lacked the expected `nsDialogs` plugin for this build. The working x86 NSIS used the installed MSYS2 distribution because the upstream ZIP mirrors did not yield the pinned hash. The first repeated SHA/DNS fixture attempts shared an existing directory left by the invalid-root case and were rerun in independent working directories.

| Status | Network-enabled retry | Evidence |
| --- | --- | --- |
| FAIL | Existing WinHTTP DNS fixture with network access | The official GitHub retry and internal assertions produced no failure diagnostics, and the resolver handle count stayed at 206 for all 20 measured requests after 160 warm-up requests. The executable returned 1 and left an empty `dns-profile` directory in the OneDrive workspace. The fixture also requires successful directory removal, so the suite remains FAIL. The underlying cleanup error was not captured. |
| PASS | Separate production WinHTTP download-only check | Official HTTPS API, publisher manifest authentication and both allowlisted payload transfers passed. The installer and standalone payloads matched the published signed sizes and SHA-256 values. The check removed its stage and executed neither payload. |

## Candidate identities

Local assessment build only, product version `2.1.0`. Built from the code commit above before this report commit. Paths are under `build/candidate`. Both EXEs were verified as Authenticode unsigned.

| Candidate asset | SHA-256 |
| --- | --- |
| EyeBreakReminder.exe | `ba4b86fec8ceec2a18b7a251252fa71eb681bf44831e2775305f946654eca3d7` |
| EyeBreakReminder-Setup-x64.exe | `31e49d4752877a1763823dc8ea2dbbde9496dbb0649f6b6f2c6fbe5940fd2790` |
| EyeBreakReminder-Portable-x64.zip | `5fa33c0c7bacf74ca4158e190a38462efb8e3b9ba2eeff868749c7734324b6ef` |
| EyeBreakReminder-Source.zip | `944168b130e1a546f0b0ae0b2a47dfc475d7030cea72876bebd76f6febed37be` |

## Historical exact-byte evidence

| Status | Scope | Evidence |
| --- | --- | --- |
| PASS | Protected PR validation for v2.1.0 | Required check succeeded on the reviewed source. [Run 47393016656](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47393016656) |
| PASS | Published executable bridge, installer, portable, process tree, Forced Colors | Passed the corresponding freeze-run jobs. [Run 47396217096](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47396217096) |
| FAIL | Published executable established resource soak | All 110 break cycles completed. The test failed on the subsequent visible countdown check. In the archived `resource-soak-summary.json`, the clock showed 60 after 7,912 ms and 53 only after the diagnostic timer message. [Freeze job](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47396217096) |
| PASS | Published executable focused restore/lifecycle and signed update finalization | 15 focused assertions, 0 failures and 0 break cycles with the same EXE digest. The finalization run was successful and archives four update route bundles. [Run 47436960383](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47436960383) |

## Unexecuted candidate gates and failure scenarios

| Status | Scenario | Reason |
| --- | --- | --- |
| BLOCKED | Required hosted CI on the remediation branch | Hosted check is a protected-PR workflow. The correction stayed on a local branch under the publication restriction. Comparable core, package and tray jobs were run locally. |
| BLOCKED | Candidate install, silent update, portable launch, RunOnce, interruption, rollback and uninstall | The available Windows session resolves the actual user's LocalAppData and already has an Eye Break Reminder process. A separate disposable Windows user or VM was unavailable. Running the real routes here could touch HKCU, shared mutexes or the personal profile. |
| BLOCKED | Actual low-disk, standard-user ACL edge cases, forced process termination, concurrent transaction and reparse-point tests | These end-to-end harnesses require the disposable profile or VM above. Sharing-violation and invalid-root tests ran against synthetic files. |
| BLOCKED | Candidate resource/process-tree soak, repeated app launch and shutdown, rapid tray activity, Explorer recycle, live focus, multi-display DPI and Forced Colors | Require an isolated graphical Windows session. Renderer ownership tests ran separately. The host's shell and accessibility settings were left intact. |
| BLOCKED | Actual sleep/resume, sign-in recovery and native ARM64 or physical display checks | Hardware/environment unavailable for disposable testing. Host power/session actions were prohibited. Logical sleep, time, schedule and wake transitions passed existing deterministic tests. |
| NOT TESTED | Candidate disk-full simulation, payload-transfer cancellation/disconnection, alternate certificate trust paths, cross-process message fuzzing and updater pathname race behavior | Existing tests covered malformed metadata, signature rejection, version bounds, digest operations and restricted URLs. These independent scenarios require additional fixture or GUI work. |
| NOT TESTED | Future-day expiry monitoring, independent reproducible rebuild, exhaustive advisory inventory and SBOM | Assessed the manifest window and selected dependencies with available evidence. No future state or assurance claim was made. |

## Maintenance validation follow-up

The current validation build and hosted pipeline use `f3e02ce1cb9b2787968c5722e740d8954073e8c6`. The branch was pushed to the existing public repository for standard GitHub-hosted Windows Server 2025 x64 virtual machines. These VMs are disposable. The desktop tests require an active Explorer shell and an empty Eye Break Reminder profile. The laptop's installed app and profile were untouched.

### Confirmed local and hosted results

| Status | Coverage | Evidence |
| --- | --- | --- |
| PASS | Deterministic countdown and engine | `make windows-test` ran 16,576 assertions, including 6,000 new assertions across 1,000 break cycles. The four runs each exercised 250 cycles, both clock speeds, alternating missed and healthy render ticks, and disabled fallback while hidden. This covers the design gap independently of the historic desktop reproduction. |
| PASS | Core ASan and focused Windows suites | MSVC `/fsanitize=address` ran 16,576 core assertions. Local suites also passed 81 statistics, 102 metadata, 302 tray and 21 Windows storage assertions. Windows CNG verified 11 signature cases and the original public v2.1.0 manifest. Production URL policy passed eight checks. |
| PASS | Static analysis executed and repeated | MSVC `/analyze:only` on the production WebView2 translation unit found a missing null guard in the owner-draw path. The final rerun no longer reported that null dereference or the audio resource-handle diagnostic. Windows API, fixed stack buffer and SDK diagnostics remain visible. Logs are retained as `build/remediation-app-analysis.log` and `build/restore-app-analysis.log` with their XML counterparts. |
| PASS | Real resolver failure and independent online retry | The new unique temp directory cleaned up successfully. `updater-windows-tests.exe --dns-failure-only` passed 14 assertions, and `--dns-failure` passed 15. The first can pass without a successful public retry. The old leftover directory was empty and had a Microsoft Cloud Files reparse tag (0x9000e01a). The old harness ignored the inner removal failure, and the precise original Win32 error was never captured. The new harness avoids the synchronized checkout and fails with a diagnostic if any cleanup fails. |
| PASS | Disk-full preflight and ACL exercise | Hosted native run 47514939267 passed 10 low-space and staging ACL assertions. This used a test-only query override and did not fill a real disk. |
| PASS | Lost updater notification and primary render timer on desktop | Hosted `windows_dns_failure_gui_acceptance.ps1 -DropCompletionNotification` deliberately omitted the worker's completion message and suppressed the render timer in a diagnostic executable. It reached a recoverable result, recorded a scheduler-driven countdown fallback, and subsequently made a normal successful check. 11 GUI assertions passed. |
| PASS | Real HTTPS disconnection, retry, TLS rejection and corrupt bodies | The official transfer dropped mid-body at the loopback proxy, removed its incomplete output, then downloaded the exact published signed payload on retry. The separate TLS fixture rejected an untrusted certificate, truncated data, wrong SHA-256 and HTTP 404. A stalled body timed out in 3,906 ms and preserved the data sentinel. Neither fixture modified the certificate store or the network configuration. |
| PASS | Native updater and coordinator failure fixtures | Runs 47515431378 and 47515891254 passed 197 native assertions and 29 installed and 76 portable recovery assertions each. Included owner not exiting, denied installer launch, locked replacement, failed portable startup, RunOnce registration/cleanup, and verified rollback. The fixtures use the reviewed source with controlled 1.4.0/1.4.1 resource versions and disposable P-256 metadata signatures. This is distinct from an end-to-end update of the exact production 2.1.0 executable. |
| PASS | Exact hosted package and installer lifecycle | The hosted WebView2 build passed `package.py` and `verify.py`. Its setup performed clean install, direct restoration of published v2.1.0, replacement with the candidate, and reinstallation. A locked published image produced exit code 22 and retained the original executable and settings, history and recovery copy. Retry after releasing the lock succeeded. Silent uninstall removed the registration and kept the synthetic files. This is direct setup rollback by replacement. Coordinator rollback is a separate test. |
| PASS | Exact candidate standalone, portable and process lifecycle | The hosted tests exercised standalone and portable startup and graceful exit, plus separate WebView2 process-tree cleanup. They used the exact downloadable hosted package. |
| FAIL | Preserved intermediate CI failures | Run 47514565439 showed a MinGW header visibility error corrected with explicit Windows version macros. Run 47514939267 exposed the published installer false success and the interruption fixture's retired v1.3.0 assumption. These failures belong to those runs. |

### Desktop reproduction

Runs [47514565439](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47514565439) and [47514939267](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47514939267) each completed 250 real desktop break cycles on both the exact published executable and that run's assessment build. All four reported FAIL in the next Original-mode restore/countdown check. The display stayed at 60 seconds for 7,901–7,913 ms, then showed 53 after the diagnostic notification. The 1,000 desktop cycles here are separate from the 1,000 deterministic engine cycles. The accelerated desktop tests use normal UI break commands for most cycles, real elapsed work/break timers for selected cycles, and genuine Windows window, tray and picker events. They do not represent 1,000 fully natural timed cycles.

The baseline report remains FAIL for this reproduction even when its comparison job allows the expected failure so it cannot block a repaired candidate. Candidate acceptance continues to require the unassisted countdown check, existing resource thresholds and clean profile teardown.

| Status | Exact final comparison | Evidence |
| --- | --- | --- |
| FAIL | Published v2.1.0 benchmark | Completed 250 cycles and reproduced the stall at cycle 251 for 7,904 ms. The USER-object slope also slightly exceeded the allowed idle-noise slope, with a median drift of two objects equal to the drift limit. This individual threshold breach does not establish an unbounded leak. |
| PASS | Focused native restore | 14 assertions, zero failures. The exact hosted assessment executable naturally refreshed the Original-mode timer after external native restore. No diagnostic render notification was needed. |
| PASS | Exact candidate extended desktop soak | 250 completed cycles, 252 break windows, 622 assertions, zero failures, 1,298 measurements, 834.9 seconds. Passed post-soak hidden-tray progress for all three modes, app-scoped TaskbarCreated recreation, a forced termination and clean restart with settings intact, and the established resource thresholds. |
| PASS | Complete hosted workflow gate | The Core tests and Windows package check passed at `f3e02ce` alongside the installer, portable, process-tree, updater, and candidate desktop jobs. The published benchmark preserved its raw FAIL independently. |

On the passing candidate soak, the after-cycle USER median changed from 213 to 215 inside the measured idle range plus one, steady-state GDI objects held at 79, and the process handle median fell from 362 to 360. Private-byte median rose from 8,794,112 to 9,949,184, below the 4 MiB threshold. The median sampled thread count fell from 14 to 10. These finite measurements do not establish 24-hour stability. The six separately measured published and candidate runs accounted for 1,500 desktop cycles, plus the 1,000 deterministic engine cycles above. [Completed comparison and artifacts](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47515891254)

### Unsigned candidate artifacts

The exact hosted Windows executables are in `build/hosted-f3e02ce/webview2-development-package`. The local rebuild under `build/assessment-f3e02ce` used a different installed toolchain and is tracked separately. This is an assessment build with product version 2.1.0. A production version bump to 2.1.1 remains gated on release acceptance. No binaries or publisher metadata for a new release were signed.

| Hosted asset | SHA-256 |
| --- | --- |
| EyeBreakReminder.exe | `08a47fac5a0c0b92a82390cb2a2efc8abc36c6ddae83df879c8781f58aa7c2f1` |
| EyeBreakReminder-Setup-x64.exe | `ff0106a0fa690563f98028c5f4013dd79401db08845f2d07376694b687d64b48` |
| EyeBreakReminder-Portable-x64.zip | `6b7f9e109abf749a5f78929e1f01d5853fc55f4e763143a577cc8f9ebfcc98cf` |
| EyeBreakReminder-Source.zip | `0bd245f67abbaffcb4216ef9e09be1b6f06a4812328399b13b001520a7d98477` |
| EyeBreakReminder-SHA256.txt | `e36448740976ca2eeea1e884429aa7be65acac013c9cba5c6c718157306cd234` |

Package construction used the pinned WebView2 NuGet SDK and NSIS 3.11. The local equivalent command was `scripts/build-webview2.cmd package` with `EBR_WEBVIEW2_SDK_NATIVE`, `EBR_WEBVIEW2_OUTPUT` and `EBR_WEBVIEW2_MAKENSIS` set to the local tool locations. Local package verification returned 475 assertions. That verifier was rerun independently against a copy of the hosted package and its extracted source archive. The hosted NSIS payload was also extracted with 7-Zip and matched the standalone and portable executable SHA-256. [Latest hosted run](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47515891254)

### Rebuild and handoff

The clean source was extracted with `git archive --format=zip f3e02ce` and built twice into different output directories from the same absolute source directory. Both standalone outputs hashed to `afa4dcf683edb66155ffaed066e59a501f62d87d68c77c021711fdc91009f954`. The same local compiler built from a different checkout path with hash `3957d1dbbfc023f103a5d759fcb419087cf7320cc18f752391899cf73bc81605`. A PE section comparison found matching code and resource sections, with differences in anonymous-namespace type metadata and PE hashes. A reproducible build uses a fixed absolute source path and pinned toolchain. The hosted EXE remains the reference because its exact bytes were used in the installer and portable acceptance jobs.

| Status | Remaining gate | Detail |
| --- | --- | --- |
| HISTORICAL BLOCKED; SUPERSEDED | 24-hour genuine Windows desktop soak, sleep/resume, lock/unlock and real sign-in recovery | This was an earlier acceptance gate. On 2026-12-05 the owner removed the default 24-hour requirement and authorized risk-based reuse. No 24-hour run was performed. |
| BLOCKED | Final maintenance version and release signing | The verified artifacts still carry assessment version 2.1.0. Version the maintenance successor 2.1.1 after acceptance and use separately authorized signing infrastructure. |
| NOT TESTED | Actual disk exhaustion, interactive installation cancellation, distinct standard-user session, abrupt termination mid-write and active updater pathname race | Low-space simulation, a real locked installer file, controlled process and rollback failures, scratch-file persistence checked at the helper, and reparse-point validation passed. A true product update from published 2.1.0 to signed maintenance bytes still requires versioned candidate signing and separate validation. |

Use the workflow's same source version and exact package digest when repeating the hosted foreground or recovery tests. Run memory and handle measurements over a single long-lived process on the disposable desktop. Retain naturally delivered countdown ticks as the acceptance gate. [GitHub-hosted job execution limits](https://docs.github.com/en/actions/reference/limits)

## v2.1.1 maintenance candidate

The v2.1.1 build passed 476 package assertions, 16,576 core assertions with ASan, and scoped native update checks. Final hosted and Windows 11 client runtime checks remain open. [Release readiness and evidence](docs/V2.1.1_RELEASE_READINESS.md)

## Current continuation evidence — 2026-12-05

### Local native regression

**PASS.** Invoked `make -j4 "HOST_CXX=g++ -pipe" WINDRES=windres PYTHON=python ... windows-test` through Git Bash, passing `TEMP`, `TMP`, `TMPDIR`, `HOME`, `USERPROFILE`, `HOMEDRIVE` and `HOMEPATH` as explicit Make command-line variables. The paths pointed to workspace scratch and the current test user. Explicit Make variables were needed because inherited Windows temporary-directory variables were not forwarded to recipes. The final completed run started at `2026-12-05T13:33:45.2510712Z` and finished at `2026-12-05T13:33:53.1742725Z`; raw log and metadata were moved to `%TEMP%\EyeBreakReminder-v2.1.1-20261205\evidence\local-regression\final-local-regression-8.log` and `.meta.json`.

| Suite | Result |
| --- | --- |
| Core logic | PASS — 16,582 assertions, including 1,000 deterministic countdown cycles and six persistence-warning checks. |
| Statistics, calendar, history and CSV | PASS — 81 checks. The log measures helper processing at 0, 1, 500, 5,000, 10,000 and 50,000 records; this is not UI performance. |
| Updater metadata and asset policy | PASS — 105 assertions. |
| Storage recovery helper | PASS — 21 Windows assertions, zero failures, using a fresh workspace child supplied in `EBR_TEST_ROOT`. |
| Native tray rendering/lifecycle | PASS — 302 assertions; 310 generated icons destroyed. |
| Signing-tool unit tests | PASS — 12 Python tests with disposable keys; no production key access. |
| Installer staging/abort source contract | PASS — 23 static assertions; not an interactive installer test. |
| Updater old-version fixture source contract | PASS — six static assertions. |
| Package-source policy / standard-user event contracts | PASS. |

The separate MSVC ASan build passed 16,582 core assertions with no sanitizer report. Its log contains warning C4834 at `tests/core_tests.cpp:737`, where a `[[nodiscard]]` result is intentionally ignored by that test. The log is `%TEMP%\EyeBreakReminder-v2.1.1-20261205\evidence\local-regression\core-asan.log`. MSVC `/analyze:only` completed with Windows SDK annotation, large-stack-frame and Win32 API-contract warnings; it was not warning-free. See `%TEMP%\EyeBreakReminder-v2.1.1-20261205\evidence\local-regression\app-static-analysis.log`.

### Scoped updater checks and package extraction

- **PASS:** `--repeat-sha256` — two assertions, 100 payload verification iterations, process handles 106 at baseline/peak/end, zero residual staging entries.
- **PASS:** `--invalid-temp-root` — one assertion.
- **PASS:** `--test-signatures` — 11 Windows CNG assertions.
- **PASS:** `updater-production-policy-test.exe` — eight URL-policy assertions.
- **NOT TESTED:** live DNS-failure-only request and the complete updater integration suite on the current candidate. An earlier local invocation used a v2.1.1 GUI binary where the fixture required v1.4.0; the managed account also denied the HKCU sentinel write. The Make target and fixture guard are corrected, but the integration test was not rerun on this non-disposable host.
- **PASS for r2 bytes only:** 7-Zip extracted the NSIS payload without executing setup. PowerShell expanded the portable ZIP. Both embedded executables matched standalone SHA-256 `b345d618bd2dab8ecfb2c756980e1858caa888543f0ebbd227659890729c8414`.

The r2 report records 478 binary/package assertions and explicitly states runtime was not tested by that verifier. Exact r2 hashes are listed below. Its source ZIP predates the latest Makefile and test-harness edits, so r2 is **not** the final exact-source package. Do not use r2 hashes as final release hashes.

### Current gates

| Status | Gate | Evidence/limitation |
| --- | --- | --- |
| BLOCKED | Final hosted Windows CI | Previous run `47515891254` covers `f3e02ce`, not this candidate. No authorized route to execute the current branch was available. |
| NOT TESTED for exact r3 | Current-candidate interactive Windows 11 desktop run | No isolated interactive Windows 11 guest was available. The owner removed the 24-hour gate. Historical 14 focused restore assertions and 622 assertions over 250 desktop cycles are reused for unchanged countdown/restore/tray code; current local evidence adds 1,000 deterministic cycles and 302 tray assertions. No exact r3 GUI metrics are claimed. |
| BLOCKED | Actual disk exhaustion, interactive cancellation, installer install/upgrade/rollback, abrupt termination during writes | Requires the disposable Windows guest and constrained virtual disk. |
| NOT TESTED | Active updater pathname race | Same-handle digest checks do not prove path identity at process launch. |
| BLOCKED | Production Authenticode and manifest signing | No authorized Authenticode identity or owner-operated signing console was available. No production credentials were read or used. |
| PASS | Preservation | No application executable or installer was launched on the user's host; the personal app profile was untouched. Published v2.1.0 bytes were not written. |

**Decision remains NO-GO.** See [v2.1.1 release readiness](docs/V2.1.1_RELEASE_READINESS.md) for the complete gate matrix and continuation prerequisites.

### Follow-up verification after source-archive policy changes — 2026-12-05

**PASS.** The complete local `windows-test` target was run again after excluding the v2.1.1 readiness and provenance reports from the source ZIP and adding tests for those exclusions. It ran against the then-current working-tree source HEAD `23b417cbe79d1f1292771e76f8f1b7fa1db5ec07`, from `2026-12-05T13:40:27.7902057Z` to `2026-12-05T13:40:31.7147414Z`. It passed 16,582 core assertions (including 1,000 deterministic cycles), 81 statistics/history checks, 105 updater metadata checks, 21 Windows storage-recovery assertions, 302 tray assertions with 310 generated icons destroyed, 12 signing-tool Python tests, 23 installer staging/abort source-contract assertions, six updater fixture-contract assertions, and package-source policy/standard-user event checks. Raw log and metadata: `%TEMP%\EyeBreakReminder-v2.1.1-20261205\evidence\local-regression\final-local-regression-9.log` and `.meta.json`.

This run does not execute the GUI, setup, updater transaction or package verifier on final release bytes. It does not close any Windows 11 desktop, actual disk-exhaustion, interactive cancellation, abrupt-write-termination, active pathname-race, hosted CI or production-signing gate. The source changes had not yet been committed when this entry was written; final artifact identity is not established.


## Current risk-based verification update — 2026-12-05

This file preserves its original assessment history. Its earlier current-status statements are superseded by the evidence snapshot in [V2.1.1 final campaign update](docs/V2.1.1_FINAL_CAMPAIGN_UPDATE.md) (or V2.1.1_FINAL_CAMPAIGN_UPDATE.md from within docs). That record identifies the current branch and product source, successful hosted CI, bounded desktop/resource run, Windows 11 ARM64 emulation smoke, tested and untested cases, exact candidate hashes, and owner-controlled signing handoff. No 24-hour soak was run or required. Published v2.1.0 and the personal installation remain untouched.
