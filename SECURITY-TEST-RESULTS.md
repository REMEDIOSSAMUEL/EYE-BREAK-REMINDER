# Security test results

**Assessment date** 2026-12-05. **Branch** `security/v2.1.0-assessment`. The local candidate build source is `e641c7f5880730980cd9f60bcc2a01097039616d`. PASS and FAIL refer to observed results. BLOCKED identifies a missing prerequisite. NOT TESTED identifies a scenario outside the executed coverage.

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
