# This cleanup handles only a test profile created on a disposable GitHub-hosted runner.
function Remove-SoakProfile([string]$Path) {
    if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or $env:RUNNER_OS -cne 'Windows') {
        throw 'Soak profile cleanup requires a disposable GitHub-hosted Windows runner.'
    }
    $expected = [IO.Path]::GetFullPath((Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'EyeBreakReminder'))
    if ([IO.Path]::GetFullPath($Path) -ine $expected) { throw 'Unexpected soak cleanup path.' }
    $profile = Join-Path $expected 'webview2-profile'
    $deadline = [DateTime]::UtcNow.AddSeconds(15)
    do {
        $webviews = @(Get-CimInstance Win32_Process -Filter "Name = 'msedgewebview2.exe'" -ErrorAction Stop)
        $owned = @($webviews | Where-Object {
            $_.CommandLine -and $_.CommandLine.IndexOf($profile,[StringComparison]::OrdinalIgnoreCase) -ge 0
        })
        if ($owned.Count -eq 0) { break }
        if ([DateTime]::UtcNow -ge $deadline) { throw 'The disposable WebView2 profile is still in use after the app exited.' }
        Start-Sleep -Milliseconds 200
    } while ($true)
    for ($attempt = 1; $attempt -le 4; ++$attempt) {
        if (-not (Test-Path -LiteralPath $expected -ErrorAction Stop)) { return $attempt }
        $item = Get-Item -LiteralPath $expected -Force -ErrorAction Stop
        if (-not $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw 'Refusing to remove a non-directory or redirected soak profile.'
        }
        try {
            Remove-Item -LiteralPath $expected -Recurse -Force -ErrorAction Stop
        } catch {
            # Chromium can remove one of its own temporary files during directory enumeration.
            # Recheck the guarded root and retry only a missing-item failure.
            if ($_.CategoryInfo.Category -ne [Management.Automation.ErrorCategory]::ObjectNotFound -and
                $_.Exception -isnot [IO.FileNotFoundException] -and $_.Exception -isnot [IO.DirectoryNotFoundException]) { throw }
            if ($attempt -eq 4 -and (Test-Path -LiteralPath $expected -ErrorAction Stop)) { throw }
        }
        if (-not (Test-Path -LiteralPath $expected -ErrorAction Stop)) { return $attempt }
        Start-Sleep -Milliseconds 250
    }
    throw 'The disposable soak profile still exists after cleanup.'
}
