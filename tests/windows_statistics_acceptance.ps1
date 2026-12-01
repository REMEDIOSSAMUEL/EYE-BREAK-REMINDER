param(
  [Parameter(Mandatory)][string]$ExecutablePath,
  [Parameter(Mandatory)][string]$EvidenceDirectory,
  [ValidateRange(5,110)][int]$Cycles=30
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or
    $env:RUNNER_OS -cne 'Windows' -or -not [Environment]::UserInteractive) {
  throw 'Run this test only on an interactive disposable GitHub-hosted Windows runner.'
}
$evidence = [IO.Path]::GetFullPath($EvidenceDirectory)
$runnerRoot = [IO.Path]::GetFullPath($env:RUNNER_TEMP).TrimEnd('\') + '\'
if (-not $evidence.StartsWith($runnerRoot, [StringComparison]::OrdinalIgnoreCase)) { throw 'Evidence must be under RUNNER_TEMP.' }
$exe = (Resolve-Path -LiteralPath $ExecutablePath).Path
$version = (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion
if ($version -cne (Get-Content (Join-Path $PSScriptRoot '../VERSION') -Raw).Trim()) { throw "Unexpected executable version $version." }
$profilePath = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'EyeBreakReminder'
if ((Test-Path -LiteralPath $profilePath) -or (Get-Process -Name EyeBreakReminder -ErrorAction SilentlyContinue)) {
  throw 'Existing application data or process detected.'
}
$null = New-Item -ItemType Directory -Path $evidence
$null = New-Item -ItemType Directory -Path $profilePath
Add-Type -Path (Join-Path $PSScriptRoot 'windows_intelligent_reminders_fixture.cs')
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class EbrStatisticsFixture {
    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    public static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr param, string text);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr window);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    private static extern int GetWindowText(IntPtr window, StringBuilder text, int capacity);
    public static string Title(IntPtr window)
    {
        var text = new StringBuilder(512);
        GetWindowText(window, text, text.Capacity);
        return text.ToString();
    }
}
"@
$events = [Collections.Generic.List[object]]::new()
$samples = [Collections.Generic.List[object]]::new()
$timings = [ordered]@{}
$historyPath = Join-Path $profilePath 'history.dat'
$settingsPath = Join-Path $profilePath 'settings.ini'
$exitMessage = [EbrReminderFixture]::RegisterWindowMessageW('EyeBreakReminder.Exit.Native.1')
$mainClass = 'EyeBreakReminder.Native'
$calendarClass = 'EyeBreakReminder.StatisticsCalendar'
$script:app = $null
$clock = [Diagnostics.Stopwatch]::StartNew()

function Check([bool]$Condition, [string]$Name) {
  $events.Add([pscustomobject]@{Name=$Name; Pass=$Condition})
  if (-not $Condition) { throw "Failed: $Name" }
  Write-Host "PASS $Name"
}

function Wait-For([scriptblock]$Condition, [string]$Name) {
  $elapsed = [Diagnostics.Stopwatch]::StartNew()
  do {
    if (& $Condition) { return }
    Start-Sleep -Milliseconds 60
  } until ($elapsed.Elapsed.TotalSeconds -gt 12)
  throw "Timed out: $Name"
}

function Window([string]$Class) {
  $handles = @([EbrReminderFixture]::Windows($script:app.Id, $Class) | Where-Object { [EbrReminderFixture]::IsWindowVisible($_) })
  if ($handles.Count) { return $handles[0] }
  return [IntPtr]::Zero
}

function Control([int]$Id, [IntPtr]$Root = $script:main) {
  foreach ($handle in [EbrReminderFixture]::Children($Root)) {
    if ([EbrReminderFixture]::GetDlgCtrlID($handle) -eq $Id) { return $handle }
  }
  throw "Missing control $Id under $Root."
}

