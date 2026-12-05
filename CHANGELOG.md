# Changelog

## 2.1.1 — Maintenance candidate (unreleased)

- Preserve earlier settings and timer recovery copies, and retry failed settings and history writes.
- Keep update-check results in process-owned state and recover a missed completion notification through the scheduler.
- Refresh a visible countdown if the regular Windows render timer stops delivering ticks, and join the scheduler before releasing its resources.
- Stage setup's required files before committing the application executable last; return a failure when preparation or replacement cannot complete.
- Report a new settings or timer save failure after a successful retry instead of suppressing it for the rest of the session.
- Hold the verified updater payload open without write or delete sharing while the installation transaction uses it.

## 2.1.0 — Live Tray Countdown

- Add three selectable system tray appearances: the exact original icon (the default), a numerical countdown to the next eye break, and a circular progress indicator that retains the eye symbol.
- Base both new appearances and their native tooltips on the existing timer state, including pause, break, schedule, idle and full-screen deferral states.
- Save the appearance in the existing settings file. Missing or invalid values and restored defaults use the original icon; existing settings, history, timer behavior and the corrected automatic updater remain compatible.

## 2.0.7 — Update Verification Release

This version-only maintenance release is intended to verify the automatic updater improvements introduced in v2.0.6. There are no functional changes.

## 2.0.6 — Automatic Updater Fix (in development)

- Keep one update flow active from the release check through the installation handoff.
- Keep update choices, download progress and installation confirmation in native dialogs, with progress also shown in About.

## 2.0.5 — Sidebar Rendering Fix (released)

- Present each main sidebar destination as a complete page with its heading, controls, and selection.

## 2.0.4 — Navigation Responsiveness (released)

- Prepare the selected WebView2 page before revealing it from Overview. Skip duplicate layout when switching between Settings and About.

## 2.0.3 — 4K Rendering & Smooth Scrolling (released)

- Render scrollable Settings, History and Insights, Calendar, About and updater content with the Microsoft Evergreen WebView2 Runtime.
- Retain the native timer and tray integration, settings and history, and signed update verification.

## 2.0.2 — High-DPI Rendering & Smooth Scrolling (released)

- Reflow native controls and refresh DPI-dependent resources when moving between monitors.
- Reuse Direct2D and DirectWrite resources with a native GDI fallback. Render in-app branding as vector geometry at the target size.
- Smooth discrete wheel input and apply continuous input directly across application viewports.
- Reduce redraw during scrolling, resizing and progress updates, and provide higher-resolution NSIS branding.

## 2.0.1 — Premium UI Refinements (released)

- Replace the Overview's plain intelligent-reminder text with explicit, icon-led configuration and active-state rows.
- Compact calendar month navigation and distinguish completed and skipped activity with solid and dashed indicators while retaining counts and date navigation.
- Align the chart legend's skipped/interrupted wording with the hatch pattern actually used to draw those bars.
- Give the About page's application icon a larger, theme-aware presentation.
- Preserve the native Win32/GDI+ architecture, data formats, timer behavior and update trust model.

## 2.0.0 — Fluent UI Modernisation (released)

- Introduce a Fluent-inspired Windows 11 sidebar and Overview with the existing countdown, today's recorded results and intelligent reminder status.
- Restyle Settings, History and insights, Calendar, break reminders, About and update dialogs using shared native appearance and the saved work and break accents.
- Continue using the existing timer, settings and history formats and single-executable update contract.

## v1.6.0 — Statistics and Insights

- Redesigned History with period summaries, a native activity chart, and a keyboard-accessible calendar with daily outcomes.
- Added inclusive custom date ranges and selected-period CSV export.
- Counts, completion rate, and recorded break time use the existing history format. Existing records remain compatible.

## 1.5.0

- Add optional intelligent idle detection that pauses the work timer after a configurable period of input inactivity.
- Add optional full-screen detection that counts viewing time and holds one due reminder, including its alarm, until it can be shown.
- Show idle and deferred states on the Timer page and in the tray. Detection preserves an explicit manual pause.
- Keep both options off by default and preserve existing preferences and break history.

