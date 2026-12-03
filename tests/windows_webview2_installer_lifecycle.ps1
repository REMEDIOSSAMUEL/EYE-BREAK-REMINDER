param(
    [Parameter(Mandatory)][string]$PackageDirectory,
    [Parameter(Mandatory)][string]$EvidenceDirectory,
    [string]$ExpectedProductVersion='2.0.3'
)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or $env:RUNNER_OS -cne 'Windows'){
    throw 'Installer lifecycle requires a disposable GitHub-hosted Windows runner.'
}
$setup=Join-Path $PackageDirectory 'EyeBreakReminder-Setup-x64.exe'
$standalone=Join-Path $PackageDirectory 'EyeBreakReminder.exe'
$target=Join-Path $env:RUNNER_TEMP ('ebr-install-'+[guid]::NewGuid().ToString('N'))
$appData=Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'EyeBreakReminder'
$key='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\EyeBreakReminder'
if((Test-Path -LiteralPath $appData) -or (Test-Path -LiteralPath $key)){
    throw 'Existing application data or registration is present.'
}
if((Get-Item -LiteralPath $setup).VersionInfo.ProductVersion -cne $ExpectedProductVersion){throw 'Unexpected installer version'}
[void](New-Item -ItemType Directory -Path $EvidenceDirectory -Force)
$report=[ordered]@{Version=$ExpectedProductVersion;SetupHash=(Get-FileHash -LiteralPath $setup).Hash;InstallExitCode=$null;
    AppHashMatched=$false;RegistrationVersion=$null;UninstallExitCode=$null;DataPreserved=$false}
function Invoke-Package([string]$exe,[string]$arguments) {
    $process=Start-Process -FilePath $exe -ArgumentList $arguments -PassThru
    if(!$process.WaitForExit(60000)){
        $process.Kill()
        throw "Timed out running $exe"
    }
    $process.ExitCode
}
try{
    # NSIS requires the unquoted /D option, including any spaces, to be last.
    $report.InstallExitCode=Invoke-Package $setup "/S /D=$target"
    if($report.InstallExitCode -ne 0){throw "Install exited $($report.InstallExitCode)"}
    $installed=Join-Path $target 'EyeBreakReminder.exe'
    $report.AppHashMatched=(Get-FileHash -LiteralPath $installed).Hash -ceq (Get-FileHash -LiteralPath $standalone).Hash
    $report.RegistrationVersion=(Get-ItemProperty -LiteralPath $key).DisplayVersion
    if(!$report.AppHashMatched -or $report.RegistrationVersion -cne $ExpectedProductVersion){throw 'Installed payload or registration version differs'}
    [void](New-Item -ItemType Directory -Path $appData)
    [IO.File]::WriteAllText((Join-Path $appData 'settings.ini'),"workMinutes=31`n")
    $stamp=[DateTimeOffset]::UtcNow.ToUnixTimeSeconds()-120
    [IO.File]::WriteAllText((Join-Path $appData 'history.dat'),"$stamp 1 20`n")
    $fixtures=@(Get-FileHash -LiteralPath (Join-Path $appData 'settings.ini'),(Join-Path $appData 'history.dat'))
    $report.UninstallExitCode=Invoke-Package (Join-Path $target 'Uninstall.exe') '/S'
    # NSIS launches its temporary uninstaller and the original process can exit first.
    $cleanup=[Diagnostics.Stopwatch]::StartNew()
    while(((Test-Path -LiteralPath $installed) -or (Test-Path -LiteralPath $key)) -and $cleanup.Elapsed.TotalSeconds -lt 25){
        Start-Sleep -Milliseconds 150
    }
    $report.PayloadRemoved=!(Test-Path -LiteralPath $installed)
    $report.RegistrationRemoved=!(Test-Path -LiteralPath $key)
    $report.DataPreserved = @($fixtures | Where-Object { (Test-Path -LiteralPath $_.Path) -and (Get-FileHash -LiteralPath $_.Path).Hash -ceq $_.Hash }).Count -eq $fixtures.Count
    if($report.UninstallExitCode -ne 0 -or
       (Test-Path -LiteralPath $installed) -or (Test-Path -LiteralPath $key) -or !$report.DataPreserved){
        throw 'Uninstall did not clean up the installation and preserve both fixture files.'
    }
} finally {
    $report | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $EvidenceDirectory 'installer-lifecycle.json') -Encoding utf8
}
