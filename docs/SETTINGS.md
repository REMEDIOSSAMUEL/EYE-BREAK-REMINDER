# Settings

## Themes

Open **Settings → General** and choose **Follow Windows Theme**, **Light**, **Dark**, **High Contrast Dark**, or **High Contrast Light** under **Appearance**. Theme changes apply immediately and are saved.

## System tray appearance

In **Settings → General → Appearance**, choose **Original icon (Default)**, **Numerical countdown**, or **Circular progress indicator**. The original artwork stays unchanged and is the default for new and existing settings. Numerical countdown shows rounded-up minutes until the next break; Circular progress retains the eye symbol and follows the current timer interval. Both use the existing timer state and provide state-specific native tooltips. The preference is saved immediately in the existing settings file. Windows decides whether the icon appears directly in the notification area or in the hidden-icons menu.

## Work and break accents

Choose **Choose Colour...** beside **Work Mode colour** or **Break Mode colour**. This opens the native Windows `ChooseColorW` dialog, including basic colours, custom colours, full colour selection, and Red/Green/Blue entry. The swatch displays the selected hexadecimal RGB value.

Work and break colours are independent. In normal themes, the Work Mode colour is used during work. During a break, the Break Mode colour is used when **Use a distinct accent during eye breaks** is enabled; otherwise the Work Mode colour is used for both states. The break status continues to read **Taking an eye break**.

The normal Dark theme defaults are Work `#60A5FA` and Break `#2DD4BF`. The Light theme uses its existing blue and teal accents (`#1D4ED8` and `#0F766E`). High-contrast themes use their accessible palette. With **Follow Windows Theme**, the defaults follow the selected Windows light/dark appearance.

Pressing **OK** applies and saves the choice immediately. Pressing **Cancel** discards the dialog's pending selection. Neither action resets or pauses the timer. Saved colours and the picker's custom-colour palette remain when the theme changes or the application restarts. High contrast and Windows Forced Colors temporarily take priority while keeping custom preferences saved.

## Intelligent reminders

Open **Settings → Reminders**. Both detection options start off and can be enabled independently. **Pause after inactivity** defaults to two minutes and offers 1, 2, 3, 5, 10 and 15 minutes.

**Intelligent idle detection** uses the Windows last-input time for the running session. The initial inactivity grace period counts as work. As soon as an observation reaches the threshold, the timer preserves the remaining time calculated at that boundary. On return, the same countdown resumes from the next activity observation once other holds clear. Changing the threshold or enabling idle detection applies the new rule from the change. A brief input query failure retains the last reliable age for up to 1.5 seconds. A longer failure lets ordinary reminders resume. Input inactivity alone can also describe someone reading or watching in an ordinary window.

**Full-screen application detection** considers the foreground window and its monitor. A recognized full-screen window counts towards work time even past the input-idle threshold. After a reminder becomes due its window, notification and alarm wait. Full-screen exit is checked again after a short pause to allow for foreground transitions. If Windows still reports inactivity on exit, the timer pauses or keeps the single reminder pending. Manual pause, the operating schedule, and lock or sleep continue to govern delivery. **Take a break now** is an explicit action. An already-started break follows the usual break rules.

When countdown restoration is enabled, a checkpoint saved during idle preserves the countdown without charging closed time. A deferred reminder can survive an ordinary relaunch for up to 24 hours from the original due time. The app checks the environment again before delivery. Other checkpoints follow the ordinary restart rules. A manual downgrade to an older build may start a fresh countdown if the last checkpoint was written during idle or deferral. Settings and history have independent storage.

Some full-screen modes have no matching foreground Win32 window or retain a decorated frame. Windows reports the last input for the current session and individual device behavior can vary. See [Windows input-idle behavior](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getlastinputinfo) and [visible window bounds](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getwindowrect).

## Updates

Open **Settings → About** to see the installed version, last successful check, and **Check for Updates**. The manual check contacts only the public latest-stable-release endpoint for the official Eye Break Reminder GitHub repository. It uses HTTPS and sends no account credentials or settings.

**Automatically check for updates** and **Automatically download updates** both default off. When enabled, checks run at most once per day. Automatic downloads still show progress and can be cancelled; installation always asks first. An update prompt is deferred while an eye break is active.

The update dialog shows the installed and available versions, release notes and known download size. **Preserve my settings (Recommended)** is the default. **Clean install — reset previous settings** requires a second confirmation. The separate, unchecked **Also delete existing history and statistics** choice controls history deletion. See [Updater architecture](V1.4.0_UPDATER_ARCHITECTURE.md) for storage paths and failure recovery.

## Reset

**Reset to Default Colours** clears the two custom accent overrides and restores the selected theme's built-in accents. It does not change the theme, timer intervals or state, alarm, operating schedule, history, startup, notification, or other settings. The defaults update with later theme changes.

## Compatibility and saved values

Colours are stored as 24-bit `RRGGBB` values in the existing settings file, with separate enabled flags for the Work Mode and Break Mode overrides. Older files that lack these entries use the theme's built-in colours. An invalid or out-of-range colour disables only the affected override and safely uses its default; unrelated settings continue to load.