## 1.4.2

- Correct updater dialog theme painting, radio styling, release-note formatting, download size precision and clipped download instructions.
- Show an unambiguous determinate completion state in the independent update coordinator and improve its typography and spacing.
- Preserve update authentication, integrity, installation, recovery, rollback, settings/history and relaunch behavior.

## 1.4.1

- Update the application and Windows package version identities to validate the authenticated in-app upgrade from v1.4.0. Preserve Settings retains settings and history.

## 1.4.0 (2026-11-25)

Added

- Integrated stable-release discovery, in-app download progress, cancellation, SHA-256 validation and installer launch for supported installed and portable Windows x64 copies.
- A themed native update dialog with release notes, current/available versions, Preserve Settings by default, and an explicitly confirmed Clean Install option. History/statistics deletion is a separate unchecked choice.
- Optional daily update checks and background downloads. Both preferences default off, and installation always waits for user confirmation.
- An external per-user update coordinator, durable recovery journal, previous-application/data backups, startup confirmation, and a next-sign-in rollback hook for interrupted future updates.
- SHA-256-verified settings/history and installer-owned-file backups; recovery validates the complete backup set before applying changes, so a corrupted backup is rejected without partially restoring user data.
- Interactive uninstall data retention choices. Silent uninstall keeps settings and history and removes only the transient timer checkpoint.
- Version/asset validation tests, a Windows-only real GitHub release-download smoke tool, and updater architecture/security/acceptance documentation.
- Production automatic updates require a detached ECDSA P-256/SHA-256 signed manifest and reject unsigned or invalid metadata. Test signing roots are isolated from production trust.

Security and initial installation

- The owner-approved v1.4.0 policy makes signed update manifests and production verification mandatory. Authenticode and SignPath are optional for this release; the initial installer may remain unsigned if clearly disclosed.
- The first installer is a manual bootstrap and is not authenticated by the later update manifest. GitHub HTTPS and checksums do not independently authenticate the publisher if the same release channel is compromised. Windows may show unsigned-publisher or SmartScreen warnings.
- Production update key `p256-0aff97759ea95258` is provisioned and embedded. The exact signed v1.4.0 candidate was published and independently verified.

Changed

- Unknown valid legacy settings are retained when settings are saved, and update preferences are stored with the existing settings schema.
- The v1.3.0 to v1.4.0 transition remains a one-time installer upgrade because v1.3.0 contains no integrated installer.
- Asset downloading now fails closed if WinHTTP cannot establish bounded timeouts or disable automatic redirects; failed policy setup leaves no staged payload.

## Verification status

- The production-authenticated seven-file candidate is retained by finalizer run [44875679345](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/44875679345), artifact [14695418078](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/44875679345/artifacts/14695418078). Its source and source archive match commit `491bd2ed29f84f4d434b884fc723144db2d6f294`; the manifest signature was independently verified with Windows CNG and its payload hashes match the exact binaries.
- The real production-key installed update passed 20 assertions in run [44875679345](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/44875679345). The real production-key portable update passed 20 assertions in run [44880169391](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/44880169391), artifact [14697029252](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/44880169391/artifacts/14697029252); both reject test-key metadata and preserve settings/history while relaunching the application.
- Tested code/test head `2ee7935f80f198929fa7ac3be175f1df0160b63f` passed required **Core tests and Windows package** in run [44880169400](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/44880169400). Windows security run [44880169391](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/44880169391) passed 11 CNG assertions, 14 genuine DNS assertions, 10 GUI retry assertions, 25/25 SEC-028 rejection paths and 169 updater assertions, in addition to the production-key portable transaction.
- The final candidate executable completed 110/110 real reminder cycles (264 PASS, 0 FAIL, 0 NOT TESTED) in resource-soak run [44800093361](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/44800093361), artifact [14671214276](https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/actions/runs/44800093361/artifacts/14671214276). The acceptance matrix contains 232 rows: 219 PASS, 0 FAIL, 1 NOT TESTED, 10 BLOCKED, 2 NOT APPLICABLE. UN-009 remains NOT TESTED because the hosted Windows Settings interface was unavailable.
- Authenticode is NotSigned and optional under the approved policy; SignPath is optional. The owner confirms encrypted production-key backup; independent backup restoration was not performed. No private key was used in CI.

