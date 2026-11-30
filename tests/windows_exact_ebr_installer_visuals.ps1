param(
    [Parameter(Mandatory)][string]$Setup,
    [Parameter(Mandatory)][string]$Version,
    [Parameter(Mandatory)][string]$ExecutableHash
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or
    $env:RUNNER_OS -cne 'Windows' -or -not [Environment]::UserInteractive) {
    throw 'Run only on a disposable interactive GitHub-hosted Windows runner.'
}
$install = Join-Path $env:RUNNER_TEMP 'ebr-wizard-install'
$evidence = Join-Path $env:RUNNER_TEMP 'ebr-installer-evidence'
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\EyeBreakReminder'
$profile = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'EyeBreakReminder'
if ((Test-Path -LiteralPath $install) -or (Test-Path -LiteralPath $profile) -or (Test-Path -LiteralPath $key)) {
    throw 'A clean isolated profile is required.'
}
$null = New-Item -ItemType Directory -Path $evidence
Add-Type -Path (Join-Path $PSScriptRoot 'windows_intelligent_reminders_fixture.cs')
Add-Type -AssemblyName System.Drawing

function Wait-For([scriptblock]$Probe,[string]$Description) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        $result = & $Probe
        if ($result) { return $result }
        Start-Sleep -Milliseconds 100
    } while ($timer.Elapsed.TotalSeconds -lt 25)
    throw "The installer did not expose $Description."
}
function Visible-Children {
    foreach ($window in [EbrReminderFixture]::Children($script:wizard)) {
        if ([EbrReminderFixture]::IsWindowVisible($window)) { $window }
    }
}
function Advance([string]$Text) {
    $button = Wait-For {
        Visible-Children | Where-Object {
            [EbrReminderFixture]::Class($_) -ceq 'Button' -and
            [EbrReminderFixture]::GetParent($_) -eq $script:wizard -and
            ([EbrReminderFixture]::Text($_) -replace '&','') -match $Text -and
            [EbrReminderFixture]::IsWindowEnabled($_)
        } | Select-Object -First 1
    } "an enabled $Text button"
    $null = [EbrReminderFixture]::PostMessageW($button,0x00F5,[IntPtr]::Zero,[IntPtr]::Zero)
}
function Capture([string]$Page) {
    $null = [EbrReminderFixture]::Activate($script:wizard)
    $rect = [EbrReminderFixture+Rect]::new()
    if (-not [EbrReminderFixture]::GetWindowRect($script:wizard,[ref]$rect)) { throw 'Missing wizard bounds.' }
    $image = [Drawing.Bitmap]::new($rect.Right-$rect.Left,$rect.Bottom-$rect.Top)
    $graphics = [Drawing.Graphics]::FromImage($image)
    try {
        $dc = $graphics.GetHdc()
        try {
            if (-not [EbrReminderFixture]::PrintWindow($script:wizard,$dc,2)) { throw "Could not render $Page." }
        } finally { $graphics.ReleaseHdc($dc) }
        $image.Save((Join-Path $evidence "$Page.png"),[Drawing.Imaging.ImageFormat]::Png)
    } finally { $graphics.Dispose(); $image.Dispose() }
}

$app = Start-Process -FilePath $Setup -ArgumentList "/D=$install" -PassThru
$script:wizard = Wait-For {
    [EbrReminderFixture]::Windows($app.Id,'#32770') | Where-Object {
        [EbrReminderFixture]::IsWindowVisible($_) -and
        [EbrReminderFixture]::Text($_) -like '*Eye Break Reminder*'
    } | Select-Object -First 1
} 'the visible Eye Break Reminder NSIS window'
Capture '01-welcome'
Advance '^Next\s*>?$'
$null = Wait-For {
    Visible-Children | Where-Object { [EbrReminderFixture]::Class($_) -ceq 'Edit' } | Select-Object -First 1
} 'the destination directory field'
Capture '02-directory'
Advance '^Next\s*>?$'
$null = Wait-For {
    Visible-Children | Where-Object { [EbrReminderFixture]::Class($_) -ceq 'SysTreeView32' } | Select-Object -First 1
} 'the component selection tree'
Capture '03-components'
Advance '^Install$'
$launch = Wait-For {
    Visible-Children | Where-Object {
        [EbrReminderFixture]::Class($_) -ceq 'Button' -and
        ([EbrReminderFixture]::Text($_) -replace '&','') -match '^(Run|Open) Eye Break Reminder$'
    } | Select-Object -First 1
} 'the finish-page application launch checkbox'
Capture '04-finish'
$null = [EbrReminderFixture]::Send($launch,0x00F1,[IntPtr]::Zero,[IntPtr]::Zero)
Advance '^Finish$'
if (-not $app.WaitForExit(20000) -or $app.ExitCode -ne 0) { throw 'Interactive setup did not exit successfully.' }
$exe = Join-Path $install 'EyeBreakReminder.exe'
$uninstall = Join-Path $install 'Uninstall.exe'
$digest = (Get-FileHash -LiteralPath $exe).Hash
if ($digest -ine $ExecutableHash -or (Get-ItemProperty -LiteralPath $key).DisplayVersion -cne $Version) {
    throw 'Installed executable or Installed Apps version mismatch.'
}
$footprint = (Get-ChildItem -LiteralPath $install -File -Recurse | Measure-Object Length -Sum).Sum
$null = New-Item -ItemType Directory -Path $profile
$settings = Join-Path $profile 'settings.ini'
[IO.File]::WriteAllText($settings,"workMinutes=37")
$history = Join-Path $profile 'history.dat'
[IO.File]::WriteAllText($history,"$([DateTimeOffset]::UtcNow.ToUnixTimeSeconds()) 1 20")
$remover = Start-Process -FilePath $uninstall -ArgumentList '/S' -PassThru
$null = Wait-For { -not (Test-Path -LiteralPath $key) -and -not (Test-Path -LiteralPath $exe) } 'uninstaller cleanup'
if ((Get-Content -LiteralPath $settings -Raw) -cne 'workMinutes=37' -or
    (Get-Content -LiteralPath $history -Raw) -notmatch '^\d+ 1 20$') {
    throw 'Silent uninstall changed the synthetic preferences or history.'
}
[ordered]@{
    Version = $Version
    ExecutableSHA256 = $digest.ToLowerInvariant()
    InstalledFileBytes = $footprint
    InteractiveInstall = 'PASS'
    SilentUninstallWithDataRetention = 'PASS'
} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $evidence 'verification.json') -Encoding utf8
