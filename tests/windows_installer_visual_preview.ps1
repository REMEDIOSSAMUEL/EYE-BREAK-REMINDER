param(
  [Parameter(Mandatory)][string]$InstallerPath,
  [Parameter(Mandatory)][string]$EvidenceDirectory
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or
    $env:RUNNER_OS -cne 'Windows' -or -not [Environment]::UserInteractive) {
  throw 'Installer visual capture requires an interactive disposable GitHub-hosted Windows runner.'
}
$root = [IO.Path]::GetFullPath($env:RUNNER_TEMP).TrimEnd('\') + '\'
$evidence = [IO.Path]::GetFullPath($EvidenceDirectory)
if (-not $evidence.StartsWith($root,[StringComparison]::OrdinalIgnoreCase)) {
  throw 'Evidence must be under RUNNER_TEMP.'
}
$installer = (Resolve-Path -LiteralPath $InstallerPath).Path
$installDirectory = Join-Path $env:RUNNER_TEMP 'ebr-installer-visual-preview'
$registryPath = 'HKCU:\Software\EyeBreakReminder'
$uninstallRegistryPath = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\EyeBreakReminder'
if ((Test-Path -LiteralPath $installDirectory) -or (Test-Path -LiteralPath $registryPath) -or
    (Test-Path -LiteralPath $uninstallRegistryPath) -or
    (Get-Process -Name EyeBreakReminder -ErrorAction SilentlyContinue)) {
  throw 'The disposable runner must have no existing Eye Break Reminder installation or process.'
}
[void](New-Item -ItemType Directory -Path $evidence)
Add-Type -Path (Join-Path $PSScriptRoot 'windows_intelligent_reminders_fixture.cs')
Add-Type -AssemblyName System.Drawing
function Wizard-Children([IntPtr]$Window) {
  [EbrReminderFixture]::Children($Window) | Where-Object { [EbrReminderFixture]::IsWindowVisible($_) }
}

function Wizard-Text([IntPtr]$Window) {
  (Wizard-Children $Window | ForEach-Object { try { [EbrReminderFixture]::Text($_) } catch { } }) -join ' | '
}

function Capture-Page([IntPtr]$Window,[string]$Name,[IntPtr]$ProgressControl=[IntPtr]::Zero) {
  if ($ProgressControl -eq [IntPtr]::Zero) {
    [void][EbrReminderFixture]::Activate($Window)
    Start-Sleep -Milliseconds 200
  }
  $bounds = [EbrReminderFixture+Rect]::new()
  if (-not [EbrReminderFixture]::GetWindowRect($Window,[ref]$bounds)) { throw 'Installer bounds unavailable.' }
  $image = [Drawing.Bitmap]::new($bounds.Right-$bounds.Left,$bounds.Bottom-$bounds.Top)
  $graphics = [Drawing.Graphics]::FromImage($image)
  try {
    if ($ProgressControl -ne [IntPtr]::Zero) {
      # A screen copy does not block on the wizard thread while it is installing files.
      if ([EbrReminderFixture]::GetForegroundWindow() -ne $Window) { return $false }
      $graphics.CopyFromScreen($bounds.Left,$bounds.Top,0,0,$image.Size)
      if (-not [EbrReminderFixture]::IsWindowVisible($ProgressControl)) { return $false }
    } else {
      $dc = $graphics.GetHdc()
      try {
        if (-not [EbrReminderFixture]::PrintWindow($Window,$dc,2)) { throw 'Installer capture failed.' }
      } finally { $graphics.ReleaseHdc($dc) }
    }
    $image.Save((Join-Path $evidence "$Name.png"),[Drawing.Imaging.ImageFormat]::Png)
    return $true
  } finally { $graphics.Dispose(); $image.Dispose() }
}

function Wait-WizardPage([IntPtr]$Window,[string]$Marker,[string]$ProgressCapture='') {
  $watch = [Diagnostics.Stopwatch]::StartNew()
  $progressCaptured = $false
  do {
    if ($ProgressCapture -and -not $progressCaptured) {
      $bar = Wizard-Children $Window | Where-Object { [EbrReminderFixture]::Class($_) -eq 'msctls_progress32' } |
        Select-Object -First 1
      if ($bar) {
        try { $progressCaptured = Capture-Page $Window $ProgressCapture $bar }
        catch { Write-Warning "Transient progress page could not be captured: $($_.Exception.Message)" }
      }
    }
    if ((Wizard-Text $Window).Contains($Marker)) {
      if ($ProgressCapture -and -not $progressCaptured) { Write-Host "$ProgressCapture completed before a frame could be captured." }
      return
    }
    Start-Sleep -Milliseconds $(if ($ProgressCapture) { 20 } else { 100 })
  } while ($watch.Elapsed.TotalSeconds -lt 60)
  throw "Wizard page '$Marker' not detected. Visible text: $(Wizard-Text $Window)"
}

function Wizard-Button([IntPtr]$Window,[string]$Pattern) {
  $watch = [Diagnostics.Stopwatch]::StartNew()
  do {
    $button = Wizard-Children $Window | Where-Object {
      [EbrReminderFixture]::Class($_) -eq 'Button' -and [EbrReminderFixture]::IsWindowEnabled($_) -and
      [EbrReminderFixture]::Text($_) -match $Pattern
    } | Select-Object -First 1
    if ($button) { return $button }
    Start-Sleep -Milliseconds 100
  } while ($watch.Elapsed.TotalSeconds -lt 10)
  throw "Wizard button '$Pattern' unavailable. Visible text: $(Wizard-Text $Window)"
}

function Invoke-WizardButton([IntPtr]$Window,[string]$Pattern) {
  $button = Wizard-Button $Window $Pattern
  if (-not [EbrReminderFixture]::PostMessageW($button,0x00F5,[IntPtr]::Zero,[IntPtr]::Zero)) {
    throw "Could not invoke wizard button '$Pattern'."
  }
}

function Find-Wizard([Diagnostics.Process]$Launch,[switch]$FindExtractedUninstaller) {
  $watch = [Diagnostics.Stopwatch]::StartNew()
  $tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\') + '\'
  do {
    $owners = @($Launch)
    if ($FindExtractedUninstaller) {
      # The installed NSIS uninstaller can launch an extracted copy so it can remove itself.
      $owners += @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($Launch.Id)" | Where-Object {
        $_.ExecutablePath -and $_.ExecutablePath.StartsWith($tempRoot,[StringComparison]::OrdinalIgnoreCase) -and
        [IO.Path]::GetFileName($_.ExecutablePath) -ieq 'Un.exe' -and
        [IO.Path]::GetFileName([IO.Path]::GetDirectoryName($_.ExecutablePath)) -match '^~nsu.+\.tmp$'
      } | ForEach-Object { Get-Process -Id $_.ProcessId -ErrorAction SilentlyContinue })
    }
    foreach ($owner in $owners) {
      $window = [EbrReminderFixture]::Windows($owner.Id,'#32770') |
        Where-Object { [EbrReminderFixture]::IsWindowVisible($_) } | Select-Object -First 1
      if ($window) { return [pscustomobject]@{ Handle=$window; Process=$owner } }
    }
    Start-Sleep -Milliseconds 100
  } while ($watch.Elapsed.TotalSeconds -lt 30)
  throw "Wizard window not detected for process $($Launch.Id)."
}

