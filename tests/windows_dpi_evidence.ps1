param(
  [Parameter(Mandatory)][string]$PublishedExecutable,
  [Parameter(Mandatory)][string]$DevelopmentExecutable,
  [Parameter(Mandatory)][string]$EvidenceDirectory
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or
    $env:RUNNER_OS -cne 'Windows' -or -not [Environment]::UserInteractive) {
  throw 'Use an interactive disposable GitHub-hosted Windows runner.'
}
$evidence = [IO.Path]::GetFullPath($EvidenceDirectory)
$runnerRoot = [IO.Path]::GetFullPath($env:RUNNER_TEMP).TrimEnd('\') + '\'
if (-not $evidence.StartsWith($runnerRoot,[StringComparison]::OrdinalIgnoreCase)) {
  throw 'Evidence must be under RUNNER_TEMP.'
}
$published = (Resolve-Path -LiteralPath $PublishedExecutable).Path
$development = (Resolve-Path -LiteralPath $DevelopmentExecutable).Path
$publishedHash = '934b1016bf3f949b51981ddcd540bd24b810fa0c9107bfa8899c4864972ffb6e'
if ((Get-FileHash -LiteralPath $published).Hash -ine $publishedHash -or (Get-Item -LiteralPath $published).Length -ne 2832896) {
  throw 'Published v2.0.1 standalone executable identity mismatch.'
}
$developmentVersion = (Get-Content (Join-Path $PSScriptRoot '../VERSION') -Raw).Trim()
if ((Get-Item -LiteralPath $development).VersionInfo.ProductVersion -cne $developmentVersion) {
  throw 'Development executable version mismatch.'
}
$profileRoot = [IO.Path]::GetFullPath([Environment]::GetFolderPath('LocalApplicationData'))
$profile = Join-Path $profileRoot 'EyeBreakReminder'
if ((Test-Path -LiteralPath $profile) -or (Get-Process -Name EyeBreakReminder -ErrorAction SilentlyContinue)) {
  throw 'Existing application data or process detected.'
}
$null = New-Item -ItemType Directory -Path $evidence
# Reuse the prior display-change harness solely to compile its version-independent interop.
$null = & (Join-Path $PSScriptRoot 'windows_display_change_acceptance.ps1') -ExecutablePath $published -ExpectedSha256 $publishedHash -EvidenceDirectory $evidence -ValidateOnly
Add-Type -Path (Join-Path $PSScriptRoot 'windows_intelligent_reminders_fixture.cs')
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class EbrDpiEvidence {
    [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr dpiContext);
    [DllImport("user32.dll")] public static extern IntPtr GetWindowDpiAwarenessContext(IntPtr window);
    [DllImport("user32.dll")] public static extern bool AreDpiAwarenessContextsEqual(IntPtr a, IntPtr b);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr window, int command);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr window, IntPtr after, int x, int y, int width, int height, uint flags);
}
'@
$exitMessage = [EbrReminderFixture]::RegisterWindowMessageW('EyeBreakReminder.Exit.Native.1')
$originalContext = [EbrDpiEvidence]::SetThreadDpiAwarenessContext([IntPtr](-4))
if ($originalContext -eq [IntPtr]::Zero) { throw 'Could not set per-monitor coordinates on the capture thread.' }
$display = [Windows.Forms.Screen]::PrimaryScreen
$device = $display.DeviceName
$records = [Collections.Generic.List[object]]::new()
$attempts = [Collections.Generic.List[object]]::new()
$mixedDpi = [Collections.Generic.List[object]]::new()
$requestedModes = @('1366x768','1920x1080','2560x1440','3840x2160')
$original = $null
$createdProfile = $false
$changedDisplay = $false
$failed = $false
$restored = $null
$failureMessage = $null