## 1.3.0 (feature branch; prepared, not published)

Added

- Independent Work Mode and Break Mode accent colours under Settings → General → Appearance. **Choose Colour...** opens the native Windows `ChooseColorW` dialog with full colour selection, RGB entry, basic colours and a reusable custom-colour palette.
- The picker custom-colour palette is saved with the existing settings and restored after restart. The final pre-release workflow records isolated Windows High Contrast, installer upgrade, and long resource-soak results before publication approval.
- Live accent updates for the timer ring, primary action, active navigation, status text and break reminder. Choices are saved in the existing settings file; older settings without colour entries retain the familiar blue and teal/green defaults.
- **Reset to Default Colours**, which clears only the accent overrides and leaves the theme, timer and other preferences intact.

Accessibility

- Custom button text uses a contrasting black or white foreground. Low-contrast status text is adjusted for readability while the saved RGB value stays unchanged.
- High Contrast Dark, High Contrast Light and Windows Forced Colors override decorative custom accents while preserving saved choices. The optional distinct-break-colour setting remains in effect in normal themes.

Verification

- The isolated Windows GUI suite automates the real native colour dialog, checks RGB persistence and cancel behavior, samples actual work/break timer-ring pixels, and exercises repeated dialogs with USER/GDI/handle/memory trend checks. See `docs/VERIFICATION.md` for the prepared build results.

## 1.2.1 (unpublished hotfix candidate)

Fixed

- Prevented the break reminder's initial resize from positioning child controls before they are created, stopping Windows USER-object growth across repeated reminders and improving long-running stability.

## 1.2.0 (prepared from the published v1.1.0 release)

Added

- **Selectable themes** in Settings: Dark, Light, High Contrast Dark, High Contrast Light and Follow Windows Theme. New installations default to Dark, existing saved choices remain intact, and theme changes apply immediately and persist. Windows Forced Colors, keyboard focus and reduced-motion settings are respected.
- **Distinct eye-break styling**: work uses the familiar blue accent; breaks use a calming teal/green accent, the clear “Taking an eye break” status and a “Break time remaining” countdown caption. The optional distinction can be disabled in normal themes; high contrast always differentiates work from break.
- **Check for Updates** in Settings → About. A background HTTPS request checks only the official public Eye Break Reminder GitHub Releases API, compares semantic versions and stable releases, reports network/API failures, and opens the official release page without downloading or executing binaries.
- Deterministic release-response tests and an isolated Windows GUI test build with its own test-data directory, accelerated clock and optional response fixture.

Changed

- The Timer status is centered over the countdown circle at every window size and DPI. Minimum sizing and footer measurement keep the controls and two-line reminder area from overlapping at larger text sizes.
- The Timer footer keeps the 20-20-20 reminder and dynamic schedule summary, and removes the redundant explanatory sentence.
- The Source ZIP includes the public Windows validation workflow and excludes linked-worktree `.git` metadata that could disclose a local machine path.

## 1.1.0 (published 2026-11-06)

This release added the operating schedule described below. It is the source baseline for v1.2.0.

Added

