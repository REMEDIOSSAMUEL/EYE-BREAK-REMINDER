param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$OriginalEvidence,
    [Parameter(Mandatory)][string]$EvidenceDirectory
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or $env:RUNNER_OS -cne 'Windows') {
    throw 'The cleanup recovery runs only on a disposable GitHub-hosted Windows runner.'
}
. (Join-Path $PSScriptRoot 'windows_soak_profile_cleanup.ps1')
$root = Split-Path -Parent $PSScriptRoot
$identity = Get-Content (Join-Path $root 'release-inputs/v2.0.5/soak-cleanup-recovery.json') -Raw | ConvertFrom-Json
$proof = @{
    'soak-summary.json' = $identity.summary_sha256
    'resource-time-series.csv' = $identity.metrics_sha256
    'cycle-results.csv' = $identity.cycle_results_sha256
}
$exe = (Resolve-Path -LiteralPath $Executable).Path
if ((Get-FileHash -LiteralPath $exe).Hash -ine $identity.executable_sha256) { throw 'Wrong frozen executable.' }
foreach ($name in $proof.Keys) {
    if ((Get-FileHash -LiteralPath (Join-Path $OriginalEvidence $name)).Hash -ine $proof[$name]) {
        throw "Original soak evidence differs: $name"
    }
}
$summary = Get-Content -LiteralPath (Join-Path $OriginalEvidence 'soak-summary.json') -Raw | ConvertFrom-Json
$failed = @($summary.Events | Where-Object Status -ceq 'FAIL')
$limits = @(
    'Combined soak completed at least 110 reminder cycles and 100 native picker operations with both OK and Cancel',
    'Periodic child-process, TCP-connection and updater-staging-file telemetry collected',
    'Candidate USER-object trend remains within measured idle noise',
    'GDI-object trend has no sustained growth across reminder, picker, settings and theme cycles',
    'Process-handle trend has no sustained growth across the combined soak',
    'Private-byte trend remains bounded across the combined soak',
    'Working-set trend remains bounded across the combined soak',
    'Restart during an active break restores work state and preserves settings without replaying a break'
)
if ($summary.Version -cne '2.0.5' -or $summary.SHA256 -cne $identity.executable_sha256 -or $summary.ExpectedBehavior -cne 'NoGrowth' -or
    $summary.RequestedCycles -ne 110 -or $summary.CompletedCycles -ne 110 -or $summary.DiagnosticTelemetryComplete -ne $true -or
    $summary.NotTested -ne 0 -or $summary.Fail -ne 1 -or $failed.Count -ne 1 -or
    $failed[0].Name -cne 'Isolated app data cleanup' -or
    $failed[0].Details -notmatch "^Could not find file 'C:\\Users\\runneradmin\\AppData\\Local\\EyeBreakReminder\\webview2-profile\\EBWebView\\Default\\Network\\[0-9a-f-]+\.tmp'\.$") {
    throw 'Original run did not complete its full workload with only the identified cleanup race.'
}
foreach ($name in $limits) {
    if (@($summary.Events | Where-Object { $_.Name -ceq $name -and $_.Status -ceq 'PASS' }).Count -ne 1) {
        throw "Missing original passing assertion: $name"
    }
}
$derived = Join-Path $EvidenceDirectory 'validated-trace'
$null = New-Item -ItemType Directory -Path $derived -Force
foreach ($name in $proof.Keys) { Copy-Item -LiteralPath (Join-Path $OriginalEvidence $name) -Destination $derived }
& (Join-Path $PSScriptRoot 'windows_resource_soak_summary_tests.ps1') -EvidenceDirectory $derived -ExecutablePath $exe