function Mode([int]$Index) {
  $mode = [EBR_DISPLAY_NATIVE]::NewMode()
  if ([EBR_DISPLAY_NATIVE]::EnumDisplaySettingsW($device,$Index,[ref]$mode)) { $mode }
}
function Mode-Name($Mode) { "$($Mode.dmPelsWidth)x$($Mode.dmPelsHeight)" }
function Set-Mode($Mode,[uint32]$Flags) {
  [EBR_DISPLAY_NATIVE]::ChangeDisplaySettingsExW($device,[ref]$Mode,[IntPtr]::Zero,$Flags,[IntPtr]::Zero)
}
function Wait-For([scriptblock]$Condition,[string]$Name) {
  $clock = [Diagnostics.Stopwatch]::StartNew()
  do {
    if (& $Condition) { return }
    Start-Sleep -Milliseconds 35
  } until ($clock.Elapsed.TotalSeconds -ge 10)
  throw "Timed out waiting for $Name."
}
function Find-Control([IntPtr]$Window,[int]$Id) {
  $candidate = @([EbrReminderFixture]::Children($Window) | Where-Object {
    [EbrReminderFixture]::GetDlgCtrlID($_) -eq $Id -and [EbrReminderFixture]::IsWindowVisible($_)
  })
  if ($candidate.Count) { $candidate[0] } else { [IntPtr]::Zero }
}
function Select-Page([IntPtr]$Window,[int]$Id) {
  $button = Find-Control $Window $Id
  if ($button -eq [IntPtr]::Zero) { throw "Missing visible page button $Id." }
  $null = [EbrReminderFixture]::Send($button,0x00F5,[IntPtr]::Zero,[IntPtr]::Zero)
}
function Capture([string]$Name,[Drawing.Rectangle]$Bounds) {
  $bitmap = [Drawing.Bitmap]::new($Bounds.Width,$Bounds.Height)
  $graphics = [Drawing.Graphics]::FromImage($bitmap)
  try {
    $graphics.CopyFromScreen($Bounds.Location,[Drawing.Point]::Empty,$Bounds.Size)
    $bitmap.Save((Join-Path $evidence "$Name.png"),[Drawing.Imaging.ImageFormat]::Png)
  } finally { $graphics.Dispose(); $bitmap.Dispose() }
}