- **Operating schedule** (Settings → Schedule): choose the days and hours in which automatic eye-break reminders run. Each weekday can be switched on or off and can have up to three periods in 24-hour local time, including periods that continue past midnight (they belong to the day they start on, also when the next day is off) and 00:00–24:00 for a whole day. Overlapping or touching periods count as one. Quick setup offers Weekdays 09:00–17:00 and Every day 09:00–17:00. The schedule is **off by default** and existing installations keep their current behaviour after upgrading.
- Outside operating hours the countdown is on hold: no automatic break, alarm, repeated alarm, completion alarm or notification occurs and nothing is queued. An automatic break or snooze still open when a period ends is closed without a history record. When a period begins after a gap, a full work interval starts; the first reminder never comes immediately.
- Manual Pause stays separate from scheduled inactivity: a paused timer stays paused, with its remaining time, across the end and start of operating hours, and Resume outside hours does not override the schedule. Take a break now still works outside hours, without alarm, snooze or completion alarm, and does not start a reminder cycle.
- Sleep, lock and restart recovery take the schedule into account: time outside operating hours is never counted, and crossing a boundary while away resumes with a fresh interval (or stays on hold) instead of reminding at once. Daylight-saving changes, clock changes and time-zone changes are applied at once.
- The Timer page and tray tooltip show "Outside scheduled hours" with the next start, distinct from "Paused"; the countdown caption reads "On hold". The Schedule section shows the current state and the next end or start.
- Schedule time fields have full accessible names for screen readers (for example "Monday, period 1, start time, 24-hour"). Invalid times are not saved; a tip explains why.

Changed

- Settings sections are now Intervals, Schedule, Alarm, Reminders, General and About.
- "Reset all settings" also restores the default (disabled) schedule.
- The Timer status line ends with an ellipsis instead of being clipped when it is too long for the window.
- The Timer progress ring now shows its full circular track and clockwise progress over 360 degrees. It starts at 12 o'clock, advances clockwise around the circumference and draws 100% as a closed ellipse.

Fixed

- Timer countdown, caption and state controls no longer depend on a null brush and transparent-text background to blend over the progress ring. They remain accessible native `STATIC` controls and receive active Light, Dark or High Contrast background and text colors. The countdown stays within the ring track; the caption uses a full-width row above the ring so it remains readable at enlarged text sizes. The parent draws the ring once from the same cached timer presentation used for the controls' text.
- The Timer display no longer restarts its 250 ms render timer on every `WM_SIZE`. During interactive resizing, the existing deadline worker coalesces visual refresh requests at the configured render cadence; the UI thread reads the engine snapshot and paints it, while countdown deadlines and QueryPerformanceCounter timing are unchanged.
- The Source ZIP no longer includes the compiled test program when it is built on Windows (`tests/core-tests.exe`; the packaging script only excluded the Linux name). Other build outputs, local tool folders and signing-key files listed in `.gitignore` are excluded as well, and `scripts/verify.py` now fails if the Source ZIP contains such files or lacks any source, test, script, installer, asset or documentation file. The installer and portable ZIP are unchanged.
- Time fields in Settings no longer go blank when the page scrolls. After scrolling Settings → Schedule with the mouse wheel, the scroll bar or keyboard focus, the From and to boxes kept their values but showed empty boxes until they were focused. The fields' frame painting also covered the text area, and scrolling repaints only the frame of each moved field. The frame is now painted around the text area. The same frame code is used by the Intervals number fields; in 1.0.6 those never scroll, so the problem did not show there.

Also

- The schedule is stored in `settings.ini` as integer lines that version 1.0.6 skips, so downgrading keeps the file readable; `timer.dat` is unchanged. Core tests now cover the schedule model, the countdown, recovery and persistence, and the new Schedule layout. Verification and its limits are recorded in `docs/VERIFICATION.md`.

## 1.0.6

Changed

- Settings has a redesigned layout. The top-level tabs (Timer, History, Settings) and the section buttons (Intervals, Alarm, Reminders, General, About) are now visibly different levels: the tabs form a bar with an accent underline on the selected tab, and the section buttons are smaller, quieter segments that wrap onto a second row instead of being clipped.
- The tab bar, section buttons, page heading, form, History list and divider share one centred column (at most 640 logical px wide), so they line up on the same left and right edges at every window size. The Settings scroll bar sits inside that column, at the right edge of the content, instead of at the far edge of the window.
- Settings forms use a shared grid: a caption sits beside its field when the column is wide enough and above it when it is not, fields run to the same right edge, and spacing is more consistent between headings, hints, checkboxes and buttons.
- The alarm dropdown and number fields use dark styling that matches the rest of the page. The volume slider is redrawn as a thin track with a round thumb and has a percentage readout aligned to the right edge.
- "Preview alarm" is the main action and "Stop preview" sits beside it; Stop is enabled only while a sound is playing.
- Layout calculations use the window's DPI and the Windows text-size setting more consistently, so the page reflows at larger scales and text sizes instead of overlapping.

