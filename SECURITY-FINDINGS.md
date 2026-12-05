# Security findings

Severity considers reachability, required access and demonstrated impact. No Critical or High issue was confirmed in the assessed scope.

## EBR-SEC-001 · Low · Update result receiver trusts native message data

- **Affected source.** v2.1.0 `src/app.cpp:1435–1442` posts the update result to its window. At `src/app.cpp:2914`, the handler casts the message parameter to an owning C++ pointer. The shutdown path at `src/app.cpp:2933` also deletes pointers from pending messages.
- **Evidence and impact.** Code inspection confirms that neither consumer establishes that the address originated in the process. Windows window messages can come from other processes subject to desktop and integrity restrictions. Invalid ownership can lead to a local process fault or undefined behavior. The supported impact is exposure to local denial of service within that boundary. Exploitability beyond that, privilege escalation, and a remote route have not been established.
- **Verification.** Follow ownership from the worker through the published source locations above. The window procedure and shutdown path accept the message data directly. The candidate compiled with both consumers removed. Cross-process message injection against the application was not run.
- **Correction.** Keep the result in a mutex-protected per-process slot and use a payload-free window notification. Shutdown clears the slot. The checkpoint timer can retrieve the result if posting fails. The fixed handler only moves an object already held by the process.
- **Release impact.** Installed and portable v2.1.0 share the affected executable. Include the fix in a planned maintenance update. The evidence does not establish a need for an urgent hotfix. [Published app source](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/blob/67d60d33680b43c8c59e2fd86b7fc6c4bab3ac43/src/app.cpp#L2914)

## EBR-SEC-002 · Informational · Update verification and use cross pathname boundaries

- **Affected source.** v2.1.0 `src/update_coordinator.hpp:668–705`, including the final payload hash, setup launch and portable file replacement. The source also checks the staging path and its components in `src/update_client.hpp`.
- **Evidence and impact.** Review shows that the verified object is closed and subsequent operations reopen a pathname. The code uses per-user staging, checks for reparse points, validates the signed manifest again and verifies the resulting application. Those checks do not establish a pinned file identity across each operation. Whether another principal can change the relevant object in the time window depends on effective ACLs, path ownership, and the update route. No unauthorized execution or cross-account access was demonstrated.
- **Verification.** Trace file handles and path arguments across verification and launch. A live race test was not performed. Review storage ACLs and characterize the intended local trust boundary before deciding how to retain identity across launch/replacement.
- **Release impact.** The design applies to v2.1.0. Production changes are contingent on a verified impact or an agreed hardening requirement. [Published coordinator source](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/blob/67d60d33680b43c8c59e2fd86b7fc6c4bab3ac43/src/update_coordinator.hpp#L668)

## EBR-SEC-003 · Informational · Candidate provenance depends on CI records and release digests

- **Affected source.** Production candidate workflow `windows-v2.1.0-production-candidate.yml:143–185`, finalizer workflow and `scripts/build-webview2.cmd`.
- **Evidence and impact.** The public artifact digests match independently downloaded bytes and the frozen candidate provenance. Git-tree comparison established that only the freeze marker distinguishes the tag tree from the build tree. Workflow actions are pinned by SHA and the SDK by digest. The reviewed workflow relies on a hosted runner image and toolchain provisioning. No independent reproducible build or separate artifact attestation was verified in this campaign.
- **Verification.** Compare the Git trees and hashes in the [test results](SECURITY-TEST-RESULTS.md). Rebuild with captured toolchain versions on an independent runner if stronger verification is required.
- **Release impact.** v2.1.0 has documented provenance. No production update is needed for this observation. [Frozen build and qualification](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47396217096)

## Maintenance verification

The assessment build polls the updater mailbox on the scheduler even when the countdown is inactive. A dropped wakeup leaves the result available for the next poll. The hosted diagnostic app intentionally omitted its completion wakeup, reported the real DNS failure, and returned to a responsive state. The subsequent ordinary HTTPS retry also passed. Shutdown clears the mailbox under its lock. The test did not inject a pointer or alter OS protections. [Hosted GUI execution](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/47514939267)

### EBR-SEC-004 · Low · Missing settings owner-draw payload

Full application MSVC analysis identified an unconditional dereference in the settings pane's WM_DRAWITEM handler. The handler previously checked the pointer only in the first branch. Commit `911280f` rejects an absent request before either branch and checks the audio data resource handle before passing it to Windows. The published branch is affected. No cross-process route, elevated impact or exploit was established. Standard Windows messages that carry structures remain a distinct OS-managed interface.

The path identity concern in EBR-SEC-002 remains informational. Static inspection, ACL checks and reparse-point rejection fixtures provide defensive evidence about expected staging paths. No active pathname race or cross-account exploitability was established. Authenticode and publisher-manifest signing remain separate release gates.

## v2.1.1 maintenance candidate

The 2.1.1 follow-up narrowed EBR-SEC-002 by holding the staged file through use. The active pathname and end-to-end installation gate remains open. No new Critical or High finding was confirmed. [Release readiness and evidence](docs/V2.1.1_RELEASE_READINESS.md)

## Candidate re-review — 2026-12-05

No additional Critical or High security finding was confirmed in the cumulative remediation diff. The update-result receiver continues to avoid dereferencing message-supplied pointers, and the updater keeps the verified payload handle open without write/delete sharing while the transaction uses it. The active rename/reparse-point race between verified handle and path-based Windows process launch remains **NOT TESTED**. Same-handle hash repetition and static reparse-root checks are narrower tests; they do not prove pathname identity through execution.

The full updater integration test was not accepted as passing. Its earlier local invocation supplied a v2.1.1 GUI binary where the fixture explicitly requires v1.4.0, and its registry sentinel could not be written under the managed host account. The Make target now uses the prepared v1.4.0 baseline and fails early if that file is absent. A six-assertion static contract test passes, but active updater transactions still require the disposable Windows runner. No message injection, hostile pathname race or production updater operation was run on the personal host.

Signing-tool unit coverage passed 12 tests in the current local suite. These use disposable test keys and do not sign a release. Production Authenticode and owner-controlled manifest signing remain **BLOCKED**; signing status is not evidence of updater signature verification and vice versa.


## Current risk-based verification update — 2026-12-05

This file preserves its original assessment history. Its earlier current-status statements are superseded by the evidence snapshot in [V2.1.1 final campaign update](docs/V2.1.1_FINAL_CAMPAIGN_UPDATE.md) (or V2.1.1_FINAL_CAMPAIGN_UPDATE.md from within docs). That record identifies the current branch and product source, successful hosted CI, bounded desktop/resource run, Windows 11 ARM64 emulation smoke, tested and untested cases, exact candidate hashes, and owner-controlled signing handoff. No 24-hour soak was run or required. Published v2.1.0 and the personal installation remain untouched.
