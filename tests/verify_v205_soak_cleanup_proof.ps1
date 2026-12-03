function Get-VerifiedSoakCleanupRun {
    param($Identity, [string]$Repository, [string]$Branch, [string]$RunId, [string]$Commit)
    if ($RunId -notmatch '^\d+$' -or $Commit -cnotmatch '^[0-9a-f]{40}$') { throw 'Invalid cleanup recovery pointer.' }
    $base = "repos/$Repository/actions"
    $recovery = gh api "$base/runs/$RunId" | ConvertFrom-Json
    if ($LASTEXITCODE -or $recovery.status -cne 'completed' -or $recovery.conclusion -cne 'success' -or
        $recovery.head_sha -cne $Commit -or $recovery.head_branch -cne $Branch -or
        $recovery.path -cne '.github/workflows/windows-v2.0.5-soak-cleanup-recovery.yml') {
        throw 'The targeted cleanup recovery has not passed on the expected source.'
    }
    $jobs = gh api "$base/runs/$RunId/attempts/$($recovery.run_attempt)/jobs?per_page=100" | ConvertFrom-Json
    if ($LASTEXITCODE -or $jobs.total_count -ne 1 -or $jobs.jobs[0].name -cne 'verify-soak-cleanup' -or
        $jobs.jobs[0].status -cne 'completed' -or $jobs.jobs[0].conclusion -cne 'success') {
        throw 'The targeted cleanup job is missing or unsuccessful.'
    }
    $original = gh api "$base/artifacts/$($Identity.original_soak_artifact_id)" | ConvertFrom-Json
    if ($LASTEXITCODE -or $original.expired -or $original.workflow_run.head_sha -cne $Identity.frozen_commit -or
        [string]$original.workflow_run.id -cne $Identity.frozen_run_id -or
        $original.name -cne "eye-break-reminder-v2.0.5-candidate-established-resource-soak-$($Identity.frozen_run_id)") {
        throw 'The original resource soak evidence is missing or has the wrong identity.'
    }
    $artifacts = gh api "$base/runs/$RunId/artifacts?per_page=100" | ConvertFrom-Json
    $proof = @($artifacts.artifacts | Where-Object {
        $_.name -ceq 'eye-break-reminder-v2.0.5-soak-cleanup-recovery' -and -not $_.expired -and
        [string]$_.workflow_run.id -ceq $RunId -and $_.workflow_run.head_sha -ceq $Commit
    })
    if ($LASTEXITCODE -or $proof.Count -ne 1) { throw 'The targeted cleanup evidence is missing or ambiguous.' }
    return [string]$proof[0].id
}

function Assert-SoakCleanupEvidence {
    param($Identity, [string]$OriginalDirectory, [string]$RecoveryReport, [string]$ExecutableSha256)
    $hashes = @{
        'soak-summary.json' = $Identity.summary_sha256
        'resource-time-series.csv' = $Identity.metrics_sha256
        'cycle-results.csv' = $Identity.cycle_results_sha256
    }
    foreach ($name in $hashes.Keys) {
        if ((Get-FileHash -LiteralPath (Join-Path $OriginalDirectory $name)).Hash -ine $hashes[$name]) {
            throw "Original soak evidence differs: $name"
        }
    }
    $summary = Get-Content -LiteralPath (Join-Path $OriginalDirectory 'soak-summary.json') -Raw | ConvertFrom-Json
    $failed = @($summary.Events | Where-Object Status -ceq 'FAIL')
    $proof = Get-Content -LiteralPath $RecoveryReport -Raw | ConvertFrom-Json
    if ($ExecutableSha256 -cne $Identity.executable_sha256 -or
        $summary.Version -cne '2.0.5' -or $summary.SHA256 -cne $ExecutableSha256 -or
        $summary.ExpectedBehavior -cne 'NoGrowth' -or $summary.RequestedCycles -ne 110 -or
        $summary.CompletedCycles -ne 110 -or $summary.NotTested -ne 0 -or $summary.DiagnosticTelemetryComplete -ne $true -or
        $summary.Fail -ne 1 -or $failed.Count -ne 1 -or $failed[0].Name -cne 'Isolated app data cleanup' -or
        $proof.OriginalFailure.Name -cne $failed[0].Name -or $proof.OriginalFailure.Details -cne $failed[0].Details -or
        $proof.OriginalFailure.Status -cne 'FAIL' -or $proof.Status -cne 'PASS' -or
        $proof.FrozenCommit -cne $Identity.frozen_commit -or $proof.FrozenRunId -cne $Identity.frozen_run_id -or
        $proof.FrozenExecutableSHA256 -cne $ExecutableSha256 -or $proof.OriginalSoakJobId -cne $Identity.original_soak_job_id -or
        $proof.OriginalSoakArtifactId -cne $Identity.original_soak_artifact_id -or
        $proof.OriginalSummarySHA256 -cne $Identity.summary_sha256 -or $proof.OriginalMetricsSHA256 -cne $Identity.metrics_sha256 -or
        $proof.OriginalCyclesSHA256 -cne $Identity.cycle_results_sha256 -or
        $proof.CompletedCycles -ne 110 -or $proof.DiagnosticTelemetryComplete -ne $true -or
        $proof.CleanupProfileRemoved -ne $true -or $proof.CleanupAttempts -lt 2 -or $proof.CleanupAttempts -gt 4 -or
        $proof.AccessDeniedPropagated -ne $true -or $proof.OriginalTelemetryValidation -cne 'PASS') {
        throw 'The original soak and targeted recovery do not certify the exact frozen executable.'
    }
}