Fixed

- Stale or ghosted pixels while resizing the window (a duplicated tab, fragments of the timer ring, split text, leftover button edges) no longer remain. The main and Settings windows now repaint when their size changes, and controls are repositioned in one batch that repaints them completely, instead of moving old pixels along with them. Scrolling keeps its cheaper repaint.
- Dropdown, scrolling and focus behaviour from 1.0.5 is preserved in the new layout: dropdown lists use their real height, the mouse wheel over a closed dropdown scrolls the page, and keyboard focus stays within the visible section.

Also

- Added core tests for the new layout geometry (the shared column, tab and section rows, and form placement across DPI scales and window widths); 5807 core assertions in total. Release verification and its limits are recorded in `docs/VERIFICATION.md`.

## 1.0.5

- Settings are grouped into five sections (Intervals, Alarm, Reminders, General, About) chosen from a row of buttons above the page, so far less scrolling is needed. Each section scrolls on its own when the window is small, and Tab, arrow keys and the scroll position stay inside the visible section.
- Dropdowns no longer carry 220 px of hidden window height. They use their real height and ask Windows for eight visible rows, which removes an invisible area that overlapped the controls below. The mouse wheel scrolls the page over a closed dropdown instead of changing its value, and still scrolls the list while it is open.
- Long push-button captions end in an ellipsis instead of being clipped at large text sizes.
- Layout was re-checked at 100% and 150% scaling.

## 1.0.4

- Smoother scrolling in Settings, History and the break window. Mouse wheel and high-resolution wheel or trackpad input accumulate instead of being dropped, and a short ease-out animation follows the pointer. New input moves the target immediately, so nothing is queued after you stop. Windows' "lines per wheel notch" setting is honoured, and the animation is skipped when Windows animations are turned off.
- Settings controls move in one batch instead of one repaint each, and the wheel works wherever the pointer is over the page, whichever control has keyboard focus. Resizing, DPI changes and text-size changes keep the scroll position and scroll bar inside the content, so no blank area is left behind. Keyboard focus only scrolls the page when focus actually moves, so the page no longer snaps back to a focused control you have scrolled away from.
- History scrolls row by row (a native list view limit) with the same accumulation and easing.
- The selected alarm now also plays once when a break reaches zero on its own, including while the window is minimized or hidden in the tray. It uses the existing sound, volume and alarm on/off setting. Skipping, "I'm back", snoozing, resetting, pausing, and recovery after sleep, lock or restart do not play it.
- Added core tests for the completion event and the scrolling model (94 assertions in total).

## 1.0.3

- Fresh installation and uninstall discard the previous timer checkpoint. Direct upgrades retain it; preferences and history are kept.
- Disabling resume-on-reopen starts a fresh timer without a corrupt-data warning.
- Rounded action buttons, clearer selected navigation, themed checkboxes, softer light/dark colors and more compact Settings spacing.
- Added source layout, version management, contribution and manual release documentation. No GitHub Actions build is required.

## 1.0.2

- Tray context menu uses a separate foreground owner and positions above the icon to avoid the hidden-icons flyout.
- Opening Settings from the tray keeps Settings in front during a break.

## 1.0.1

- Made Settings child controls visible.
- Corrected number-field/spin-control layout and clipped pane background painting.

## 1.0.0

- Native C++17/Win32 Windows x64 application, cross-compiled on Linux.
- Timer, pause/reset, breaks, snooze, alarms, tray integration, local history and settings.
- Per-user Windows installer, portable executable and Linux core/binary verification.

All releases are unsigned. Compilation and Linux tests do not substitute for Windows runtime testing; see `docs/VERIFICATION.md`.
