# Eye Break Reminder 2.1.1 — Windows 11 x64

A C++17 desktop eye-break utility with native Windows timer, tray and dialog integration. Microsoft Evergreen WebView2 renders the embedded Settings, History, Calendar, About and updater content.

## Install or run

**Installer:** double-click `EyeBreakReminder-Setup-x64.exe`. It installs for your current Windows account, creates a Start Menu entry, offers a desktop shortcut and registers in Installed Apps. No administrator permission is requested. Uninstall through Windows Settings → Apps → Installed apps. Normal upgrades preserve settings and history. Interactive uninstall asks whether to keep or remove them; silent uninstall keeps both. Uninstall ends the countdown and removes startup registration owned by this installation. A fresh reinstall starts a full work interval.

**Portable:** extract `EyeBreakReminder-Portable-x64.zip` and double-click `EyeBreakReminder.exe`. You can also use the separately supplied `EyeBreakReminder.exe` directly: its icon and five sounds are embedded. No compiler or SDK is needed to run it. Only Windows 11 on a native x64 operating system is supported.

**Runtime prerequisite:** install the Microsoft Evergreen WebView2 Runtime if Windows does not already provide it. The application or installer opens the official Microsoft download page on request. Use the x64 Evergreen Standalone Installer for offline installation.

**Windows signing:** production updates use signed update metadata. The installer and executable may be Authenticode unsigned. Windows can show publisher or SmartScreen warnings; this project does not change or bypass Windows security. The initial installer is a manual bootstrap and is not authenticated by the updater manifest. GitHub HTTPS and a checksum do not independently authenticate the publisher if the repository or release channel is compromised.

**Automatic update trust:** after a trusted initial installation, production updates for clients starting with v1.4.0 must include an ECDSA P-256/SHA-256 signed manifest verified by the public key embedded in the application. The manifest binds each supported update payload to its identity, version, architecture, size and SHA-256 digest. Missing or invalid signatures are rejected with no unsigned-update fallback. This signature does not Authenticode-sign the initial installer or remove Windows warnings.

## Controls

The default schedule is 20 minutes of work followed by 20 seconds looking roughly 20 feet / 6 metres away. Use Pause/Resume, Reset and Take a break now. The break window offers I'm back, Skip and snooze for 1, 3 or 5 minutes. A completed countdown automatically begins new work. Closing a break or Escape records a skip. Snooze is not counted as completed or skipped. Duration changes take effect in the next cycle; Reset applies the new work interval immediately.

Timer, History and Settings are available through native navigation buttons. Ctrl+R resets; Ctrl+Shift+B starts a break; Ctrl+comma opens Settings. Standard Tab/Shift+Tab, Enter, Space and native arrow-key behaviour apply. Timer and break text use native controls for accessibility. Settings and History use WebView2 controls with keyboard navigation and accessible labels. Settings are split into Intervals, Schedule, Alarm, Reminders, General and About.

Closing/minimizing hides the main window to the tray by default. First close explains this. Left-click opens; right-click provides timer, alarm, settings and Exit commands. Exit stops the process. If the tray is unavailable, the main window stays accessible. Startup at sign-in is explicitly opt-in and can be disabled in Settings. Disable startup before moving/deleting a portable executable.

Normal break windows are the default. Compact and explicitly selected fullscreen modes can use the active, primary or selected display. A disconnected selection falls back to the primary display. The app requests attention once per break and does not keep itself topmost. Shell notifications provide click-to-open when hidden/minimized, with no duplicate notification sound; Windows may suppress them. They are not actionable toast notifications and do not promise Notification Center persistence.

Alarm choices are Gentle, Bell, Chime, Clear and Soft. Volume scales this app's PCM samples, leaving global Windows volume alone. Preview and Stop preview are provided. Optional repeat lasts until the break ends or is acknowledged; pause also stops the sound. The same alarm plays once more when a break runs to zero by itself, also while the app is hidden in the tray; skipping, acknowledging early, snoozing, resetting, pausing, and recovery after sleep, lock or restart do not play it, and turning the alarm off silences both. Audio uses the default Windows output.

Open Settings → General → Appearance to choose **Dark**, **Light**, **High Contrast Dark**, **High Contrast Light**, or **Follow Windows Theme**. New installations use Dark; saved theme choices are kept when upgrading. Theme changes apply immediately and are saved. High contrast uses black/white or white/black surfaces, bright focus indicators and separate work/break accents; the palette targets at least 4.5:1 text contrast and 3:1 indicator contrast. The app also follows Windows Forced Colors when that accessibility setting is enabled. Focus remains visible to keyboard users, and timer rendering slows when Windows reduced-motion is enabled.