function Compare-App([string]$Label,[string]$Executable,$CurrentMode,[bool]$CheckMonitors) {
  $modeName = Mode-Name $CurrentMode
  $settings = @('workMinutes=20','breakSeconds=30','theme=1','alarm=0','notifications=0',
    'autoStart=0','startup=0','tray=0','restore=0','autoCheckUpdates=0','autoDownloadUpdates=0',
    'idleDetection=0','fullscreenDetection=0','width=900','height=700')
  [IO.File]::WriteAllLines((Join-Path $profile 'settings.ini'),$settings)
  $app = Start-Process -FilePath $Executable -WorkingDirectory (Split-Path -Parent $Executable) -PassThru
  try {
    $main = [IntPtr]::Zero
    Wait-For { [EBR_DISPLAY_NATIVE]::FindProcessWindow($app.Id,'EyeBreakReminder.Native') -ne [IntPtr]::Zero } "$Label main window"
    $main = [EBR_DISPLAY_NATIVE]::FindProcessWindow($app.Id,'EyeBreakReminder.Native')
    if (-not [EBR_DISPLAY_NATIVE]::Responsive($main)) { throw "$Label did not answer a responsiveness probe." }
    $null = [EbrDpiEvidence]::ShowWindow($main,3)
    $null = [EbrReminderFixture]::Activate($main)
    Wait-For { [EbrReminderFixture]::GetForegroundWindow() -eq $main } "$Label foreground window"
    $displayBounds = [Drawing.Rectangle]::new($display.Bounds.X,$display.Bounds.Y,$CurrentMode.dmPelsWidth,$CurrentMode.dmPelsHeight)
    $dpi = [EbrReminderFixture]::GetDpiForWindow($main)
    if ($dpi -lt 96) { throw "$Label did not report a usable effective DPI." }
    $pmv2 = [EbrDpiEvidence]::AreDpiAwarenessContextsEqual([EbrDpiEvidence]::GetWindowDpiAwarenessContext($main),[IntPtr](-4))
    if (-not $pmv2) { throw "$Label main HWND is outside the Per-Monitor V2 context." }
    Start-Sleep -Milliseconds 280
    Capture "$modeName-$Label-overview" $displayBounds
    $count = Find-Control $main 40
    if ($count -eq [IntPtr]::Zero) { throw "$Label countdown window is missing." }
    $digit = [EBR_DISPLAY_NATIVE]::Bounds($count)
    $margin = [Math]::Round(24*$dpi/96)
    $crop = [Drawing.Rectangle]::Intersect($displayBounds,
      [Drawing.Rectangle]::FromLTRB($digit.Left-$margin,$digit.Top-$margin,$digit.Right+$margin,$digit.Bottom+$margin))
    if ($crop.Width -gt 0 -and $crop.Height -gt 0) { Capture "$modeName-$Label-countdown-detail" $crop }
    Select-Page $main 12
    Wait-For { (Find-Control $main 100) -ne [IntPtr]::Zero } "$Label settings fields"
    Start-Sleep -Milliseconds 180
    Capture "$modeName-$Label-settings" $displayBounds
    Select-Page $main 11
    Wait-For { (Find-Control $main 30) -ne [IntPtr]::Zero } "$Label history controls"
    Start-Sleep -Milliseconds 180
    Capture "$modeName-$Label-history" $displayBounds
    $rect = [EBR_DISPLAY_NATIVE]::Bounds($main)
    $textScale = [Microsoft.Win32.Registry]::GetValue('HKEY_CURRENT_USER\Software\Microsoft\Accessibility','TextScaleFactor',100)
    $records.Add([pscustomobject]@{
      Executable=$Label
      SHA256=(Get-FileHash -LiteralPath $Executable).Hash.ToLowerInvariant()
      DisplayWidth=$CurrentMode.dmPelsWidth
      DisplayHeight=$CurrentMode.dmPelsHeight
      ReportedRefreshHz=$CurrentMode.dmDisplayFrequency
      WindowDpi=$dpi
      EffectiveDisplayScalePercent=100*$dpi/96
      PerMonitorV2=$pmv2
      WindowsTextScaleSetting=if ($null -eq $textScale) {100} else {$textScale}
      MaximizedBounds=$rect
      DetailCropWidth=$crop.Width
      DetailCropHeight=$crop.Height
    })
    if ($CheckMonitors) {
      foreach ($screen in [Windows.Forms.Screen]::AllScreens | Where-Object { $_.DeviceName -cne $device }) {
        $null = [EbrDpiEvidence]::ShowWindow($main,9)
        $originDevice = [Windows.Forms.Screen]::FromHandle($main).DeviceName
        $originDpi = [EbrReminderFixture]::GetDpiForWindow($main)
        $work = $screen.WorkingArea
        $width = [Math]::Min(700,$work.Width)
        $height = [Math]::Min(580,$work.Height)
        $x = $work.Left + [int](($work.Width-$width)/2)
        $y = $work.Top + [int](($work.Height-$height)/2)
        if (-not [EbrDpiEvidence]::SetWindowPos($main,[IntPtr]::Zero,$x,$y,$width,$height,0x0014)) {
          throw "$Label could not move to the secondary display."
        }
        Wait-For { [Windows.Forms.Screen]::FromHandle($main).DeviceName -ceq $screen.DeviceName } "$Label secondary display"
        $secondaryDpi = [EbrReminderFixture]::GetDpiForWindow($main)
        if (-not [EBR_DISPLAY_NATIVE]::Responsive($main)) { throw "$Label stopped responding on the secondary display." }
        $mixedDpi.Add([pscustomobject]@{
          Executable=$Label
          FromDisplay=$originDevice
          ToDisplay=$screen.DeviceName
          FromDpi=$originDpi
          ToDpi=$secondaryDpi
          DifferentDpi=$secondaryDpi -ne $originDpi
        })
      }
    }
  } finally {
    if (-not $app.HasExited) {
      $window = [EBR_DISPLAY_NATIVE]::FindProcessWindow($app.Id,'EyeBreakReminder.Native')
      if ($window -ne [IntPtr]::Zero) {
        $null = [EBR_DISPLAY_NATIVE]::PostMessageW($window,$exitMessage,[IntPtr]::Zero,[IntPtr]::Zero)
      }
      if (-not $app.WaitForExit(3000)) { Stop-Process -Id $app.Id -Force }
    }
    $app.Dispose()
  }
}