$uninstaller = Join-Path $installDirectory 'Uninstall.exe'
$process = Start-Process -FilePath $installer -ArgumentList "/D=$installDirectory" -PassThru
$uninstallLaunch = $null
$uninstallWizard = $null
try {
  $window = (Find-Wizard $process).Handle
  foreach ($page in @(
    @{ Name='01-welcome'; Marker='Install Eye Break Reminder'; Button='Next' },
    @{ Name='02-directory'; Marker='Choose Install Location'; Button='Next' },
    @{ Name='03-components'; Marker='Choose Components'; Button='Install' }
  )) {
    Wait-WizardPage $window $page.Marker
    [void](Capture-Page $window $page.Name)
    Invoke-WizardButton $window "^\s*&?$($page.Button)\s*>?\s*$"
  }
  Wait-WizardPage $window 'Eye Break Reminder is ready' 'installer-progress'
  [void](Capture-Page $window '04-finish')
  $launchBox = Wizard-Button $window '^Open Eye Break Reminder$'
  [void][EbrReminderFixture]::Send($launchBox,0x00F1,[IntPtr]::Zero,[IntPtr]::Zero)
  Invoke-WizardButton $window '^\s*&?Finish\s*$'
  if (-not $process.WaitForExit(20000)) { throw 'Installer did not exit after Finish.' }
  if ($process.ExitCode -ne 0) { throw "Installer exited with code $($process.ExitCode)." }
  if (-not (Test-Path -LiteralPath (Join-Path $installDirectory 'EyeBreakReminder.exe'))) {
    throw 'Installer did not create the expected application in the disposable directory.'
  }
  $uninstallLaunch = Start-Process -FilePath $uninstaller -PassThru
  $uninstallWizard = Find-Wizard $uninstallLaunch -FindExtractedUninstaller
  $window = $uninstallWizard.Handle
  Wait-WizardPage $window 'Uninstall Eye Break Reminder'
  [void](Capture-Page $window '05-uninstall-confirm')
  Invoke-WizardButton $window '^\s*&?(Uninstall|Next)\s*>?\s*$'
  Wait-WizardPage $window 'Application data'
  $keep = Wizard-Button $window '^Keep my settings and history \(Recommended\)$'
  if ([EbrReminderFixture]::Send($keep,0x00F0,[IntPtr]::Zero,[IntPtr]::Zero).ToInt32() -ne 1) {
    throw 'The interactive uninstall wizard must default to keeping settings and history.'
  }
  [void](Capture-Page $window '06-uninstall-data')
  Invoke-WizardButton $window '^\s*&?(Uninstall|Next)\s*>?\s*$'
  Wait-WizardPage $window 'Click Finish to close Setup.' 'uninstall-progress'
  [void](Capture-Page $window '07-uninstall-finish')
  Invoke-WizardButton $window '^\s*&?Finish\s*$'
  if (-not $uninstallWizard.Process.WaitForExit(30000)) { throw 'Uninstaller did not exit after Finish.' }
  if ((Test-Path -LiteralPath (Join-Path $installDirectory 'EyeBreakReminder.exe')) -or
      (Test-Path -LiteralPath $uninstallRegistryPath)) {
    throw 'Interactive uninstall did not remove the disposable installed application and Installed Apps entry.'
  }
} finally {
  if (-not $process.HasExited) { $process.Kill(); [void]$process.WaitForExit(10000) }
  $process.Dispose()
  if ($uninstallWizard -and $uninstallWizard.Process.Id -ne $uninstallLaunch.Id) {
    if (-not $uninstallWizard.Process.HasExited) { $uninstallWizard.Process.Kill(); [void]$uninstallWizard.Process.WaitForExit(10000) }
    $uninstallWizard.Process.Dispose()
  }
  if ($uninstallLaunch) {
    if (-not $uninstallLaunch.HasExited) { $uninstallLaunch.Kill(); [void]$uninstallLaunch.WaitForExit(10000) }
    $uninstallLaunch.Dispose()
  }
  if (Test-Path -LiteralPath $uninstaller) {
    $cleanup = Start-Process -FilePath $uninstaller -ArgumentList '/S' -PassThru
    if (-not $cleanup.WaitForExit(30000) -or $cleanup.ExitCode -ne 0) {
      throw 'Disposable installer preview cleanup did not complete successfully.'
    }
    $cleanup.Dispose()
  }
}