Appearance now also has independent **Work Mode colour** and **Break Mode colour** controls. Choose Colour opens the standard Windows colour dialog with basic/custom colours and RGB fields. A chosen colour updates the interface immediately and is saved. The defaults are the existing blue work accent and teal/green break accent; **Reset to Default Colours** restores the theme defaults without resetting the timer or other settings. Cancel leaves the current choice unchanged. Older settings files load with the existing defaults. See [Settings](docs/SETTINGS.md) and [Accessibility](docs/ACCESSIBILITY.md).

During work the timer uses the familiar blue accent and says **Running**. During an eye break, the status reads **Taking an eye break** and the progress ring and primary action use the selected break accent. Settings → General can turn off the distinct break accent in normal themes; work colour is then used for both states. High contrast themes and Windows Forced Colors take priority over custom colours without deleting saved preferences. Pause, snooze and scheduled hold have separate status labels. The timer information below the controls keeps the 20-20-20 reminder and a dynamic schedule summary.

Settings → About includes **Check for Updates**, **Automatically check for updates**, and **Automatically download updates**. The optional automatic checks run at most daily; downloads and installation are always explained to and confirmed by the user. An available stable release opens a native themed dialog with release notes, versions, size, Preserve Settings (selected by default), and Clean Install. Downloads stream over HTTPS with Windows certificate validation, progress, cancellation, strict GitHub asset URL checks and SHA-256 verification. A separate per-user coordinator waits for the app to close before invoking the existing NSIS installer; portable copies replace only their executable. Recovery backups and a next-sign-in recovery entry protect interrupted installs. See the [updater architecture](docs/V1.4.0_UPDATER_ARCHITECTURE.md), [security model](docs/V1.4.0_UPDATE_SECURITY.md), [update guide](docs/UPDATES.md), and [installer behavior](docs/INSTALLER.md).

**v1.5.0** adds optional idle and full-screen detection in **Settings → Reminders**. The [release notes](docs/V1.5.0_RELEASE_NOTES.md) describe the timing and the [v1.4.2 release notes](docs/V1.4.2_RELEASE_NOTES.md) cover the preceding visual fixes.

The published v1.3.0 build only links to the release page, so its one-time upgrade to v1.4.0 still requires downloading and running the v1.4.0 setup file. After v1.4.0 is installed, future supported releases can be installed in the app.

## Intelligent reminders

Both options in **Settings → Reminders → Intelligent reminders** default off on a fresh installation and on upgrade. Enable either one independently.

- **Intelligent idle detection** pauses after 1, 2, 3, 5, 10 or 15 minutes of Windows session input inactivity. The default is two minutes. The grace period counts as work. At the threshold the remaining time freezes. Activity resumes that interval when any manual pause or schedule hold has cleared. Input inactivity is a proxy for being away from the screen.
- **Full-screen application detection** looks at the foreground window on its own monitor. Work time keeps counting during recognized full-screen use, even without recent input. A due reminder and its alarm wait until full-screen use ends and any idle, manual-pause or scheduling condition clears. The app holds one reminder. An active break continues under its usual rules.