try {
  $available = @{}
  $original = Mode -1
  if ($null -eq $original) { throw "The hosted display device $device did not report its current mode." }
  for ($index=0; $index -lt 256; $index++) {
    $entry = Mode $index
    if ($null -eq $entry) { break }
    $available[(Mode-Name $entry)] = $entry
  }
  $originalName = Mode-Name $original
  $null = New-Item -ItemType Directory -Path $profile
  $createdProfile = $true
  Compare-App 'published' $published $original $true
  Compare-App 'development' $development $original $true
  $alternatives = @($requestedModes | Where-Object { $_ -cne $originalName -and $available.ContainsKey($_) })
  if (-not $alternatives.Count) {
    $alternatives = @($available.Keys | Where-Object {
      $_ -cne $originalName -and $available[$_].dmPelsWidth -ge 1024 -and $available[$_].dmPelsHeight -ge 600
    } | Sort-Object { [double]$available[$_].dmPelsWidth * $available[$_].dmPelsHeight } -Descending | Select-Object -First 1)
  }
  foreach ($name in $alternatives) {
    $requested = [EBR_DISPLAY_NATIVE]::NewMode()
    $requested.dmFields = 0x00080000 -bor 0x00100000
    $requested.dmPelsWidth = $available[$name].dmPelsWidth
    $requested.dmPelsHeight = $available[$name].dmPelsHeight
    $testResult = Set-Mode $requested 2
    $applyResult = $null
    if ($testResult -eq 0) { $applyResult = Set-Mode $requested 0 }
    $attempts.Add([pscustomobject]@{Mode=$name; TestResult=$testResult; ApplyResult=$applyResult})
    if ($null -eq $applyResult -or $applyResult -ne 0) { continue }
    $changedDisplay = $true
    Wait-For { (Mode-Name (Mode -1)) -ceq $name } "actual display mode $name"
    Start-Sleep -Milliseconds 400
    $current = Mode -1
    Compare-App 'published' $published $current $false
    Compare-App 'development' $development $current $false
  }
} catch {
  $failed = $true
  $failureMessage = $_.Exception.Message
  throw
} finally {
  if ($changedDisplay) {
    $restored = Set-Mode $original 0
    if ($restored -eq 0) {
      try { Wait-For { (Mode-Name (Mode -1)) -ceq (Mode-Name $original) } 'original display mode restoration' }
      catch { $restored = $_.Exception.Message }
    }
  }
  $null = [EbrDpiEvidence]::SetThreadDpiAwarenessContext($originalContext)
  if ($createdProfile -and (Test-Path -LiteralPath $profile)) {
    $actualProfile = Get-Item -LiteralPath $profile -Force
    $expectedProfile = [IO.Path]::Combine($profileRoot,'EyeBreakReminder')
    if ($actualProfile.FullName -ine $expectedProfile -or
        ($actualProfile.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
      throw 'The disposable profile path changed unexpectedly before cleanup.'
    }
    Remove-Item -LiteralPath $actualProfile.FullName -Recurse -Force
  }
  [ordered]@{
    SourceCommit=$env:GITHUB_SHA
    Status=if ($failed -or ($changedDisplay -and $restored -ne 0)) {'FAIL'} else {'PASS'}
    Failure=$failureMessage
    OriginalMode=if ($null -ne $original) {Mode-Name $original}
    RequestedModes=$requestedModes
    DriverExposedModes=@($available.Keys | Sort-Object)
    DisplayModeAttempts=$attempts
    OriginalModeRestoreResult=$restored
    DistinctObservedWindowDpi=@($records.WindowDpi | Sort-Object -Unique)
    MeasuredWindows=$records
    MonitorCount=[Windows.Forms.Screen]::AllScreens.Count
    MonitorMoves=$mixedDpi
    DisplayScaleMethod='Observed only. No effective DPI or text-scale preference was changed by this probe.'
    CaptureMethod='Direct screen pixels in PNG at each reported display mode. Countdown crops retain source pixel dimensions.'
  } | ConvertTo-Json -Depth 9 | Set-Content -LiteralPath (Join-Path $evidence 'display-dpi-results.json') -Encoding UTF8
  if ($changedDisplay -and $restored -ne 0) { throw "Could not restore the hosted desktop mode. Result: $restored" }
}
