param([Parameter(Mandatory)][string]$PackageDirectory,[Parameter(Mandatory)][string]$EvidenceDirectory)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or $env:RUNNER_OS -cne 'Windows'){
    throw 'Missing-runtime fixture requires a disposable GitHub-hosted Windows runner.'
}
$installer=Join-Path $PackageDirectory 'EyeBreakReminder-Setup-x64.exe'
$exe=Join-Path $PackageDirectory 'EyeBreakReminder.exe'
$data=Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'EyeBreakReminder'
$target=Join-Path $env:RUNNER_TEMP ('ebr-runtime-absent-'+[guid]::NewGuid().ToString('N'))
$registered='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\EyeBreakReminder'
if((Test-Path -LiteralPath $data) -or (Test-Path -LiteralPath $registered)){throw 'Existing application data or registration'}
[void](New-Item -ItemType Directory -Path $EvidenceDirectory -Force)
$runtimeKey='Software\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}'
$machine=[Microsoft.Win32.RegistryKey]::OpenBaseKey('LocalMachine','Registry32')
$user=[Microsoft.Win32.RegistryKey]::OpenBaseKey('CurrentUser','Default')
$locations=@($machine.OpenSubKey($runtimeKey,$true),$user.OpenSubKey($runtimeKey,$true))
$registration=@(foreach($entry in $locations){
    if($entry -and $entry.GetValueNames() -contains 'pv'){
        [pscustomobject]@{Key=$entry;Value=$entry.GetValue('pv');Kind=$entry.GetValueKind('pv')}
    }
})
$changed=[Collections.Generic.List[object]]::new()
$rules=[Collections.Generic.List[string]]::new()
$report=[ordered]@{MissingFixture='Evergreen version registration absent; runtime binaries retained';OutboundBlocks=@();InstallerExit=$null;ApplicationExit=$null;NoInstallFootprint=$false;Restored=$false}
function Exit-Code([string]$file,[string]$arguments){
    $proc=Start-Process -FilePath $file -ArgumentList $arguments -PassThru
    if(!$proc.WaitForExit(20000)){$proc.Kill();throw 'Application did not terminate at prerequisite gate'}
    $proc.ExitCode
}
try {
    if(!$registration.Count){throw 'Unable to create a controlled missing-registration fixture from this runner'}
    $networkProfiles=@(Get-NetConnectionProfile)
    if(!$networkProfiles.Count){throw 'Cannot identify the active network profile'}
    $profileNames=@($networkProfiles | ForEach-Object {if($_.NetworkCategory -eq 'DomainAuthenticated'){'Domain'}else{[string]$_.NetworkCategory}} | Select-Object -Unique)
    foreach($profileName in $profileNames){
        if((Get-NetFirewallProfile -Name $profileName -PolicyStore ActiveStore).Enabled -ne $true){
            throw "Outbound blocking cannot be verified on the active $profileName profile"
        }
    }
    foreach($program in $installer,$exe){
        $name='EBR-Offline-'+[guid]::NewGuid().ToString('N')
        [void](New-NetFirewallRule -Name $name -DisplayName $name -Direction Outbound -Program $program -Action Block -Profile Any)
        $rules.Add($name)
        $report.OutboundBlocks+=@(Get-NetFirewallRule -Name $name -PolicyStore ActiveStore | Select-Object Name,Enabled,Direction,Action)
    }
    foreach($entry in $registration){
        $changed.Add($entry)
        $entry.Key.DeleteValue('pv')
    }
    foreach($entry in $registration){
        if($entry.Key.GetValueNames() -contains 'pv'){throw 'Unable to simulate missing registration'}
    }
    $report.InstallerExit=Exit-Code $installer "/S /D=$target"
    # The coordinator startup path has no UI in this case. Test the exact shipped EXE.
    $report.ApplicationExit=Exit-Code $exe ("--update-confirm "+[guid]::NewGuid().ToString())
    $report.NoInstallFootprint=!(Test-Path -LiteralPath $target) -and !(Test-Path -LiteralPath $data) -and !(Test-Path -LiteralPath $registered)
    if($report.InstallerExit -ne 3 -or $report.ApplicationExit -ne 3 -or !$report.NoInstallFootprint){throw 'Missing-runtime prerequisite did not fail safely'}
} finally {
    $restored=$true
    foreach($entry in $changed){
        try{$entry.Key.SetValue('pv',$entry.Value,$entry.Kind);if($entry.Key.GetValue('pv') -cne $entry.Value){$restored=$false}}catch{$restored=$false}
    }
    foreach($rule in $rules){
        try{Remove-NetFirewallRule -Name $rule -ErrorAction Stop}catch{$restored=$false}
    }
    $report.Restored=$restored
    foreach($entry in $locations){if($entry){$entry.Dispose()}}
    $machine.Dispose()
    $user.Dispose()
    $report | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $EvidenceDirectory 'missing-runtime-offline.json') -Encoding utf8
    if(!$restored){throw 'Could not restore disposable runner fixture state'}
}
