param(
  [Parameter(Mandatory)][string]$ExecutablePath,
  [Parameter(Mandatory)][string]$EvidenceDirectory,
  [ValidateRange(5,110)][int]$ReminderCycles = 6,
  [ValidateRange(2,12)][int]$IdleCycles = 2,
  [ValidateSet('1.5.0','1.6.0','2.0.0','2.0.1','2.0.2','2.1.0')][string]$ExpectedVersion = '1.5.0',
  [switch]$Baseline
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or
    $env:RUNNER_OS -cne 'Windows' -or -not [Environment]::UserInteractive) {
  throw 'Run this acceptance test only in an interactive disposable GitHub-hosted Windows runner.'
}
$runnerTemp = [IO.Path]::GetFullPath($env:RUNNER_TEMP).TrimEnd('\') + '\'
$evidence = [IO.Path]::GetFullPath($EvidenceDirectory)
if (-not $evidence.StartsWith($runnerTemp, [StringComparison]::OrdinalIgnoreCase)) {
  throw 'Evidence must be written under RUNNER_TEMP.'
}
$exe = (Resolve-Path -LiteralPath $ExecutablePath).Path
$expectedVersion = if ($Baseline) { '1.4.2' } else { $ExpectedVersion }
if ((Get-Item -LiteralPath $exe).VersionInfo.ProductVersion -cne $expectedVersion) {
  throw "Expected Eye Break Reminder $expectedVersion at $exe."
}
$digest = (Get-FileHash -LiteralPath $exe).Hash.ToLowerInvariant()
$profile = Join-Path ([Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData)) 'EyeBreakReminder'
if ((Test-Path -LiteralPath $profile) -or (Get-Process -Name EyeBreakReminder -ErrorAction SilentlyContinue)) {
  throw 'An existing Eye Break Reminder process or profile was found.'
}
Add-Type -Path (Join-Path $PSScriptRoot 'windows_intelligent_reminders_fixture.cs')
Add-Type -AssemblyName System.Drawing
$null = New-Item -ItemType Directory -Path $evidence
$null = New-Item -ItemType Directory -Path $profile
$timerPath = Join-Path $profile 'timer.dat'
$settingsPath = Join-Path $profile 'settings.ini'
$historyPath = Join-Path $profile 'history.dat'
$utf8 = [Text.UTF8Encoding]::new($false)
$events = [Collections.Generic.List[object]]::new()
$visualFailures = [Collections.Generic.List[object]]::new()
$samples = [Collections.Generic.List[object]]::new()
$captures = [Collections.Generic.List[object]]::new()
$runClock = [Diagnostics.Stopwatch]::StartNew()
$script:app = $null
$script:main = [IntPtr]::Zero
$script:fixture = [IntPtr]::Zero
$script:resourceMode = ''
$mainClass = 'EyeBreakReminder.Native'
$breakClass = 'EyeBreakReminder.Break'
$exitMessage = [EbrReminderFixture]::RegisterWindowMessageW('EyeBreakReminder.Exit.Native.1')
$idleLabel = '^Paused.*inactive'
$deferredLabel = '^Deferred.*full.screen'
$inactiveReminder = '^Pending.*inactive'

function Check([bool]$Condition, [string]$Name, $Details = $null) {
  $events.Add([pscustomobject]@{Name=$Name; Pass=$Condition; Details=$Details})
  if (-not $Condition) { throw "Acceptance failed: $Name ($Details)." }
  Write-Host "PASS $Name"
}

function Wait-For([scriptblock]$Condition, [int]$Seconds, [string]$Name) {
  $clock = [Diagnostics.Stopwatch]::StartNew()
  do {
    if (& $Condition) { return }
    Start-Sleep -Milliseconds 185
  } until ($clock.Elapsed.TotalSeconds -ge $Seconds)
  $actual = try { Status } catch { '' }
  throw "Timed out after ${Seconds}s: $Name. Timer status='$actual'; fixture=$($script:fixture); foreground=$([EbrReminderFixture]::GetForegroundWindow())."
}

function Control([int]$Id, [IntPtr]$Root = $script:main) {
  foreach ($handle in [EbrReminderFixture]::Children($Root)) {
    if ([EbrReminderFixture]::GetDlgCtrlID($handle) -eq $Id) { return $handle }
  }
  throw "Control $Id is missing in $Root."
}

function Click([int]$Id, [IntPtr]$Root = $script:main) {
  $null = [EbrReminderFixture]::Send((Control $Id $Root), 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
}

function Select-Combo([int]$Id, [int]$Index) {
  $handle = Control $Id
  $null = [EbrReminderFixture]::Send($handle, 0x014E, [IntPtr]$Index, [IntPtr]::Zero) # CB_SETCURSEL
  $null = [EbrReminderFixture]::Send([EbrReminderFixture]::GetParent($handle), 0x0111, [IntPtr](0x10000 + $Id), $handle)
}

function Checked([int]$Id) {
  return [EbrReminderFixture]::Send((Control $Id), 0x00F0, [IntPtr]::Zero, [IntPtr]::Zero).ToInt32() -eq 1
}

function Status { return [EbrReminderFixture]::Text((Control 41)) }
function Break-Windows { return [EbrReminderFixture]::Windows($script:app.Id, $breakClass) }

function Countdown {
  $time = [EbrReminderFixture]::Text((Control 40))
  if ($time -notmatch '^(\d+):(\d{2})$') { throw "Unknown countdown '$time'." }
  return 60 * [int]$Matches[1] + [int]$Matches[2]
}

function Foreground([IntPtr]$Window) {
  Wait-For {
    if ([EbrReminderFixture]::GetForegroundWindow() -eq $Window) { return $true }
    $null = [EbrReminderFixture]::Activate($Window)
    return [EbrReminderFixture]::GetForegroundWindow() -eq $Window
  } 6 'the intended native window owns foreground focus'
}

function Present([EbrReminderFixture+Mode]$Mode) {
  [EbrReminderFixture]::Present($Mode)
  if ($Mode -ne 'Hidden' -and $Mode -ne 'Minimized') { Foreground $script:fixture }
}

function Write-Profile([string]$Mode, [int]$WorkMinutes, [int]$DueIn = -1, [int]$Theme = 2) {
  if ($null -ne $script:app) { throw 'Stop the disposable test process before seeding fixtures.' }
  $script:resourceMode = $Mode
  $entries = @("workMinutes=$WorkMinutes", 'breakSeconds=30', "theme=$Theme", 'alarm=0', 'notifications=0',
    'snooze=1', 'autoStart=1', 'startup=0', 'tray=0', 'restore=1', 'history=1', 'trayExplained=1',
    'autoCheckUpdates=0', 'autoDownloadUpdates=0')
  if ($Mode -ne 'LegacySettings' -and -not $Baseline) {
    $idle = [int]($Mode -in @('IdleOnly','Both'))
    $full = [int]($Mode -in @('FullscreenOnly','Both'))
    $entries += @("idleDetection=$idle", 'idleThresholdMinutes=1', "fullscreenDetection=$full")
  }
  [IO.File]::WriteAllText($settingsPath, ($entries -join "`n"), $utf8)
  $now = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
  if ($DueIn -eq -1) { [IO.File]::Delete($timerPath) }
  else {
    # A restored work interval can retain its original duration after a preference change.
    $duration = [math]::Max($DueIn, 60 * $WorkMinutes)
    [IO.File]::WriteAllText($timerPath, "0 0 $DueIn $duration 100 $now", $utf8)
  }
  $script:historySeed = "$($now-60) 1 20`n"
  [IO.File]::WriteAllText($historyPath, $script:historySeed, $utf8)
}

function Start-App([switch]$WithoutActivation) {
  if ($null -ne $script:app) { throw 'An owned acceptance process already exists.' }
  $options = @{FilePath=$exe; WorkingDirectory=(Split-Path -Parent $exe); PassThru=$true}
  $script:app = Start-Process @options
  Wait-For {
    $handles = @([EbrReminderFixture]::Windows($script:app.Id, $mainClass))
    if ($handles.Count -ne 1) { return $false }
    $script:main = $handles[0]
    try { return (Status).Length -gt 0 } catch { return $false }
  } 18 'candidate created its main window and timer controls'
  if (-not $WithoutActivation) { Foreground $script:main }
}

function Stop-App {
  if ($null -eq $script:app) { return }
  if (-not [EbrReminderFixture]::PostMessageW($script:main, $exitMessage, [IntPtr]::Zero, [IntPtr]::Zero) -or
      -not $script:app.WaitForExit(10000) -or $script:app.ExitCode -ne 0) {
    throw 'The owned candidate failed to exit cleanly.'
  }
  $script:app.Dispose()
  $script:app = $null
  $script:main = [IntPtr]::Zero
}

function Test-VisualCase([string]$Name, [scriptblock]$Case) {
  try {
    & $Case
  } catch {
    $visualFailures.Add([pscustomobject]@{Name=$Name; Error=$_.ToString(); Location=$_.ScriptStackTrace})
    Write-Warning "$Name failed: $_"
  } finally {
    Stop-App
  }
}

function Activity([switch]$Mouse) {
  if ($Mouse) { [EbrReminderFixture]::MoveMouse() } else { [EbrReminderFixture]::PressKey(0x87) } # F24
  Wait-For { [EbrReminderFixture]::IdleMilliseconds() -lt 2000 } 3 'session observed renewed keyboard or mouse input'
}

function Sample([string]$Stage, [int]$Cycle = 0) {
  $script:app.Refresh()
  if ($script:app.HasExited) { throw 'Candidate exited during resource sampling.' }
  $samples.Add([pscustomobject]@{
    Mode=$script:resourceMode; Stage=$Stage; Cycle=$Cycle; Seconds=$runClock.Elapsed.TotalSeconds
    CpuMs=$script:app.TotalProcessorTime.TotalMilliseconds; PrivateBytes=$script:app.PrivateMemorySize64
    WorkingSetBytes=$script:app.WorkingSet64; Handles=$script:app.HandleCount; Threads=$script:app.Threads.Count
    User=[EbrReminderFixture]::GetGuiResources($script:app.Handle, 1)
    Gdi=[EbrReminderFixture]::GetGuiResources($script:app.Handle, 0)
    Pid=$script:app.Id; Status=(Status); Countdown=(Countdown)
  })
}

function Sample-For([string]$Stage, [int]$Seconds) {
  Sample $Stage
  for ($elapsed = 0; $elapsed -lt $Seconds; $elapsed += 3) {
    Start-Sleep -Seconds 3
    Sample $Stage
  }
}

function Bounds([IntPtr]$Window) {
  $rect = [EbrReminderFixture+Rect]::new()
  if (-not [EbrReminderFixture]::GetWindowRect($Window, [ref]$rect)) { throw 'Cannot read window rectangle.' }
  return $rect
}

function Capture([string]$Name, [IntPtr]$Window = $script:main, [switch]$BehindFixture, [switch]$Desktop) {
  $rect = Bounds $Window
  $bitmap = [Drawing.Bitmap]::new($rect.Right - $rect.Left, $rect.Bottom - $rect.Top)
  $graphics = [Drawing.Graphics]::FromImage($bitmap)
  try {
    if (-not $BehindFixture) {
      Foreground $Window
      Start-Sleep -Milliseconds 220
    }
    if ($Desktop) {
      $graphics.CopyFromScreen($rect.Left, $rect.Top, 0, 0, $bitmap.Size)
    } else {
      $dc = $graphics.GetHdc()
      try {
        if (-not [EbrReminderFixture]::PrintWindow($Window, $dc, 2) -and
            -not [EbrReminderFixture]::PrintWindow($Window, $dc, 0)) { throw "Cannot render window for $Name." }
      } finally { $graphics.ReleaseHdc($dc) }
    }
    $colors = [Collections.Generic.HashSet[int]]::new()
    for ($y = 12; $y -lt $bitmap.Height; $y += 13) {
      for ($x = 12; $x -lt $bitmap.Width; $x += 13) { $null = $colors.Add($bitmap.GetPixel($x, $y).ToArgb()) }
    }
    if ($colors.Count -lt 12) { throw "Rendered screenshot $Name appears blank ($($colors.Count) sampled colors)." }
    $file = Join-Path $evidence "$Name.png"
    $bitmap.Save($file, [Drawing.Imaging.ImageFormat]::Png)
    $captures.Add([pscustomobject]@{
      File=[IO.Path]::GetFileName($file); Width=$bitmap.Width; Height=$bitmap.Height; Status=(Status)
      Dpi=[EbrReminderFixture]::GetDpiForWindow($Window); Covered=[bool]$BehindFixture
      SHA256=(Get-FileHash -LiteralPath $file).Hash.ToLowerInvariant()
    })
  } finally {
    $graphics.Dispose()
    $bitmap.Dispose()
  }
}

function Check-SettingsLayout {
  $pane = Bounds ([EbrReminderFixture]::GetParent((Control 140)))
  if ((Bounds (Control 142)).Bottom -gt $pane.Bottom) {
    Check ([EbrReminderFixture]::Focus((Control 142))) 'Keyboard focus can scroll the lower reminder option into view'
    Start-Sleep -Milliseconds 180
  }
  $last = $pane.Top
  foreach ($id in @(140, 141, 142)) {
    $control = Control $id
    $rect = Bounds $control
    Check ([EbrReminderFixture]::IsWindowVisible($control) -and $rect.Top -ge $last -and
      $rect.Bottom -le $pane.Bottom -and $rect.Left -ge $pane.Left -and $rect.Right -le $pane.Right) "Settings control $id fits the viewport without overlap"
    $last = $rect.Bottom
  }
}

function Settings-Ui {
  Click 12
  Click 133
  Capture 'settings-dark-both-disabled'
  Check-SettingsLayout
  Check ((-not (Checked 140)) -and (-not (Checked 142))) 'Legacy profile defaults to both intelligent features off'
  $combo = Control 141
  $thresholdEditable = [EbrReminderFixture]::IsWindowEnabled($combo)
  $thresholdIndex = [EbrReminderFixture]::Send($combo, 0x0147, [IntPtr]::Zero, [IntPtr]::Zero).ToInt32()
  Check $thresholdEditable 'Idle threshold is editable before idle detection is enabled'
  Check ($thresholdIndex -eq 1) 'Idle threshold defaults to two minutes' "Selected index=$thresholdIndex"
  Add-Type -AssemblyName UIAutomationClient
  Add-Type -AssemblyName UIAutomationTypes
  foreach ($item in @(@(140,'Intelligent idle detection'), @(141,'Pause after inactivity'), @(142,'Full-screen application detection'))) {
    $handle = Control $item[0]
    $element = [Windows.Automation.AutomationElement]::FromHandle($handle)
    $current = $element.Current
    $details = $current.Name
    if ($item[0] -eq 141 -and $current.Name -cne $item[1]) {
      $diagnostics = [ordered]@{
        Name=$current.Name; NativeWindowHandle=$current.NativeWindowHandle; ControlType=$current.ControlType.ProgrammaticName
        LabeledBy=if ($current.LabeledBy) { $current.LabeledBy.Current.Name }
      }
      try { $diagnostics.LegacyIAccessibleName = [EbrReminderFixture]::AutomationStringProperty($handle, 30092) }
      catch { $diagnostics.LegacyIAccessibleError = $_.ToString() }
      try { $diagnostics.ProviderDescription = [EbrReminderFixture]::AutomationStringProperty($handle, 30107) }
      catch { $diagnostics.ProviderDescriptionError = $_.ToString() }
      $previous = [EbrReminderFixture]::PreviousSibling($handle)
      if ($previous -ne [IntPtr]::Zero) {
        try {
          $diagnostics.PreviousSibling = [ordered]@{
            Class=[EbrReminderFixture]::Class($previous); Title=[EbrReminderFixture]::Text($previous)
            GetDlgCode=('0x{0:x}' -f [EbrReminderFixture]::Send($previous, 0x0087, [IntPtr]::Zero, [IntPtr]::Zero).ToInt32())
          }
        } catch { $diagnostics.PreviousSiblingError = $_.ToString() }
      }
      $details = $diagnostics | ConvertTo-Json -Depth 4 -Compress
    }
    Check ($current.Name -ceq $item[1]) "Accessible name for control $($item[0])" $details
    if ($item[0] -eq 141) {
      Check ($current.ControlType -eq [Windows.Automation.ControlType]::ComboBox) 'Idle threshold is an accessible combo box'
      $expandCollapse = $null
      Check ($element.TryGetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern, [ref]$expandCollapse)) 'Idle threshold exposes the UI Automation ExpandCollapse pattern'
      $thresholdValue = $null
      Check ($element.TryGetCurrentPattern([Windows.Automation.ValuePattern]::Pattern, [ref]$thresholdValue) -and
        $thresholdValue.Current.IsReadOnly -and $thresholdValue.Current.Value -ceq '2 minutes') 'UI Automation reads the selected two-minute threshold'
    }
  }
  Check ([EbrReminderFixture]::Focus((Control 140))) 'Keyboard focus reaches idle checkbox'
  [EbrReminderFixture]::PressKey(0x20)
  Wait-For { Checked 140 } 4 'Space enables idle detection'
  Capture 'settings-dark-idle-enabled'
  [EbrReminderFixture]::PressKey(9)
  Wait-For { [EbrReminderFixture]::Focused($script:main) -eq $combo } 4 'Tab reaches idle threshold'
  Check ([EbrReminderFixture]::Send($combo, 0x0146, [IntPtr]::Zero, [IntPtr]::Zero).ToInt32() -eq 6) 'Six idle threshold choices are exposed'
  $expandCollapse.Expand()
  Wait-For { $expandCollapse.Current.ExpandCollapseState -eq 'Expanded' } 4 'UI Automation can open the native threshold dropdown'
  Capture 'settings-dark-threshold-choices' -Desktop
  [EbrReminderFixture]::PressKey(0x1B)
  Wait-For { $expandCollapse.Current.ExpandCollapseState -eq 'Collapsed' } 4 'Escape closes the threshold dropdown'
  [EbrReminderFixture]::PressKey(0x26) # Up selects the one-minute option.
  Wait-For { [EbrReminderFixture]::Send($combo, 0x0147, [IntPtr]::Zero, [IntPtr]::Zero).ToInt32() -eq 0 } 4 'Keyboard changes the selected idle threshold'
  Check ($thresholdValue.Current.Value -ceq '1 minute') 'UI Automation reads the keyboard-selected threshold'
  Click 142
  Check ((Checked 140) -and (Checked 142)) 'Both reminder options can be enabled from the real Settings UI'
  Click 134
  Select-Combo 106 1
  Click 133
  Capture 'settings-light-both-enabled'
  Check-SettingsLayout
  Stop-App
  $settings = [IO.File]::ReadAllText($settingsPath)
  foreach ($entry in @('idleDetection=1', 'idleThresholdMinutes=1', 'fullscreenDetection=1')) {
    Check ($settings.Split("`n") -ccontains $entry) "Settings save $entry"
  }
  Start-App
  Click 12
  Click 133
  Check ((Checked 140) -and (Checked 142) -and
    [EbrReminderFixture]::Send((Control 141), 0x0147, [IntPtr]::Zero, [IntPtr]::Zero).ToInt32() -eq 0) 'Restart restores both controls and the threshold'
  Stop-App
}

function Scaled-SettingsUi {
  $key = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey('Software\Microsoft\Accessibility')
  if (-not $key) { throw 'The disposable desktop has no writable accessibility settings key.' }
  $original = $key.GetValue('TextScaleFactor')
  $kind = if ($null -ne $original) { $key.GetValueKind('TextScaleFactor') }
  try {
    $key.SetValue('TextScaleFactor', 125, [Microsoft.Win32.RegistryValueKind]::DWord)
    Start-App
    Click 12
    Click 133
    Capture 'settings-light-125-percent-text'
    Check-SettingsLayout
    Stop-App
  } finally {
    if ($null -eq $original) { $key.DeleteValue('TextScaleFactor', $false) }
    else { $key.SetValue('TextScaleFactor', $original, $kind) }
    $key.Dispose()
  }
}

function Wait-Break([int]$Seconds = 16) {
  Wait-For {
    $windows = @(Break-Windows)
    return $windows.Count -eq 1 -and [EbrReminderFixture]::IsWindowVisible($windows[0])
  } $Seconds 'exactly one visible native break window'
  return @(Break-Windows)[0]
}

function Skip-Break([IntPtr]$Window) {
  Click 24 $Window
  Wait-For { @(Break-Windows).Count -eq 0 -and (Status) -match '^Running' } 6 'break closes and work resumes'
}

function Require-UnchangedHistory([string]$Name) {
  Check ([IO.File]::ReadAllText($historyPath) -ceq $script:historySeed) $Name
}

function Summarize-Samples {
  foreach ($group in ($samples | Group-Object Mode, Stage, Pid)) {
    $rows = @($group.Group)
    if ($rows.Count -lt 5) { continue }
    $start = $rows[0]
    $end = $rows[-1]
    $tail = @($rows | Select-Object -Last 3)
    $head = @($rows | Select-Object -First 3)
    $seconds = $end.Seconds - $start.Seconds
    $metric = [ordered]@{Mode=$start.Mode; Stage=$start.Stage; Seconds=[math]::Round($seconds,2); Samples=$rows.Count}
    $metric.CpuPercentOfOneCore = [math]::Round(($end.CpuMs - $start.CpuMs) / ($seconds * 10), 3)
    foreach ($property in @('User','Gdi','Handles','Threads','PrivateBytes','WorkingSetBytes')) {
      $begin = ($head | Measure-Object -Property $property -Average).Average
      $finish = ($tail | Measure-Object -Property $property -Average).Average
      $metric[$property + 'Start'] = [math]::Round($begin, 2)
      $metric[$property + 'Growth'] = [math]::Round($finish - $begin, 2)
    }
    [pscustomobject]$metric
  }
}

$failure = $null
try {
  [EbrReminderFixture]::UsePhysicalCoordinates()
  $script:fixture = [EbrReminderFixture]::Start()
  Present Normal
  Check ([EbrReminderFixture]::GetForegroundWindow() -eq $script:fixture) 'Disposable foreground desktop available'
  Activity
  [EbrReminderFixture]::CenterMouse()
  Wait-For { [EbrReminderFixture]::IdleMilliseconds() -ge 2500 } 6 'session has no new input before mouse click'
  [EbrReminderFixture]::ClickMouse()
  Wait-For { [EbrReminderFixture]::IdleMilliseconds() -lt 1000 } 3 'Windows session observes a mouse click'
  Check ([EbrReminderFixture]::GetForegroundWindow() -eq $script:fixture) 'Input tests are confined to the disposable foreground fixture'
  Write-Profile Disabled 5
  Start-App
  Sample-For SteadyWork 24
  Stop-App
  Write-Profile Disabled 1 12
  Start-App
  Present Fullscreen
  Check ([EbrReminderFixture]::GetForegroundWindow() -eq $script:fixture -and (Countdown) -gt 1) 'Monitor-filling fixture owns foreground before deadline'
  $break = Wait-Break
  Require-UnchangedHistory 'Historical timer delivers a due reminder with detection disabled without premature history'
  Present Normal
  Skip-Break $break
  Stop-App
  if (-not $Baseline) {
    Test-VisualCase 'Intelligent reminders settings' {
      Write-Profile LegacySettings 5
      Start-App
      Settings-Ui
    }
    Test-VisualCase 'Intelligent reminders at 125% text scale' {
      Write-Profile Both 5 -Theme 1
      Scaled-SettingsUi
    }

    Write-Profile IdleOnly 5
    Present Normal
    Activity
    Start-App
    Sample-For SteadyWork 24
    for ($cycle = 1; $cycle -le $IdleCycles; ++$cycle) {
      Wait-For { (Status) -match $idleLabel } 70 'real inactivity pauses the work timer'
      $atPause = Countdown
      Start-Sleep -Milliseconds 2350
      Check ((Countdown) -eq $atPause -and @(Break-Windows).Count -eq 0) 'Idle pauses a live countdown without presenting a reminder'
      Sample IdlePause $cycle
      if ($cycle -eq 1) {
        Capture 'timer-automatically-paused'
        Click 20
        Activity
        Check ((Status) -match '^Paused' -and (Status) -notmatch 'inactive' -and (Countdown) -eq $atPause) 'Activity leaves explicit pause authoritative'
        Capture 'timer-manually-paused'
        Click 20
      } else {
        if ($cycle -eq $IdleCycles) {
          Stop-App
          Start-App
          Wait-For { (Status) -match $idleLabel } 7 'startup re-observes actual session idleness'
          Check ((Countdown) -eq $atPause) 'Closing and reopening while idle preserves remaining work time'
        }
        Activity -Mouse
      }
      Wait-For { (Status) -match '^Running' -and (Countdown) -lt $atPause } 8 'activity resumes the preserved interval'
      if ($cycle -eq 1) { Capture 'timer-resumed-after-input' }
      Sample IdleReturn $cycle
    }
    Require-UnchangedHistory 'Repeated physical-session idle transitions preserve existing history'
    Stop-App

    Write-Profile FullscreenOnly 5
    Start-App
    Present Fullscreen
    Sample-For SteadyFullscreen 24
    Stop-App
    foreach ($fixtureMode in @('Normal','Maximized','WindowedVideo','Minimized','Hidden')) {
      Write-Profile FullscreenOnly 1 12
      Start-App
      Present $fixtureMode
      if ($fixtureMode -in @('Normal','Maximized','WindowedVideo')) {
        Check ([EbrReminderFixture]::GetForegroundWindow() -eq $script:fixture -and (Countdown) -gt 1) "Real $fixtureMode fixture is foreground before deadline"
      }
      switch ($fixtureMode) {
        Maximized { Check ([EbrReminderFixture]::IsZoomed($script:fixture)) 'Native fixture is actually maximized' }
        Minimized { Check ([EbrReminderFixture]::IsIconic($script:fixture)) 'Native fixture is actually minimized' }
        Hidden { Check (-not [EbrReminderFixture]::IsWindowVisible($script:fixture)) 'Native fixture is actually hidden' }
      }
      $break = Wait-Break
      Check (@(Break-Windows).Count -eq 1) "The $fixtureMode fixture does not suppress a due reminder"
      Skip-Break $break
      Stop-App
    }

    Write-Profile Both 1 74
    Start-App
    Present Fullscreen
    Activity
    Sample-For SteadyFullscreen 24
    Wait-For { [EbrReminderFixture]::IdleMilliseconds() -ge 62000 } 47 'full-screen fixture remained foreground through genuine session idleness'
    $stillRunning = Countdown
    Wait-For { (Status) -match '^Running' -and (Countdown) -lt $stillRunning } 5 'full-screen work advances after crossing the idle threshold'
    Wait-For { (Status) -match $deferredLabel } 22 'full-screen viewing reaches a single pending reminder'
    Check ((Status) -match $deferredLabel -and [EbrReminderFixture]::GetForegroundWindow() -eq $script:fixture -and
      @(Break-Windows).Count -eq 0) 'Full-screen defers with no break window and no focus steal'
    Capture 'timer-fullscreen-deferred' -BehindFixture
    Present Normal
    Wait-For { (Status) -match $inactiveReminder } 8 'leaving full-screen while input-idle keeps the reminder pending'
    Check (@(Break-Windows).Count -eq 0) 'Idle still suppresses the pending reminder'
    Require-UnchangedHistory 'Full-screen and deferred time create no completed-break history'
    Stop-App
    Present Fullscreen
    Start-App -WithoutActivation
    Wait-For { (Status) -match $deferredLabel } 7 'recent deferred reminder restored while full-screen is active'
    Check ([EbrReminderFixture]::GetForegroundWindow() -eq $script:fixture -and @(Break-Windows).Count -eq 0) 'Restart preserves the foreground full-screen window'
    Present Normal
    Wait-For { (Status) -match $inactiveReminder } 8 'relaunch re-observes genuine input idleness'
    Activity -Mouse
    $break = Wait-Break
    Capture 'deferred-reminder-delivered' $break
    Check (@(Break-Windows).Count -eq 1) 'Combined deferral resolves to one delivered reminder'
    Present Fullscreen
    $breakRemaining = Countdown
    Wait-For { (Status) -match '^Taking an eye break' -and (Countdown) -lt $breakRemaining } 8 'an ongoing break continues after entering full-screen'
    Present Normal
    Skip-Break $break
    $activate = [EbrReminderFixture]::RegisterWindowMessageW('EyeBreakReminder.Activate.Native.1')
    $null = [EbrReminderFixture]::PostMessageW($script:main, $activate, [IntPtr]::Zero, [IntPtr]::Zero)
    Foreground $script:main
    Present Fullscreen

    for ($cycle = 1; $cycle -le $ReminderCycles; ++$cycle) {
      Activity
      Wait-For { (Status) -match $deferredLabel } 78 'sustained full-screen work interval defers a reminder'
      Check (@(Break-Windows).Count -eq 0 -and [EbrReminderFixture]::GetForegroundWindow() -eq $script:fixture) "Cycle $cycle defers without a break window or activation"
      Sample Pending $cycle
      Activity -Mouse
      Present Normal
      $break = Wait-Break
      Sample Delivered $cycle
      Skip-Break $break
      Sample Returned $cycle
      Present Fullscreen
    }
    Stop-App
  }
  $summaries = @(Summarize-Samples)
  foreach ($summary in $summaries) {
    $stage = "$($summary.Mode) $($summary.Stage)"
    Check ($summary.CpuPercentOfOneCore -le 12.0) "$stage uses bounded CPU" $summary.CpuPercentOfOneCore
    Check ($summary.UserStart -gt 0 -and $summary.GdiStart -gt 0 -and
      $summary.UserGrowth -le 2 -and $summary.GdiGrowth -le 2 -and $summary.HandlesGrowth -le 8 -and $summary.ThreadsGrowth -le 2) "$stage has stable native resource counts" $summary
    Check ($summary.PrivateBytesGrowth -le 12MB -and $summary.WorkingSetBytesGrowth -le 20MB) "$stage has bounded memory growth" $summary
  }
} catch {
  $failure = $_
  Write-Warning $_.ToString()
} finally {
  if ($null -ne $script:app) {
    try {
      if (-not $script:app.HasExited -and [IO.Path]::GetFullPath($script:app.Path) -ieq $exe) {
        $script:app.Kill()
        $null = $script:app.WaitForExit(10000)
      }
    } finally { $script:app.Dispose() }
  }
  [EbrReminderFixture]::Stop()
  $summary = [ordered]@{
    Status=if ($failure -or $visualFailures.Count) { 'FAIL' } else { 'PASS' }
    Failure=if ($failure) { $failure.ToString() } else { $null }
    VisualFailures=$visualFailures.ToArray()
    Version=$expectedVersion; SHA256=$digest; OsVersion=[Environment]::OSVersion.Version.ToString()
    DisplayCount=[EbrReminderFixture]::GetSystemMetrics(80)
    Executable=$exe; ForegroundFixture='Win32 window owned by the test process'; RuntimeSeconds=$runClock.Elapsed.TotalSeconds
    ResourceSummary=@(Summarize-Samples); Assertions=$events.ToArray(); Screenshots=$captures.ToArray()
    Limitations=@('Foreground, keyboard and mouse are tested on the hosted desktop. Physical multi-monitor, touch, pen, RDP input, system lock and sleep are outside this harness.',
      'No audible playback or Shell toast visibility assertion is made. No cross-monitor or exclusive full-screen compatibility is inferred.')
  }
  $summary | ConvertTo-Json -Depth 9 | Set-Content -LiteralPath (Join-Path $evidence 'acceptance.json') -Encoding utf8
  $samples | Export-Csv -LiteralPath (Join-Path $evidence 'resources.csv') -NoTypeInformation -Encoding utf8
}
if ($failure) { throw $failure }
if ($visualFailures.Count) { throw "Visual acceptance failed: $($visualFailures.Name -join ', ')." }