Deferring a reminder or pausing for inactivity does not create a history record. Some display modes provide no eligible foreground Win32 window. See [settings and timing details](docs/SETTINGS.md#intelligent-reminders).

## Operating schedule

Added in the published v1.1.0 release.

The operating schedule limits automatic eye-break reminders to the days and hours you choose, for example Monday to Friday 09:00–17:00, Saturday 10:00–14:00 and Sunday off. It is **off by default**, including after upgrading, and while it is off the app behaves exactly as before.

**Setting it up:** open Settings → Schedule and tick **Enable operating schedule**. Under Weekly hours, tick each day that should have reminders and type its hours in 24-hour local time (`09:00`, `17:30`; `9`, `930` and `9.30` are also understood). A day can have up to three periods: **Add period** appends one and **Remove** deletes one. Quick setup offers *Weekdays 09:00–17:00* and *Every day 09:00–17:00*; both ask before replacing the hours you have. An unticked day keeps its hours (greyed out) so you can switch it back on later. The initial hours are Monday to Friday 09:00–17:00, and they are not active until you enable the schedule. An invalid time (such as `25:00`) or a period with equal start and end is not saved: the field returns to its stored value and a tip explains why. The Status line shows whether reminders are active now and when the hours next end or begin.

**Periods:** a start time is included and an end time is excluded, so 09:00–17:00 is active from 09:00:00 until just before 17:00:00. A period that ends earlier than it starts continues past midnight and belongs to the day it starts on: Monday 22:00–02:00 runs until 02:00 on Tuesday, even if Tuesday is unticked, and Sunday 22:00–02:00 continues into Monday. Use 00:00 to 24:00 for a whole day; 00:00 to 00:00 is rejected rather than read as a whole day. Overlapping or touching periods (09:00–12:00 and 12:00–17:00, or Monday 18:00–24:00 and Tuesday 00:00–05:00) count as one continuous period.

**Outside operating hours** the work countdown stands still and shows *On hold*, and the Timer page and tray tooltip say *Outside scheduled hours* together with the next start. No automatic break, alarm, repeated alarm, completion alarm or notification occurs, and missed reminders are not queued. When a period ends, an automatic break or snooze in progress is closed and its sound and notification are cleared; it is **not** recorded as completed or skipped. Breaks completed or skipped earlier stay in history. Pause/Resume, Reset, Settings, History and alarm preview remain available. **Take a break now** still starts a break you ask for, without the alarm, without snooze buttons and without a completion alarm; it is recorded as usual and does not start a reminder cycle. A break you started yourself before the end of a period may run to its end.

**When a period begins** after time outside the schedule, a fresh full work interval normally starts. A reminder already deferred by Intelligent reminders remains pending and can be shown once its other conditions clear.

**Pause:** a manual pause is separate from scheduled inactivity. A timer you paused stays paused, with its remaining time, through the end and the next start of operating hours. Resume outside operating hours does not override the schedule: the countdown stays on hold until the next period, which then begins with a fresh interval. With the schedule off, Pause behaves as before.

**The app must be running** (in a window or in the tray) for the schedule to apply. The schedule never starts the app; use *Start with Windows* for that. No Windows service or scheduled task is created.

**Sleep, restart and clock changes:** the schedule uses the Windows time zone and its daylight-saving rules. It is rechecked at every boundary, when Windows reports a time or time-zone change, and at least once a minute. Across a closed period, ordinary work restarts with a fresh interval, and a manual pause or an eligible deferred reminder is kept. Changing the clock or time zone takes effect at once. When clocks go forward, a period starting in the skipped hour begins when the clock jumps. When clocks go back, the repeated hour is evaluated as the clock shows it.

## Timing, recovery and data

Countdowns use QueryPerformanceCounter through a testable elapsed-time engine. A worker waits on events/deadlines, independently of GUI rendering. Visible running timers refresh four times per second, or once per second with reduced motion; hidden/paused timers do not render. Timer state is checkpointed every 30 seconds and at transitions.

Sleep counts as elapsed work. Wake produces at most one fresh reminder if work expired. A break that expires during sleep is skipped and fresh work begins. Lock pauses by default; when disabled, lock time counts as elapsed work. Nested lock/sleep respects lock pause. Paused timers remain paused. When “Resume countdown when reopening the app” is enabled, closing and reopening restores valid work/snooze state, deducts downtime, and restores paused work; stale state or an interrupted break becomes fresh work without an immediate startup alarm. Boundary/restart time uses clamped wall-time differences, so clock changes during downtime can affect recovery; ordinary countdowns are monotonic.

The rules above apply inside operating hours or with the operating schedule off; across a scheduled boundary the operating-schedule rules take precedence.

Data stays in `%LOCALAPPDATA%\EyeBreakReminder`: `settings.ini`, `timer.dat` and `history.dat`. The operating schedule is stored in `settings.ini` as integer lines that earlier versions ignore: `schedule=0|1`, `scheduleMonday=0|1` (one per day, Monday to Sunday) and `scheduleMonday1=HHMMHHMM` for periods 1 to 3 (for example `09001700`; `2400` is midnight at the end of the day). Files without these lines load with the schedule off and the default hours. An invalid schedule line is treated like any other corrupt setting. Writes use flushed temporary files and replacement. Corrupt settings and checkpoint files are quarantined with `.corrupt`; a native message explains recovery. History retains the latest 10,000 records. Open History for the Statistics and Insights dashboard, activity chart, calendar and CSV export. See [Statistics and Insights](docs/STATISTICS_AND_INSIGHTS.md) for how results and unavailable history are handled. Clear history and Reset all settings require confirmation. Delete the data folder after quitting if you want to remove personal data completely. Earlier WinUI `.json` files are preserved but are not read by this version.

## Source layout

| Path | Purpose |
|---|---|
| `src/` | Windows UI/integration and shared timer engine |
| `assets/` | Embedded app icon and five alarm sounds |
| `installer/` | Per-user NSIS installer and uninstaller |
| `tests/` | Timer/recovery/serialization tests executable on Linux |
| `scripts/` | Asset generation, version update, packaging and binary verification |
| `docs/` | Privacy, verification, Windows test checklist and release instructions |
| `release/` | Generated downloads, excluded from Git |

See [CHANGELOG.md](CHANGELOG.md) for releases and [CONTRIBUTING.md](CONTRIBUTING.md) for development and commit attribution.

## Build and test

The WebView2 release package builds on Windows with MSVC x64, NSIS x86 and the official Microsoft WebView2 SDK 1.0.4370.26. Set `EBR_WEBVIEW2_SDK_NATIVE` to the extracted SDK `build/native` directory, `EBR_WEBVIEW2_MAKENSIS` to `makensis.exe` and `EBR_WEBVIEW2_OUTPUT` to the desired output directory.

```powershell
./scripts/build-webview2.cmd package
python scripts/package.py --webview2 --release-dir $env:EBR_WEBVIEW2_OUTPUT
python scripts/verify.py --webview2 --release-dir $env:EBR_WEBVIEW2_OUTPUT
```

Run `make test` with a C++17 compiler and Python for the Core and metadata checks. On Windows MSYS2 MINGW64, `make updater-windows-test` runs isolated updater fixtures. Production installer and upgrade acceptance run in a disposable Windows profile.

Produced files: `EyeBreakReminder.exe`, `EyeBreakReminder-Setup-x64.exe`, `EyeBreakReminder-Portable-x64.zip`, `EyeBreakReminder-Source.zip`, `EyeBreakReminder-SHA256.txt`.

NSIS uses its standard **32-bit GUI installer bootstrap**, restricted to native Windows 11 x64; it installs the verified **64-bit application**. No 32-bit or ARM64 app is built. The installer filename describes its supported target, not the bootstrap PE architecture.

For a legitimate signing certificate, sign the app before installer packaging, then sign the finished installer using your certificate and a trusted RFC3161 timestamp service (for example Windows SDK `signtool sign /sha1 THUMBPRINT /fd SHA256 /tr TIMESTAMP_URL /td SHA256 FILE`). Verify with `signtool verify /pa /all FILE` and regenerate the hashes after signing. Configure NSIS `!uninstfinalize` with your legitimate signer if a signed uninstaller is required. The downloadable build is unsigned. The repository owner has not yet selected a source license; no publisher/copyright identity is invented. GCC/MinGW runtime and NSIS notices are bundled in `docs/THIRD-PARTY-LICENSES.txt`.

## Verification boundary

The executable and installer are compiled with MSVC and NSIS, with native core tests and binary/resource checks. Windows GUI, custom-colour and package results are recorded in `docs/VERIFICATION.md`; repeatable manual and automated checks are listed in `docs/WINDOWS-TESTING.md`. Settings and contrast behavior are described in [Settings](docs/SETTINGS.md) and [Accessibility](docs/ACCESSIBILITY.md). The optional `make gui-test` build uses a separate `test-data` directory beside the test executable and a 10x monotonic clock; it does not use the installed app's data folder. A test-only response file can supply deterministic release-check results. Successful compilation alone does not establish runtime correctness; see the verification record for what was actually run.

The v1.4.0 feature branch adds a Windows updater acceptance workflow and a real GitHub API/download smoke check. Installer and data-deletion tests run only in the hosted disposable Windows profile. If a hosted runner does not expose an interactive desktop, GUI-only checks are recorded as **NOT TESTED**. The final v1.4 results belong in `docs/V1.4.0_FINAL_PRE_RELEASE_VERIFICATION.md`; compilation and fixture tests do not substitute for real updater transactions.

## Publishing releases

Build and verify the WebView2 package using the commands above. Publish the reviewed, signed release set after owner approval. Do not commit generated binaries or signing keys to the source tree. The manual process in [docs/RELEASING.md](docs/RELEASING.md) does not use GitHub Actions minutes. Repository owner approval is needed before selecting a source license.
