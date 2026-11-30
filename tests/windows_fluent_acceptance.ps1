param(
  [Parameter(Mandatory)][string]$ExecutablePath,
  [Parameter(Mandatory)][string]$EvidenceDirectory,
  [switch]$PublishedBaseline
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or
    $env:RUNNER_OS -cne 'Windows' -or -not [Environment]::UserInteractive) {
  throw 'Use an interactive disposable GitHub-hosted Windows runner.'
}
$evidence = [IO.Path]::GetFullPath($EvidenceDirectory)
$runnerRoot = [IO.Path]::GetFullPath($env:RUNNER_TEMP).TrimEnd('\') + '\'
if (-not $evidence.StartsWith($runnerRoot, [StringComparison]::OrdinalIgnoreCase)) { throw 'Evidence must be under RUNNER_TEMP.' }
$exe = (Resolve-Path -LiteralPath $ExecutablePath).Path
$version = (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion
$hash = (Get-FileHash -LiteralPath $exe).Hash.ToLowerInvariant()
if ($PublishedBaseline) {
  if ($version -cne '1.6.0' -or $hash -cne 'dc8c5f305366857225e727616f515d2ec133b9250b2c12a9bbf030dfdb1dba66') {
    throw 'Published baseline executable identity does not match.'
  }
} elseif ($version -cne (Get-Content (Join-Path $PSScriptRoot '../VERSION') -Raw).Trim()) {
  throw "Unexpected executable version $version."
}
$profile = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'EyeBreakReminder'
if ((Test-Path -LiteralPath $profile) -or (Get-Process -Name EyeBreakReminder -ErrorAction SilentlyContinue)) {
  throw 'Existing application data or process detected.'
}
$null = New-Item -ItemType Directory -Path $evidence
$null = New-Item -ItemType Directory -Path $profile
Add-Type -Path (Join-Path $PSScriptRoot 'windows_intelligent_reminders_fixture.cs')
Add-Type -AssemblyName System.Drawing
$exitId = [EbrReminderFixture]::RegisterWindowMessageW('EyeBreakReminder.Exit.Native.1')
$showId = [EbrReminderFixture]::RegisterWindowMessageW('EyeBreakReminder.Activate.Native.1')
$samples = [Collections.Generic.List[object]]::new()
$launches = [Collections.Generic.List[object]]::new()
$main = [IntPtr]::Zero
$app = $null

function Wait-For([scriptblock]$Condition, [string]$Name) {
  $timer = [Diagnostics.Stopwatch]::StartNew()
  do {
    if (& $Condition) { return }
    Start-Sleep -Milliseconds 20
  } until ($timer.Elapsed.TotalSeconds -gt 12)
  throw "Timed out: $Name"
}

function Find-Window([string]$Class) {
  $found = @([EbrReminderFixture]::Windows($script:app.Id,$Class) |
    Where-Object { [EbrReminderFixture]::IsWindowVisible($_) })
  if ($found.Count) { return $found[0] }
  return [IntPtr]::Zero
}

function Control([int]$Id, [IntPtr]$Root=$script:main) {
  foreach ($candidate in [EbrReminderFixture]::Children($Root)) {
    if ([EbrReminderFixture]::GetDlgCtrlID($candidate) -eq $Id -and [EbrReminderFixture]::IsWindowVisible($candidate)) {
      return $candidate
    }
  }
  throw "Visible control $Id missing."
}

function Click([int]$Id,[IntPtr]$Root=$script:main) {
  $null = [EbrReminderFixture]::Send((Control $Id $Root),0x00F5,[IntPtr]::Zero,[IntPtr]::Zero)
}

function Capture([string]$Name,[IntPtr]$Root=$script:main) {
  $null = [EbrReminderFixture]::Activate($Root)
  Wait-For { [EbrReminderFixture]::GetForegroundWindow() -eq $Root } "foreground window for $Name"
  Start-Sleep -Milliseconds 110
  $rect = [EbrReminderFixture+Rect]::new()
  if (-not [EbrReminderFixture]::GetWindowRect($Root,[ref]$rect)) { throw "Bounds unavailable: $Name" }
  $image = [Drawing.Bitmap]::new($rect.Right-$rect.Left,$rect.Bottom-$rect.Top)
  $graphics = [Drawing.Graphics]::FromImage($image)
  try {
    $dc = $graphics.GetHdc()
    try { if (-not [EbrReminderFixture]::PrintWindow($Root,$dc,2)) { throw "Rendering failed: $Name" } }
    finally { $graphics.ReleaseHdc($dc) }
    $colors = [Collections.Generic.HashSet[int]]::new()
    for ($y=10; $y -lt $image.Height; $y+=14) {
      for ($x=10; $x -lt $image.Width; $x+=14) { $null = $colors.Add($image.GetPixel($x,$y).ToArgb()) }
    }
    if ($colors.Count -lt 7) { throw "Rendered window appears blank: $Name" }
    $image.Save((Join-Path $evidence "$Name.png"),[Drawing.Imaging.ImageFormat]::Png)
  } finally { $graphics.Dispose(); $image.Dispose() }
}

function Sample([string]$Stage) {
  $app.Refresh()
  $cpu = $app.TotalProcessorTime.TotalMilliseconds
  $clock = [Diagnostics.Stopwatch]::StartNew()
  Start-Sleep -Seconds 3
  $clock.Stop()
  $app.Refresh()
  $processes = @(Get-CimInstance Win32_Process | Select-Object ProcessId,ParentProcessId)
  $pending = [Collections.Generic.Queue[uint32]]::new()
  $pending.Enqueue($app.Id)
  $tree = @()
  while ($pending.Count) {
    $idNow = $pending.Dequeue()
    $tree += Get-Process -Id $idNow -ErrorAction SilentlyContinue
    foreach ($child in $processes | Where-Object ParentProcessId -eq $idNow) { $pending.Enqueue($child.ProcessId) }
  }
  $samples.Add([pscustomobject]@{
    Stage=$Stage; CpuPercentOfOneCore=100*($app.TotalProcessorTime.TotalMilliseconds-$cpu)/$clock.Elapsed.TotalMilliseconds
    PrivateBytes=$app.PrivateMemorySize64; WorkingSetBytes=$app.WorkingSet64
    TreePrivateBytes=($tree | Measure-Object PrivateMemorySize64 -Sum).Sum
    TreeWorkingSetBytes=($tree | Measure-Object WorkingSet64 -Sum).Sum
    Processes=$tree.Count; Threads=$app.Threads.Count; Handles=$app.HandleCount
    User=[EbrReminderFixture]::GetGuiResources($app.Handle,1)
    Gdi=[EbrReminderFixture]::GetGuiResources($app.Handle,0)
  })
}

function Open-App([int]$Theme,[string]$Name) {
  $settings = @('workMinutes=20','breakSeconds=30',"theme=$Theme",'alarm=0','notifications=0',
    'autoStart=1','startup=0','tray=1','trayExplained=1','restore=0','history=1','autoCheckUpdates=0',
    'autoDownloadUpdates=0','idleDetection=0','fullscreenDetection=0','width=970','height=775',
    'customWorkAccent=1','workAccentColor=7952087','customBreakAccent=1','breakAccentColor=1547139')
  [IO.File]::WriteAllLines((Join-Path $profile 'settings.ini'),$settings)
  $timer = [Diagnostics.Stopwatch]::StartNew()
  $script:app = Start-Process -FilePath $exe -WorkingDirectory (Split-Path -Parent $exe) -PassThru
  Wait-For {
    $script:main = Find-Window 'EyeBreakReminder.Native'
    $script:main -ne [IntPtr]::Zero -and [EbrReminderFixture]::IsWindowVisible($script:main)
  } 'application window visible'
  $launches.Add([pscustomobject]@{ Name=$Name; Milliseconds=$timer.Elapsed.TotalMilliseconds
    WindowDpi=[EbrReminderFixture]::GetDpiForWindow($script:main) })
}

function Stop-App {
  if (-not $app -or $app.HasExited) { return }
  $null = [EbrReminderFixture]::PostMessageW($main,$exitId,[IntPtr]::Zero,[IntPtr]::Zero)
  if (-not $app.WaitForExit(10000)) { throw 'Owned application did not exit.' }
  if ($app.ExitCode -ne 0) { throw "Exit code $($app.ExitCode)." }
  $app.Dispose()
  $script:app = $null
}

try {
  $stamp = [DateTimeOffset]::Now.ToUnixTimeSeconds()
  [IO.File]::WriteAllLines((Join-Path $profile 'history.dat'),@("$stamp 1 20","$stamp 1 20","$stamp 0 5"))
  foreach ($theme in 2,1) {
    $mode = if ($theme -eq 2) {'dark'} else {'light'}
    Open-App $theme $mode
    Capture "$mode-overview"
    if (-not $PublishedBaseline -and [EbrReminderFixture]::Text((Control 48)) -cne '2 completed') {
      throw 'Today does not reconcile with the three synthetic outcomes.'
    }
    if ($theme -eq 2) { Sample 'visible-countdown' }
    if (-not [EbrReminderFixture]::Focus((Control 20))) { throw 'Could not focus Pause.' }
    [EbrReminderFixture]::PressKey(0x0D)
    Wait-For { [EbrReminderFixture]::Text((Control 20)) -ceq 'Resume' } 'keyboard pause'
    Capture "$mode-manual-pause"
    Click 20
    Click 12
    for ($id=130;$id -le 134;$id++) {
      Click $id
      Capture "$mode-settings-$id"
    }
    if ($theme -eq 2) { Sample 'settings-open' }
    if ($PublishedBaseline) { Click 135 } else { Click 13 }
    Capture "$mode-about"
    Click 11
    Capture "$mode-history"
    if ($theme -eq 2) { Sample 'history-open' }
    Click 10
    $null = [EbrReminderFixture]::PostMessageW((Control 22),0x00F5,[IntPtr]::Zero,[IntPtr]::Zero)
    Wait-For { (Find-Window 'EyeBreakReminder.Break') -ne [IntPtr]::Zero } 'active break'
    $breakWindow = Find-Window 'EyeBreakReminder.Break'
    Capture "$mode-break" $breakWindow
    if ($theme -eq 2) { Sample 'active-break' }
    Click 24 $breakWindow
    if ($theme -eq 2) {
      $null = [EbrReminderFixture]::PostMessageW($main,0x0010,[IntPtr]::Zero,[IntPtr]::Zero)
      Wait-For { -not [EbrReminderFixture]::IsWindowVisible($main) } 'close to tray'
      Sample 'tray-hidden'
      for ($cycle=0;$cycle -lt 10;$cycle++) {
        $null = [EbrReminderFixture]::PostMessageW($main,$showId,[IntPtr]::Zero,[IntPtr]::Zero)
        Wait-For { [EbrReminderFixture]::IsWindowVisible($main) } 'restore from tray'
        $null = [EbrReminderFixture]::PostMessageW($main,0x0010,[IntPtr]::Zero,[IntPtr]::Zero)
        Wait-For { -not [EbrReminderFixture]::IsWindowVisible($main) } 'repeat close to tray'
      }
      Sample 'tray-after-10-cycles'
    }
    Stop-App
  }
} finally {
  if ($app) {
    if (-not $app.HasExited) { $app.Kill(); $null = $app.WaitForExit(10000) }
    $app.Dispose()
  }
  $samples | Export-Csv -LiteralPath (Join-Path $evidence 'resources.csv') -NoTypeInformation
  [ordered]@{Version=$version;SHA256=$hash;ExecutableBytes=(Get-Item -LiteralPath $exe).Length;
    Launches=$launches.ToArray();Environment=[Environment]::OSVersion.VersionString} |
    ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $evidence 'startup.json') -Encoding UTF8
  # The profile was absent before this harness and only contains the synthetic fixture.
  foreach ($name in 'settings.ini','timer.dat','history.dat','settings.ini.tmp','timer.dat.tmp','history.dat.tmp') {
    $file = Join-Path $profile $name
    if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
  }
  if (@(Get-ChildItem -LiteralPath $profile -Force).Count -eq 0) { [IO.Directory]::Delete($profile) }
}
