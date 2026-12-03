param([Parameter(Mandatory)][string]$Executable,[Parameter(Mandatory)][string]$EvidenceDirectory,
    [string]$ExpectedProductVersion='2.0.3')
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or $env:RUNNER_OS -cne 'Windows'){throw 'Requires a disposable GitHub-hosted Windows runner'}
$data=Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'EyeBreakReminder'
$profile=Join-Path $data 'webview2-profile'
if((Test-Path -LiteralPath $data) -or (Get-Process -Name EyeBreakReminder -ErrorAction SilentlyContinue)){throw 'Existing application session or data'}
if((Get-Item -LiteralPath $Executable).VersionInfo.ProductVersion -cne $ExpectedProductVersion){throw 'Unexpected test executable'}
[void](New-Item -ItemType Directory -Path $data,$EvidenceDirectory)
[IO.File]::WriteAllText((Join-Path $data 'settings.ini'),"tray=1`ntrayExplained=1`nautoStart=0`nstartup=0`nautoCheckUpdates=0`nnotifications=0`n")
Add-Type -Namespace Ebr -Name HostedWindow -MemberDefinition @"
[System.Runtime.InteropServices.DllImport("user32.dll", EntryPoint="PostMessageW")] public static extern bool Post(System.IntPtr h,uint m,System.IntPtr w,System.IntPtr l);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool IsWindowVisible(System.IntPtr h);
[System.Runtime.InteropServices.DllImport("user32.dll", CharSet=System.Runtime.InteropServices.CharSet.Unicode)] public static extern uint RegisterWindowMessage(string name);
"@
function Get-WebViewProcesses {
    @(Get-CimInstance Win32_Process -Filter "Name = 'msedgewebview2.exe'")
}
function Get-OwnedTree {
    $web=Get-WebViewProcesses
    $ids=[Collections.Generic.HashSet[int]]::new()
    [void]$ids.Add($app.Id)
    foreach($proc in $web){
        if($proc.CommandLine -and $proc.CommandLine.IndexOf($profile,[StringComparison]::OrdinalIgnoreCase) -ge 0){
            [void]$ids.Add([int]$proc.ProcessId)
        }
    }
    do{
        $before=$ids.Count
        foreach($proc in $web){
            if($ids.Contains([int]$proc.ParentProcessId)){[void]$ids.Add([int]$proc.ProcessId)}
        }
    }while($ids.Count -ne $before)
    @(Get-Process -Id @($ids) -ErrorAction SilentlyContinue | ForEach-Object{
        [pscustomobject]@{Pid=$_.Id;Name=$_.ProcessName;Start=$_.StartTime;CpuSeconds=$_.CPU;PrivateBytes=$_.PrivateMemorySize64;WorkingSetBytes=$_.WorkingSet64;Handles=$_.HandleCount;Threads=$_.Threads.Count}
    })
}
function Wait-For([scriptblock]$condition,[string]$label){
    $clock=[Diagnostics.Stopwatch]::StartNew()
    do {
        if(& $condition){return}
        Start-Sleep -Milliseconds 150
    }while($clock.Elapsed.TotalSeconds -lt 20)
    throw $label
}
$report=[ordered]@{SHA256=(Get-FileHash -LiteralPath $Executable).Hash;Visible=@();HiddenStart=@();HiddenEnd=@();Remaining=@();HiddenSeconds=$null;HiddenCpuSeconds=$null}
$app=Start-Process -FilePath $Executable -PassThru
$main=[IntPtr]::Zero
$exit=[Ebr.HostedWindow]::RegisterWindowMessage('EyeBreakReminder.Exit.Native.1')
try {
    Wait-For {$app.Refresh(); $app.MainWindowHandle -ne [IntPtr]::Zero} 'No interactive app window'
    $main=$app.MainWindowHandle
    if(![Ebr.HostedWindow]::Post($main,0x111,[IntPtr]12,[IntPtr]::Zero)){throw 'Settings navigation failed'}
    # Exclude Chromium startup from the hidden idle window.
    Wait-For {
        $ownedPids=@((Get-OwnedTree).Pid)
        $commands=@(Get-WebViewProcesses | Where-Object { $_.ProcessId -in $ownedPids } |
            ForEach-Object CommandLine)
        ($commands -match '(?:^|\s)--type=renderer(?:\s|$)').Count -gt 0 -and
            ($commands -match '(?:^|\s)--type=gpu-process(?:\s|$)').Count -gt 0
    } 'WebView2 renderer and GPU process did not start'
    Start-Sleep -Seconds 2
    $report.Visible=@(Get-OwnedTree)
    if(![Ebr.HostedWindow]::Post($main,0x0010,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Close-to-tray input failed'}
    Wait-For {![Ebr.HostedWindow]::IsWindowVisible($main)} 'Close did not hide main window'
    Start-Sleep -Seconds 3
    $sample=[Diagnostics.Stopwatch]::StartNew()
    $report.HiddenStart=@(Get-OwnedTree)
    Start-Sleep -Seconds 7
    $report.HiddenEnd=@(Get-OwnedTree)
    $report.HiddenSeconds=$sample.Elapsed.TotalSeconds
    $consumed=0.0
    foreach($proc in $report.HiddenEnd){
        $prior=$report.HiddenStart | Where-Object {$_.Pid -eq $proc.Pid -and $_.Start -eq $proc.Start} | Select-Object -First 1
        $consumed+=if($prior){$proc.CpuSeconds-$prior.CpuSeconds}else{$proc.CpuSeconds}
    }
    $report.HiddenCpuSeconds=$consumed
    if($consumed/$report.HiddenSeconds -gt 0.10){throw 'Hidden application tree used over 10% of one core during the bounded idle sample'}
    if(!$exit -or ![Ebr.HostedWindow]::Post($main,$exit,[IntPtr]::Zero,[IntPtr]::Zero) -or !$app.WaitForExit(15000)){
        throw 'Graceful application exit failed'
    }
    $tracked=@($report.Visible+$report.HiddenStart+$report.HiddenEnd | Where-Object Name -eq 'msedgewebview2')
    Wait-For {
        $report.Remaining=@(Get-WebViewProcesses | Where-Object {
            $proc=$_
            ($proc.CommandLine -and $proc.CommandLine.IndexOf($profile,[StringComparison]::OrdinalIgnoreCase) -ge 0) -or
            @($tracked|Where-Object {$_.Pid -eq $proc.ProcessId -and [math]::Abs(($_.Start-$proc.CreationDate).TotalSeconds) -lt 1}).Count
        } | Select-Object ProcessId,Name)
        $report.Remaining.Count -eq 0
    } 'WebView2 left a live process after host exit'
}finally{
    if(!$app.HasExited -and $main -ne [IntPtr]::Zero -and $exit){[void][Ebr.HostedWindow]::Post($main,$exit,[IntPtr]::Zero,[IntPtr]::Zero)}
    $report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $EvidenceDirectory 'webview2-process-tree.json') -Encoding utf8
}