function Click([int]$Id, [IntPtr]$Root = $script:main) {
  $null = [EbrReminderFixture]::Send((Control $Id $Root), 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
}

function Select-Combo([int]$Id, [int]$Index) {
  $handle = Control $Id
  $null = [EbrReminderFixture]::Send($handle, 0x014E, [IntPtr]$Index, [IntPtr]::Zero)
  $null = [EbrReminderFixture]::Send([EbrReminderFixture]::GetParent($handle), 0x0111, [IntPtr](0x10000 + $Id), $handle)
}

function Text([int]$Id, [IntPtr]$Root = $script:main) { [EbrReminderFixture]::Text((Control $Id $Root)) }
function Counts { "$(Text 1010)|$(Text 1012)|$(Text 1014)|$(Text 1016)" }
function Start-App([int]$Theme, [string]$Seed) {
  if ($script:app) { throw 'Stop the owned app before writing fixtures.' }
  $settings = @('workMinutes=20', 'breakSeconds=30', "theme=$Theme", 'alarm=0', 'notifications=0',
                'autoStart=1', 'startup=0', 'tray=0', 'restore=0', 'history=1', 'autoCheckUpdates=0', 'autoDownloadUpdates=0',
                'width=760', 'height=850') -join [char]10
  [IO.File]::WriteAllText($settingsPath, $settings)
  [IO.File]::WriteAllText($historyPath, $Seed)
  $script:app = Start-Process -FilePath $exe -WorkingDirectory (Split-Path -Parent $exe) -PassThru
  Wait-For {
    $script:main = Window $mainClass
    $script:main -ne [IntPtr]::Zero -and [EbrReminderFixture]::IsWindowVisible($script:main)
  } 'candidate startup'
  $null = [EbrReminderFixture]::Activate($script:main)
}

function Stop-App {
  if (-not $script:app) { return }
  if (-not $script:app.HasExited) {
    $null = [EbrReminderFixture]::PostMessageW($script:main, $exitMessage, [IntPtr]::Zero, [IntPtr]::Zero)
    if (-not $script:app.WaitForExit(10000)) { throw 'Owned app did not stop.' }
  }
  if ($script:app.ExitCode -ne 0) { throw "Owned app exit code $($script:app.ExitCode)." }
  $script:app.Dispose()
  $script:app = $null
}

function Sample([string]$Stage, [int]$Cycle) {
  $script:app.Refresh()
  $samples.Add([pscustomobject]@{
    Stage=$Stage; Cycle=$Cycle; Seconds=$clock.Elapsed.TotalSeconds
    CpuMs=$script:app.TotalProcessorTime.TotalMilliseconds; PrivateBytes=$script:app.PrivateMemorySize64
    WorkingSetBytes=$script:app.WorkingSet64; Handles=$script:app.HandleCount; Threads=$script:app.Threads.Count
    User=[EbrReminderFixture]::GetGuiResources($script:app.Handle, 1)
    Gdi=[EbrReminderFixture]::GetGuiResources($script:app.Handle, 0)
  })
  return $samples[$samples.Count - 1]
}

function Capture([string]$Name, [IntPtr]$Window = $script:main) {
  $null = [EbrReminderFixture]::Activate($Window)
  Wait-For { [EbrReminderFixture]::GetForegroundWindow() -eq $Window } 'foreground window for screenshot'
  Start-Sleep -Milliseconds 150
  $rect = [EbrReminderFixture+Rect]::new()
  if (-not [EbrReminderFixture]::GetWindowRect($Window, [ref]$rect)) { throw 'Missing screenshot bounds.' }
  $image = [Drawing.Bitmap]::new($rect.Right-$rect.Left, $rect.Bottom-$rect.Top)
  $graphics = [Drawing.Graphics]::FromImage($image)
  try {
    $dc = $graphics.GetHdc()
    try { if (-not [EbrReminderFixture]::PrintWindow($Window, $dc, 2)) { throw "Render failed: $Name" } }
    finally { $graphics.ReleaseHdc($dc) }
    $colors = [Collections.Generic.HashSet[int]]::new()
    for ($y=10; $y -lt $image.Height; $y+=11) {
      for ($x=10; $x -lt $image.Width; $x+=11) { $null = $colors.Add($image.GetPixel($x,$y).ToArgb()) }
    }
    if ($colors.Count -lt 10) { throw "Rendered screenshot appears blank: $Name" }
    $image.Save((Join-Path $evidence "$Name.png"), [Drawing.Imaging.ImageFormat]::Png)
  } finally { $graphics.Dispose(); $image.Dispose() }
}

function Calendar {
  Wait-For { (Window $calendarClass) -ne [IntPtr]::Zero } 'calendar window'
  Window $calendarClass
}
function Calendar-Rows([IntPtr]$Calendar) {
  [EbrReminderFixture]::Send((Control 5104 $Calendar), 0x1004, [IntPtr]::Zero, [IntPtr]::Zero).ToInt32()
}
function Set-Text([IntPtr]$Window, [string]$Value) {
  $null = [EbrStatisticsFixture]::SendMessage($Window, 0x000C, [IntPtr]::Zero, $Value)
}
function Select-DateRange([string]$Start, [string]$End) {
  Select-Combo 1002 4
  Set-Text (Control 1004) $Start
  Set-Text (Control 1006) $End
  Click 1007
}
function Dialog([string]$Title) {
  foreach ($candidate in [EbrReminderFixture]::Windows($script:app.Id, '#32770')) {
    if ([EbrReminderFixture]::IsWindowVisible($candidate) -and [EbrStatisticsFixture]::Title($candidate) -ceq $Title) {
      return $candidate
    }
  }
  return [IntPtr]::Zero
}
function Export-Dialog {
  $null = [EbrReminderFixture]::PostMessageW((Control 1025), 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
  Wait-For { (Dialog 'Export recorded eye breaks') -ne [IntPtr]::Zero } 'visible native save dialog with the export title'
  Dialog 'Export recorded eye breaks'
}
function Save-CsvTo([IntPtr]$Dialog, [string]$Destination) {
  $null = [EbrReminderFixture]::Activate($Dialog)
  $filenameControl = {
    foreach ($child in [EbrReminderFixture]::Children($Dialog)) {
      if ([EbrReminderFixture]::IsWindowVisible($child) -and [EbrReminderFixture]::Class($child) -ceq 'Edit' -and
          [EbrReminderFixture]::Text($child) -match '^EyeBreakReminder-History(?:[.]csv)?$') { return $child }
    }
    return [IntPtr]::Zero
  }
  Wait-For { (& $filenameControl) -ne [IntPtr]::Zero } 'native File name edit shows the suggested export filename'
  $edit = & $filenameControl
  Check ([EbrReminderFixture]::Focus($edit)) 'Native CSV filename field can take focus'
  [EbrReminderFixture]::ReplaceSelectedText($Destination)
  Wait-For { [EbrReminderFixture]::Text($edit) -ceq $Destination } 'native edit accepted typed local path'
  $save = Confirm-Button 'Save'
  if ($save -eq [IntPtr]::Zero) { throw 'Native export dialog Save button was unavailable.' }
  $null = [EbrReminderFixture]::PostMessageW($save, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
}
function Confirm-Button([string]$Label) {
  foreach ($candidate in [EbrReminderFixture]::Windows($script:app.Id, '#32770')) {
    if (-not [EbrReminderFixture]::IsWindowVisible($candidate)) { continue }
    foreach ($child in [EbrReminderFixture]::Children($candidate)) {
      if ([EbrReminderFixture]::IsWindowVisible($child) -and [EbrReminderFixture]::IsWindowEnabled($child) -and
          [EbrReminderFixture]::Class($child) -ceq 'Button' -and
          ([EbrReminderFixture]::Text($child) -replace '&','') -ceq $Label) { return $child }
    }
  }
  return [IntPtr]::Zero
}
function Close-Dialog([IntPtr]$Dialog) {
  $null = [EbrReminderFixture]::PostMessageW($Dialog, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
  Wait-For { (Dialog 'Export recorded eye breaks') -eq [IntPtr]::Zero } 'dismiss native export dialog'
}

$failure = $null
try {
  $now = [DateTimeOffset]::Now
  $today = $now.ToString('yyyy-MM-dd', [Globalization.CultureInfo]::InvariantCulture)
  $olderDate = $now.Date.AddDays(-45)
  $older = $olderDate.ToString('yyyy-MM-dd', [Globalization.CultureInfo]::InvariantCulture)
  $stamp = $now.ToUnixTimeSeconds()
  $olderStamp = ([DateTimeOffset]::new($olderDate.AddHours(23).AddMinutes(59))).ToUnixTimeSeconds()
  $seed = (@("$stamp 1 20", "$stamp 1 2.5", "$stamp 0 5", "$olderStamp 1 7.5") -join [char]10) + [char]10
  Start-App 2 $seed
  $null = Sample 'closed-baseline' 0
  Start-Sleep -Seconds 1
  $null = Sample 'closed-idle' 0
  $opening = [Diagnostics.Stopwatch]::StartNew()
  Click 11
  $openMs = $opening.Elapsed.TotalMilliseconds
  Select-Combo 1002 0
  Check ((Counts) -ceq '2|1|67%|23 sec') 'Today cards reconcile exact outcomes, rounded rate and recorded duration'
  Capture 'dark-today'
  Check ([EbrReminderFixture]::Focus((Control 1021))) 'Today chart inspector receives keyboard focus'
  Capture 'dark-today-chart'
  $null = Sample 'dashboard-before-idle' 0
  Start-Sleep -Seconds 1
  $null = Sample 'dashboard-idle' 0
  Select-Combo 1002 1
  Check ((Counts) -ceq '2|1|67%|23 sec') 'Week includes same-day outcomes'
  Check ([EbrReminderFixture]::Focus((Control 1002))) 'Period controls receive focus after inspecting an interval'
  Capture 'dark-week'
  Select-Combo 1002 2
  Capture 'dark-month'
  Select-Combo 1002 3
  Check ((Counts) -ceq '3|1|75%|30 sec') 'All-time reconciles with retained legacy-format history'
  Capture 'dark-all-time'
  Select-Combo 1002 1
  $weekday = ([int]$now.DayOfWeek + 6) % 7
  Select-Combo 1021 $weekday
  Check ((Text 1022) -match '2 completed.*1 skipped') 'Keyboard-accessible interval values match the Today cards'
  Click 1023
  $cal = Calendar
  Check ((Calendar-Rows $cal) -eq 3) 'Chart interval opens the selected day with three recorded outcomes'
  Capture 'dark-calendar-day' $cal
  $null = [EbrReminderFixture]::Activate($cal)
  [EbrReminderFixture]::PressKey(0x25)
  Wait-For { (Calendar-Rows $cal) -eq 0 } 'Left arrow selects adjacent date'
  Click 5100 $cal
  Check ((Calendar-Rows $cal) -eq 0) 'Previous month exposes the newly selected day'
  Click 5101 $cal
  Click 5102 $cal
  Check ((Calendar-Rows $cal) -eq 3) 'Return to today restores its records'
  [EbrReminderFixture]::PressKey(0x21)
  Wait-For { (Calendar-Rows $cal) -eq 0 } 'Page Up selects the previous calendar month'
  [EbrReminderFixture]::PressKey(0x22)
  Wait-For { (Calendar-Rows $cal) -eq 3 } 'Page Down returns to the original selected date'
  [EbrReminderFixture]::PressKey(0x25)
  Wait-For { (Calendar-Rows $cal) -eq 0 } 'Arrow navigation remains available after returning to the month'
  [EbrReminderFixture]::PressKey(0x24)
  Wait-For { (Calendar-Rows $cal) -eq 3 } 'Home returns to today and its records'
  [EbrReminderFixture]::PressKey(0x1B)
  Wait-For { (Window $calendarClass) -eq [IntPtr]::Zero } 'Escape closes calendar history'
  $null = [EbrReminderFixture]::Activate($script:main)
  Check ([EbrReminderFixture]::Focus((Control 1021))) 'Week chart inspector brings the plot into the viewport'
  $chart = Control 1019
  $pane = [EbrReminderFixture]::GetParent($chart)
  Wait-For {
    $plotBounds = [EbrReminderFixture+Rect]::new()
    $viewport = [EbrReminderFixture+Rect]::new()
    if (-not [EbrReminderFixture]::GetWindowRect($chart,[ref]$plotBounds) -or
        -not [EbrReminderFixture]::GetWindowRect($pane,[ref]$viewport)) { return $false }
    $centerY = ($plotBounds.Top + $plotBounds.Bottom) / 2
    $centerY -gt $viewport.Top -and $centerY -lt $viewport.Bottom
  } 'Week chart is visible after moving focus'
  $chartRect = [EbrReminderFixture+Rect]::new()
  Check ([EbrReminderFixture]::GetWindowRect($chart,[ref]$chartRect)) 'Week chart bounds are available'
  $chartX = $chartRect.Right - [int](12 * [EbrStatisticsFixture]::GetDpiForWindow($chart) / 96)
  $chartY = $chartRect.Top + [int](($chartRect.Bottom - $chartRect.Top) / 2)
  Check ([EbrStatisticsFixture]::SetCursorPos($chartX,$chartY)) 'Pointer moves to the final daily chart interval'
  [EbrReminderFixture]::ClickMouse()
  $cal = Calendar
  Check ((Calendar-Rows $cal) -eq 3) 'Clicking the daily chart opens the matching date and records'
  Click 5103 $cal
  Select-DateRange $older $older
  Check ((Counts) -ceq '1|0|100%|8 sec') 'Inclusive custom range includes its 23:59 outcome'
  Check ([EbrReminderFixture]::Focus((Control 1002))) 'Custom date controls return to the top of the viewport'
  Capture 'dark-custom'
  Check ([EbrReminderFixture]::Focus((Control 1021))) 'Chart values are reachable by keyboard focus'
  Capture 'dark-custom-chart'
  $exportFailure = $null
  try {
    $dialog = Export-Dialog
    Capture 'native-csv-dialog' $dialog
    Close-Dialog $dialog
    Check (-not (Get-ChildItem -LiteralPath $evidence -Filter '*.csv' -File)) 'Cancelling the native dialog creates no export'
    $destination = Join-Path $evidence 'synthetic-export-é.csv'
    $dialog = Export-Dialog
    Save-CsvTo $dialog $destination
    Wait-For { Test-Path -LiteralPath $destination } 'CSV file written'
    $export = [IO.File]::ReadAllBytes($destination)
    $expectedUtc = [DateTimeOffset]::FromUnixTimeSeconds($olderStamp).ToString("yyyy-MM-dd'T'HH:mm:ss'Z'", [Globalization.CultureInfo]::InvariantCulture)
    $rows = @(Import-Csv -LiteralPath $destination)
    Check ($export[0] -eq 239 -and $export[1] -eq 187 -and $export[2] -eq 191 -and $rows.Count -eq 1 -and
      $rows[0].'Timestamp (UTC)' -ceq $expectedUtc -and $rows[0].Outcome -ceq 'Completed' -and
      $rows[0].'Elapsed break countdown (seconds)' -ceq '7.5') 'Selected CSV contains the exact recorded outcome and UTF-8 BOM'
    $selectedHash = (Get-FileHash -LiteralPath $destination).Hash
    Select-Combo 1002 3
    $dialog = Export-Dialog
    Save-CsvTo $dialog $destination
    Wait-For { (Confirm-Button 'No') -ne [IntPtr]::Zero } 'Windows prompts before replacing the selected file'
    $null = [EbrReminderFixture]::Send((Confirm-Button 'No'), 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
    Check ((Get-FileHash -LiteralPath $destination).Hash -ceq $selectedHash) 'Declining overwrite preserves the existing export'
    Close-Dialog $dialog
    $allDestination = Join-Path $evidence 'all-synthetic-history.csv'
    Save-CsvTo (Export-Dialog) $allDestination
    Wait-For { Test-Path -LiteralPath $allDestination } 'all-time CSV written'
    $allRows = @(Import-Csv -LiteralPath $allDestination)
    Check ($allRows.Count -eq 4 -and @($allRows | Where-Object Outcome -ceq 'Completed').Count -eq 3 -and
      @($allRows | Where-Object Outcome -ceq 'Skipped / interrupted').Count -eq 1) 'All-time export contains all four recorded outcomes'
    $lockedExport = [IO.File]::Open($allDestination,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::ReadWrite)
    try {
      $allHash = (Get-FileHash -LiteralPath $allDestination).Hash
      Select-DateRange $older $older
      Save-CsvTo (Export-Dialog) $allDestination
      Wait-For { (Confirm-Button 'Yes') -ne [IntPtr]::Zero } 'existing CSV requires confirmation'
      $null = [EbrReminderFixture]::PostMessageW((Confirm-Button 'Yes'),0x00F5,[IntPtr]::Zero,[IntPtr]::Zero)
      Wait-For { (Confirm-Button 'OK') -ne [IntPtr]::Zero } 'a destination locked against replacement reports a write error'
      Check ((Get-FileHash -LiteralPath $allDestination).Hash -ceq $allHash) 'Failed replacement preserves the existing export'
      $null = [EbrReminderFixture]::Send((Confirm-Button 'OK'),0x00F5,[IntPtr]::Zero,[IntPtr]::Zero)
      $stillOpen = Dialog 'Export recorded eye breaks'
      if ($stillOpen -ne [IntPtr]::Zero) { Close-Dialog $stillOpen }
    } finally { $lockedExport.Dispose() }
    Check ([IO.File]::ReadAllText($historyPath) -ceq $seed) 'Browsing and exporting never changes the source history'
  } catch {
    $exportFailure = $_
    Write-Warning ($exportFailure | Out-String)
    foreach ($openDialog in [EbrReminderFixture]::Windows($script:app.Id, '#32770')) {
      if ([EbrReminderFixture]::IsWindowVisible($openDialog)) {
        Write-Warning "Open dialog on export failure: $([EbrStatisticsFixture]::Title($openDialog))"
        foreach ($child in [EbrReminderFixture]::Children($openDialog)) {
          if ([EbrReminderFixture]::IsWindowVisible($child) -and [EbrReminderFixture]::Class($child) -in @('Static','Edit','Button')) {
            Write-Warning "$([EbrReminderFixture]::Class($child)): $([EbrReminderFixture]::Text($child))"
          }
        }
        $null = [EbrReminderFixture]::PostMessageW($openDialog, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
      }
    }
  }
  Click 1024
  $cal = Calendar
  Check ((Calendar-Rows $cal) -eq 3) 'Calendar starts at today with current data'
  $null = [EbrReminderFixture]::Activate($script:main)
  $null = [EbrReminderFixture]::PostMessageW((Control 31), 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
  Wait-For { (Confirm-Button 'Yes') -ne [IntPtr]::Zero } 'clear-history confirmation exposes Yes'
  $null = [EbrReminderFixture]::Send((Confirm-Button 'Yes'),0x00F5,[IntPtr]::Zero,[IntPtr]::Zero)
  Wait-For { [IO.File]::ReadAllText($historyPath).Length -eq 0 } 'clear history committed'
  Check ((Counts) -ceq '0|0|N/A|N/A' -and (Calendar-Rows $cal) -eq 0) 'Clearing history invalidates both open views'
  Click 5103 $cal
  Stop-App

  Start-App 1 ''
  Click 11
  Check ((Counts) -ceq '0|0|N/A|N/A') 'Empty history gives recorded zero counts and unavailable rate and duration'
  Capture 'light-empty'
  $emptyDestination = Join-Path $evidence 'empty-synthetic-history.csv'
  Save-CsvTo (Export-Dialog) $emptyDestination
  Wait-For { Test-Path -LiteralPath $emptyDestination } 'empty CSV written'
  $blankCsv = [IO.File]::ReadAllLines($emptyDestination)
  Check ($blankCsv.Count -eq 1 -and $blankCsv[0] -ceq 'Timestamp (UTC),Timestamp (local),Outcome,Elapsed break countdown (seconds)') 'Empty export contains exactly the CSV headers'
  Stop-App
  Start-App 1 ($seed + 'malformed record')
  Click 11
  Check ((Counts) -ceq 'N/A|N/A|N/A|N/A') 'Malformed history is unavailable'
  Check ([IO.File]::ReadAllText($historyPath) -ceq ($seed + 'malformed record')) 'Malformed and valid bytes remain in place'
  Capture 'light-unavailable'
  Stop-App

  Start-App 1 $seed
  Click 11
  Capture 'light-dashboard'
  Check ([EbrReminderFixture]::Focus((Control 1021))) 'Light chart inspector receives keyboard focus'
  Capture 'light-chart'
  Click 1024
  $cal = Calendar
  Capture 'light-calendar' $cal
  Check ([EbrReminderFixture]::Focus((Control 5104 $cal))) 'Light daily records receives keyboard focus'
  Capture 'light-day-details' $cal
  Click 5103 $cal
  Stop-App

  $scaleKey = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey('Software\Microsoft\Accessibility')
  $prior = $scaleKey.GetValue('TextScaleFactor')
  $kind = if ($null -ne $prior) { $scaleKey.GetValueKind('TextScaleFactor') }
  try {
    foreach ($themeCase in @(@{Name='light'; Mode=1; Scale=125}, @{Name='dark'; Mode=2; Scale=150})) {
      $scaleKey.SetValue('TextScaleFactor',$themeCase.Scale,[Microsoft.Win32.RegistryValueKind]::DWord)
      $suffix = "$($themeCase.Scale)-percent-text"
      Start-App $themeCase.Mode $seed
      Click 11
      Capture "$($themeCase.Name)-$suffix"
      Check ([EbrReminderFixture]::Focus((Control 1021))) "$suffix chart inspector receives keyboard focus"
      Capture "$($themeCase.Name)-chart-$suffix"
      Click 1024
      $cal = Calendar
      Capture "$($themeCase.Name)-calendar-$suffix" $cal
      Check ([EbrReminderFixture]::Focus((Control 5104 $cal))) "$suffix daily records receives keyboard focus"
      Capture "$($themeCase.Name)-day-details-$suffix" $cal
      Stop-App
    }
  } finally {
    if ($null -eq $prior) { $scaleKey.DeleteValue('TextScaleFactor',$false) }
    else { $scaleKey.SetValue('TextScaleFactor',$prior,$kind) }
    $scaleKey.Dispose()
  }

  Start-App 2 $seed
  Click 11
  Select-Combo 1002 0
  $lockedHistory = [IO.File]::Open($historyPath,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::ReadWrite)
  try {
    $null = [EbrReminderFixture]::PostMessageW($script:main,0x0111,[IntPtr]22,[IntPtr]::Zero)
    Wait-For { (Window 'EyeBreakReminder.Break') -ne [IntPtr]::Zero } 'manual break opens while viewing statistics'
    Click 23 (Window 'EyeBreakReminder.Break')
    Wait-For { (Confirm-Button 'OK') -ne [IntPtr]::Zero } 'history write failure produces deferred warning'
    $null = [EbrReminderFixture]::Send((Confirm-Button 'OK'),0x00F5,[IntPtr]::Zero,[IntPtr]::Zero)
    Check ((Text 1010) -ceq '3' -and (Text 1026) -match 'could not be saved to disk') 'A newly recorded outcome appears once and unsaved history is identified'
    Check ([IO.File]::ReadAllText($historyPath) -ceq $seed) 'Failed history persistence leaves the existing file byte-identical'
  } finally { $lockedHistory.Dispose() }
  $null = [EbrReminderFixture]::PostMessageW($script:main,0x0111,[IntPtr]22,[IntPtr]::Zero)
  Wait-For { (Window 'EyeBreakReminder.Break') -ne [IntPtr]::Zero } 'retry opens a new manual break'
  Click 23 (Window 'EyeBreakReminder.Break')
  Check ((Text 1010) -ceq '4' -and (Text 1026) -notmatch 'could not be saved to disk' -and
    [IO.File]::ReadAllLines($historyPath).Count -eq 6) 'A later successful write keeps both outcomes and clears the warning'
  Stop-App

  $stressSeed = (($seed * 2500) -join '')
  Start-App 1 $stressSeed
  $null = Sample 'closed-before-stress' 0
  $loopClock = [Diagnostics.Stopwatch]::StartNew()
  $actionClock = [Diagnostics.Stopwatch]::new()
  for ($i=1; $i -le $Cycles; ++$i) {
    $actionClock.Restart()
    Click 11
    if ($i -eq 1) { $timings.StressOpenMs = $actionClock.Elapsed.TotalMilliseconds }
    $actionClock.Restart()
    Select-Combo 1002 3
    if ($i -eq 1) { $timings.StressPeriodMs = $actionClock.Elapsed.TotalMilliseconds }
    Check ((Counts) -ceq '7500|2500|75%|20 h 50 min 0 sec') "Cycle $i retained 10,000-event summary"
    Select-Combo 1002 1
    Click 1024
    $cal = Calendar
    $actionClock.Restart()
    Click 5100 $cal
    Click 5101 $cal
    Click 5102 $cal
    if ($i -eq 1) {
      $timings.StressCalendarThreeActionsMs = $actionClock.Elapsed.TotalMilliseconds
      $null = Sample 'calendar-open' $i
    }
    Click 5103 $cal
    Click 10
    $null = Sample 'cycle-closed' $i
  }
  $actionClock.Stop()
  $timings.StressCyclesSeconds = $loopClock.Elapsed.TotalSeconds
  Click 11
  $actionClock.Restart()
  Select-DateRange $older $today
  $timings.StressCustomRangeMs = $actionClock.Elapsed.TotalMilliseconds
  $largeDestination = Join-Path $evidence 'large-synthetic-history.csv'
  $largeDialog = Export-Dialog
  $actionClock.Restart()
  Save-CsvTo $largeDialog $largeDestination
  Wait-For { Test-Path -LiteralPath $largeDestination } '10,000-event CSV written'
  $timings.StressExportInteractionMs = $actionClock.Elapsed.TotalMilliseconds
  Check (@(Import-Csv -LiteralPath $largeDestination).Count -eq 10000) 'Large CSV contains exactly 10,000 recorded events'
  Click 10
  $first = $samples | Where-Object Stage -eq 'cycle-closed' | Select-Object -First 1
  $last = $samples | Select-Object -Last 1
  Check ($last.User -le $first.User+2 -and $last.Gdi -le $first.Gdi+2 -and $last.Handles -le $first.Handles+8 -and
    $last.Threads -le $first.Threads+1 -and $last.PrivateBytes -le $first.PrivateBytes+12MB) 'Repeated dashboard/calendar operations release native resources'
  Check ([IO.File]::ReadAllText($historyPath) -ceq $stressSeed) 'Stress operations preserve the retained history bytes'
  Stop-App

  # A separate disposable profile fixture makes multi-day chart and calendar
  # activity visible without changing the exact-count regression fixture above.
  $visualRows = [Collections.Generic.List[string]]::new()
  for ($dayOffset = 0; $dayOffset -lt 7; ++$dayOffset) {
    $date = $now.Date.AddDays(-$dayOffset).AddHours(12)
    $eventTime = ([DateTimeOffset]::new($date)).ToUnixTimeSeconds()
    $visualRows.Add("$eventTime 1 20")
    if (($dayOffset % 2) -eq 0) { $visualRows.Add("$eventTime 0 5") }
  }
  $visualSeed = ($visualRows -join [char]10) + [char]10
  foreach ($visualTheme in @(@{ Code=1; Name='light' },@{ Code=2; Name='dark' })) {
    Start-App $visualTheme.Code $visualSeed
    Click 11
    Select-Combo 1002 1
    Capture "$($visualTheme.Name)-multi-day-dashboard"
    Click 1024
    $cal = Calendar
    if ($now.Day -le 7) {
      Click 5100 $cal
      $lastMonthDay = $now.Date.AddDays(-$now.Day)
      $monthStart = $lastMonthDay.AddDays(1-$lastMonthDay.Day)
      $mondayOffset = ([int]$monthStart.DayOfWeek + 6) % 7
      Click (5120 + $mondayOffset + $lastMonthDay.Day - 1) $cal
    }
    Check ((Calendar-Rows $cal) -gt 0) "$($visualTheme.Name) multi-day calendar shows selected-day records"
    Capture "$($visualTheme.Name)-multi-day-calendar" $cal
    Stop-App
  }
  if ($exportFailure) { throw $exportFailure }
} catch {
  $failure = $_
  Write-Warning ($_ | Out-String)
} finally {
  if ($script:app) {
    if (-not $script:app.HasExited) { $script:app.Kill(); $null = $script:app.WaitForExit(10000) }
    $script:app.Dispose()
  }
  $samples | Export-Csv -LiteralPath (Join-Path $evidence 'resources.csv') -NoTypeInformation
  [ordered]@{
    Status=if($failure){'FAIL'}else{'PASS'}
    Error=if($failure){$failure.ToString()}else{$null}
    ErrorLocation=if($failure){$failure.ScriptStackTrace}else{$null}
    SHA256=(Get-FileHash -LiteralPath $exe).Hash.ToLowerInvariant()
    Version=$version; Cycles=$Cycles; InitialDashboardMs=$openMs
    Timings=$timings
    Assertions=$events.ToArray()
  } | ConvertTo-Json -Depth 7 | Set-Content -LiteralPath (Join-Path $evidence 'acceptance.json') -Encoding utf8
}
if ($failure) { throw $failure }