$data = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'EyeBreakReminder'
$profile = Join-Path $data 'webview2-profile'
if ((Test-Path -LiteralPath $data) -or (Get-Process -Name EyeBreakReminder -ErrorAction SilentlyContinue)) {
    throw 'Expected a new disposable app profile and no existing app session.'
}
$null = New-Item -ItemType Directory -Path $data
[IO.File]::WriteAllText((Join-Path $data 'settings.ini'),"autoStart=0`ntray=0`nstartup=0`nautoCheckUpdates=0`nnotifications=0`n")
Add-Type -Namespace Ebr -Name CleanupRecoveryWindow -MemberDefinition '[System.Runtime.InteropServices.DllImport("user32.dll", EntryPoint="PostMessageW")] public static extern bool Post(System.IntPtr h,uint m,System.IntPtr w,System.IntPtr l);'
$app = Start-Process -FilePath $exe -PassThru
try {
    $deadline = [DateTime]::UtcNow.AddSeconds(30)
    do {
        $app.Refresh()
        if ($app.HasExited) { throw 'Frozen application exited before setup.' }
        if ($app.MainWindowHandle -ne [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 150
    } until ([DateTime]::UtcNow -ge $deadline)
    if ($app.MainWindowHandle -eq [IntPtr]::Zero -or
        -not [Ebr.CleanupRecoveryWindow]::Post($app.MainWindowHandle,0x111,[IntPtr]12,[IntPtr]::Zero)) {
        throw 'Could not open the frozen application Settings page.'
    }
    $deadline = [DateTime]::UtcNow.AddSeconds(30)
    do {
        $owned = @(Get-CimInstance Win32_Process -Filter "Name = 'msedgewebview2.exe'" | Where-Object {
            $_.CommandLine -and $_.CommandLine.IndexOf($profile,[StringComparison]::OrdinalIgnoreCase) -ge 0
        })
        if ($owned.Count -gt 0 -and (Test-Path -LiteralPath (Join-Path $profile 'EBWebView/Default'))) { break }
        Start-Sleep -Milliseconds 200
    } until ([DateTime]::UtcNow -ge $deadline)
    if ($owned.Count -eq 0 -or -not (Test-Path -LiteralPath (Join-Path $profile 'EBWebView/Default'))) {
        throw 'The frozen app did not create an active WebView2 profile for the cleanup probe.'
    }
} finally {
    if (!$app.HasExited) { $app.Kill() }
    if (!$app.WaitForExit(10000)) { throw 'Owned frozen app did not exit for the cleanup probe.' }
    $app.Dispose()
}

# Inject exactly the observed missing-child error before performing the real recursive removal.
# A separate attempt verifies that a permission failure is propagated, not swallowed.
$script:simulatedError = 'AccessDenied'
$script:removeCalls = 0
function Remove-Item {
    param([string]$LiteralPath,[switch]$Recurse,[switch]$Force,[string]$ErrorAction)
    ++$script:removeCalls
    if ($script:simulatedError -eq 'AccessDenied') { throw [UnauthorizedAccessException]::new('Recovery test access denial') }
    if ($script:simulatedError -eq 'VanishedChild') {
        $script:simulatedError = $null
        throw [IO.FileNotFoundException]::new('Recovery test vanished Chromium temporary file')
    }
    Microsoft.PowerShell.Management\Remove-Item -LiteralPath $LiteralPath -Recurse:$Recurse -Force:$Force -ErrorAction Stop
}
try {
    $denied = $false
    try { [void](Remove-SoakProfile $data) } catch [UnauthorizedAccessException] { $denied = $true }
    if (-not $denied -or $script:removeCalls -ne 1 -or -not (Test-Path -LiteralPath $data)) {
        throw 'Cleanup did not retain and report the simulated permission failure.'
    }
    $script:simulatedError = 'VanishedChild'
    $script:removeCalls = 0
    $attempts = Remove-SoakProfile $data
    if ($attempts -lt 2 -or $script:removeCalls -lt 2 -or (Test-Path -LiteralPath $data)) {
        throw 'The missing-child recovery did not retry and remove the complete profile.'
    }
} finally {
    Microsoft.PowerShell.Management\Remove-Item Function:\Remove-Item -ErrorAction SilentlyContinue
}
[ordered]@{
    Status='PASS'; FrozenCommit=$identity.frozen_commit; FrozenRunId=$identity.frozen_run_id
    OriginalSoakJobId=$identity.original_soak_job_id; OriginalSoakArtifactId=$identity.original_soak_artifact_id
    FrozenExecutableSHA256=$identity.executable_sha256; OriginalSummarySHA256=$identity.summary_sha256
    OriginalMetricsSHA256=$identity.metrics_sha256; OriginalCyclesSHA256=$identity.cycle_results_sha256
    CompletedCycles=$summary.CompletedCycles; DiagnosticTelemetryComplete=$summary.DiagnosticTelemetryComplete
    OriginalFailure=$failed[0]; CleanupProfileRemoved=$true; CleanupAttempts=$attempts
    AccessDeniedPropagated=$true; OriginalTelemetryValidation='PASS'
} | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $EvidenceDirectory 'soak-cleanup-recovery.json') -Encoding utf8
