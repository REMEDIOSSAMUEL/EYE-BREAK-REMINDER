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
[void](New-Item -ItemType Directory -Path $evidence)
Add-Type -Path (Join-Path $PSScriptRoot 'windows_intelligent_reminders_fixture.cs')
Add-Type -AssemblyName System.Drawing
$process = Start-Process -FilePath $installer -PassThru
try {
  $window = [IntPtr]::Zero
  $watch = [Diagnostics.Stopwatch]::StartNew()
  while ($watch.Elapsed.TotalSeconds -lt 30 -and $window -eq [IntPtr]::Zero) {
    $windows = @([EbrReminderFixture]::Windows($process.Id,'#32770') |
      Where-Object { [EbrReminderFixture]::IsWindowVisible($_) })
    if ($windows.Count) { $window = $windows[0] } else { Start-Sleep -Milliseconds 100 }
  }
  if ($window -eq [IntPtr]::Zero) { throw 'Installer wizard window was not detected.' }

  foreach ($page in @(
    @{ Name='01-welcome'; Marker='Install Eye Break Reminder' },
    @{ Name='02-directory'; Marker='Choose Install Location' },
    @{ Name='03-components'; Marker='Choose Components' }
  )) {
    $watch.Restart()
    do {
      $children = @([EbrReminderFixture]::Children($window) |
        Where-Object { [EbrReminderFixture]::IsWindowVisible($_) })
      $texts = @($children | ForEach-Object { [EbrReminderFixture]::Text($_) })
      if (($texts -join ' ') -like "*$($page.Marker)*") { break }
      Start-Sleep -Milliseconds 100
    } while ($watch.Elapsed.TotalSeconds -lt 20)
    if (($texts -join ' ') -notlike "*$($page.Marker)*") {
      throw "Installer page not detected: $($page.Name)."
    }
    [void][EbrReminderFixture]::Activate($window)
    Start-Sleep -Milliseconds 200
    $bounds = [EbrReminderFixture+Rect]::new()
    if (-not [EbrReminderFixture]::GetWindowRect($window,[ref]$bounds)) { throw 'Installer bounds unavailable.' }
    $image = [Drawing.Bitmap]::new($bounds.Right-$bounds.Left,$bounds.Bottom-$bounds.Top)
    $graphics = [Drawing.Graphics]::FromImage($image)
    try {
      $dc = $graphics.GetHdc()
      try {
        if (-not [EbrReminderFixture]::PrintWindow($window,$dc,2)) { throw 'Installer capture failed.' }
      } finally { $graphics.ReleaseHdc($dc) }
      $image.Save((Join-Path $evidence "$($page.Name).png"),[Drawing.Imaging.ImageFormat]::Png)
    } finally { $graphics.Dispose(); $image.Dispose() }
    if ($page.Name -ne '03-components') {
      $watch.Restart()
      do {
        $next = @([EbrReminderFixture]::Children($window) | Where-Object {
          [EbrReminderFixture]::IsWindowVisible($_) -and
          [EbrReminderFixture]::Class($_) -eq 'Button' -and
          [EbrReminderFixture]::Text($_) -match '(?i)^\s*&?Next\s*>?\s*$'
        } | Select-Object -First 1)
        if ($next.Count) { break }
        Start-Sleep -Milliseconds 100
      } while ($watch.Elapsed.TotalSeconds -lt 10)
      if (-not $next.Count) {
        $visible = @([EbrReminderFixture]::Children($window) |
          Where-Object { [EbrReminderFixture]::IsWindowVisible($_) } |
          ForEach-Object { [EbrReminderFixture]::Text($_) })
        throw "Next button unavailable on $($page.Name). Visible text: $($visible -join ' | ')"
      }
      [void][EbrReminderFixture]::Send($next[0],0x00F5,[IntPtr]::Zero,[IntPtr]::Zero)
    }
  }
} finally {
  # This disposable runner preview stops before the installation action.
  if (-not $process.HasExited) { $process.Kill(); [void]$process.WaitForExit(10000) }
  $process.Dispose()
}
