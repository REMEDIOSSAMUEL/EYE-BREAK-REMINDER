function Assert-V206OriginalSoak($Identity, [string]$Directory, [string]$ExecutableHash) {
    $files = @{
        'soak-summary.json' = $Identity.summary_sha256
        'resource-time-series.csv' = $Identity.metrics_sha256
        'cycle-results.csv' = $Identity.cycle_results_sha256
    }
    foreach ($name in $files.Keys) {
        if ((Get-FileHash -LiteralPath (Join-Path $Directory $name)).Hash -ine $files[$name]) { throw "Original soak evidence differs for $name" }
    }
    $summary = Get-Content -LiteralPath (Join-Path $Directory 'soak-summary.json') -Raw | ConvertFrom-Json
    $failures = @($summary.Events | Where-Object Status -CEQ FAIL)
    $pickerEvents = @($summary.Events | Where-Object Name -Match '^Cycle \d+ (Work|Break) picker (OK|Cancel) ')
    $missed = @($failures | Where-Object Name -CEQ 'Cycle 2 Break picker OK persists selected RGB')
    $coverage = @($failures | Where-Object Name -CEQ 'Combined soak completed at least 110 reminder cycles and 100 native picker operations with both OK and Cancel')
    $nextBreakPicker = @($pickerEvents | Where-Object Name -CEQ 'Cycle 4 Break picker Cancel preserves saved RGB')
    if ($ExecutableHash -cne $Identity.executable_sha256 -or $summary.SHA256 -cne $ExecutableHash -or
        $summary.Version -cne '2.0.6' -or $summary.ExpectedBehavior -cne 'NoGrowth' -or $summary.RequestedCycles -ne 110 -or
        $summary.CompletedCycles -ne 110 -or $summary.NotTested -ne 0 -or $summary.DiagnosticTelemetryComplete -ne $true -or
        $summary.Fail -ne 2 -or $failures.Count -ne 2 -or $missed.Count -ne 1 -or $coverage.Count -ne 1 -or
        $coverage[0].Details.PickerOk -ne 49 -or $coverage[0].Details.PickerCancel -ne 50 -or $coverage[0].Details.PickerTotal -ne 99 -or
        $pickerEvents.Count -ne 100 -or $nextBreakPicker.Count -ne 1 -or $nextBreakPicker[0].Status -cne 'PASS' -or
        $missed[0].Details.Accepted -ne $true -or $missed[0].Details.ExpectedCustom -cne '1' -or
        $missed[0].Details.ExpectedColor -cne '16347926' -or $missed[0].Details.ActualCustom -cne '0' -or
        $nextBreakPicker[0].Details.Accepted -ne $false -or $nextBreakPicker[0].Details.ExpectedCustom -cne '1' -or
        $nextBreakPicker[0].Details.ExpectedColor -cne '16347926' -or $nextBreakPicker[0].Details.ActualColor -cne '16347926') {
        throw 'Original evidence does not show a completed soak with the exact picker observation race.'
    }
    foreach ($cycle in 1..100) {
        $events = @($pickerEvents | Where-Object Name -Like "Cycle $cycle *")
        if ($events.Count -ne 1 -or ($cycle -ne 2 -and $events[0].Status -cne 'PASS')) { throw "Incomplete original picker coverage for cycle $cycle" }
    }
    # Cycle 4 captured its expected Break color before opening the picker. Cycle 2 is the only preceding Break OK.
    return $summary
}

function Assert-V206PickerProbe($Identity, [string]$Path, [string]$ExecutableHash) {
    $probe = Get-Content -LiteralPath $Path -Raw | ConvertFrom-Json
    $names = @('Cycle 1 Work picker OK persists selected RGB','Cycle 2 Break picker OK persists selected RGB',
        'Cycle 3 Work picker Cancel preserves saved RGB','Cycle 4 Break picker Cancel preserves saved RGB')
    $pickers = @($probe.Events | Where-Object Name -Match '^Cycle \d+ (Work|Break) picker (OK|Cancel) ')
    $cleanup = @($probe.Events | Where-Object Name -CEQ 'Isolated app data cleanup')
    if ($probe.Mode -cne 'Focused picker persistence' -or $probe.Version -cne '2.0.6' -or
        $probe.SHA256 -cne $ExecutableHash -or $ExecutableHash -cne $Identity.executable_sha256 -or
        $probe.CompletedCycles -ne 4 -or $probe.Fail -ne 0 -or $probe.NotTested -ne 0 -or
        $cleanup.Count -ne 1 -or $cleanup[0].Status -cne 'PASS' -or
        (Compare-Object $names @($pickers.Name) -CaseSensitive) -or @($pickers | Where-Object Status -CNE PASS).Count) {
        throw 'The targeted picker persistence probe did not pass on the exact frozen executable.'
    }
    return $probe
}

function Assert-V206SoakRecovery($Identity, [string]$OriginalDirectory, [string]$RecoveryDirectory, [string]$ExecutableHash) {
    $null = Assert-V206OriginalSoak $Identity $OriginalDirectory $ExecutableHash
    $null = Assert-V206PickerProbe $Identity (Join-Path $RecoveryDirectory 'picker-probe\soak-summary.json') $ExecutableHash
    $threads = Get-Content -LiteralPath (Join-Path $RecoveryDirectory 'resource\resource-thread-summary-verification.json') -Raw | ConvertFrom-Json
    $proof = Get-Content -LiteralPath (Join-Path $RecoveryDirectory 'picker-recovery-proof.json') -Raw | ConvertFrom-Json
    if ($threads.Status -cne 'PASS' -or $threads.CandidateExecutableSHA256 -cne $ExecutableHash -or
        $threads.TraceSHA256 -ine $Identity.metrics_sha256 -or $threads.CycleRows -ne 110 -or
        $proof.Status -cne 'PASS' -or $proof.OriginalSoakJobId -ne $Identity.original_soak_job_id -or
        $proof.OriginalSoakArtifactId -ne $Identity.original_soak_artifact_id -or $proof.FrozenCommit -cne $Identity.frozen_commit -or
        $proof.FrozenExecutableSHA256 -cne $ExecutableHash -or $proof.OriginalReminderCycles -ne 110 -or
        $proof.PickerOperations -ne 100 -or $proof.PickerOk -ne 50 -or $proof.PickerCancel -ne 50) {
        throw 'The targeted recovery and original telemetry do not certify the complete workload.'
    }
}
