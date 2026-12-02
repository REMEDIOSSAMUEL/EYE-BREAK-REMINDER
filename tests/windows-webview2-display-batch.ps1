[CmdletBinding()]
param(
    [ValidateSet('List','Current','Batch')][string]$Action='List',
    [switch]$PresentMon,
    [switch]$TraceAllModes,
    [switch]$WindowContent,
    [switch]$ChromiumTrace,
    [switch]$CompositionProbe,
    [switch]$CorrectedBuild,
    [string]$RetryFailedFrom,
    [string]$FromCase,
    [string[]]$TimingSurface,
    [string]$DevelopmentRoot=(Join-Path $env:LOCALAPPDATA 'EyeBreakReminder-Development/v2.0.3')
)
$ErrorActionPreference='Stop'
$matrix=@('3840x2160@150','2560x1440@150','1920x1080@150')
$timingModes=$matrix
if($FromCase -and ($Action -ne 'Batch' -or $FromCase -notin $matrix)){throw 'FromCase requires Batch and an entry from List'}
if($Action -eq 'List'){
    for($i=0;$i -lt $matrix.Count;$i++){ '{0,2}. {1}' -f ($i+1),$matrix[$i] }
    'The batch verifies 4K, 1440p, and 1080p at 150% scaling.'
    return
}
foreach($name in 'graphics-preflight.exe','RenderTest.cs','IntegratedWheelClock.cs','webview2-display-batch/EyeBreakReminder-DisplayBatch.exe'){
    if(!(Test-Path -LiteralPath (Join-Path $DevelopmentRoot $name))){throw "Missing prepared tool: $name"}
}
if($PresentMon -and !(Test-Path -LiteralPath (Join-Path $DevelopmentRoot 'PresentMon-2.6.0-x64.exe'))){throw 'Missing verified portable PresentMon'}
$retryCases=@{}
$retryCount=0
if($RetryFailedFrom){
    if($Action -ne 'Current' -or !$PresentMon -or !$ChromiumTrace -or $TimingSurface -or $CompositionProbe){
        throw 'RetryFailedFrom requires Current, PresentMon and ChromiumTrace, with no surface or probe override'
    }
    foreach($result in @(Get-Content -LiteralPath $RetryFailedFrom -Raw | ConvertFrom-Json)){
        if($result.PresentTimingPass -and $result.DistinctContentVerified){continue}
        if($result.Surface -notin @('intervals','schedule','alarm','reminders','general','history-statistics','calendar-daily-history','about','updater-release-notes') -or $result.Run -notin (1..3)){
            throw 'Unexpected failed trial identity'
        }
        if($retryCases[$result.Surface] -contains $result.Run){throw 'Duplicate failed trial'}
        $retryCases[$result.Surface]=@($retryCases[$result.Surface] | Where-Object {$_}) + @([int]$result.Run)
        $retryCount++
    }
    if(!$retryCount){throw 'No failed trials in the supplied results'}
    $TimingSurface=@($retryCases.Keys)
    $CorrectedBuild=$true
}

if($WindowContent -and (!$PresentMon -or $TimingSurface.Count -ne 1 -or $TimingSurface -notcontains 'schedule' -or $Action -ne 'Current')){throw 'The concurrent content diagnostic requires Current, PresentMon, and TimingSurface schedule'}
if($WindowContent -and !(Test-Path -LiteralPath (Join-Path $DevelopmentRoot 'window-content-timing.exe'))){throw 'Missing isolated window content diagnostic'}
Add-Type -TypeDefinition ([IO.File]::ReadAllText((Join-Path $DevelopmentRoot 'RenderTest.cs')))
Add-Type -TypeDefinition ([IO.File]::ReadAllText((Join-Path $DevelopmentRoot 'IntegratedWheelClock.cs')))
[void][RenderTest]::SetProcessDpiAwarenessContext([IntPtr](-4))
$clock=[IntegratedWheelClock]::CreateWaitableTimerEx([IntPtr]::Zero,[IntPtr]::Zero,2,0x1F0003)
if($clock -eq [IntPtr]::Zero){throw 'The test input timer failed before any elevation was attempted'}
[long]$first=-80000
if(![IntegratedWheelClock]::SetWaitableTimer($clock,[ref]$first,8,[IntPtr]::Zero,[IntPtr]::Zero,$false) -or
    [IntegratedWheelClock]::WaitForSingleObject($clock,250) -ne 0){
    [void][IntegratedWheelClock]::CloseHandle($clock)
    throw 'The test input timer did not signal before any elevation was attempted'
}
[void][IntegratedWheelClock]::CancelWaitableTimer($clock)
$frequency=[Diagnostics.Stopwatch]::Frequency
$root=Join-Path $DevelopmentRoot ('evidence/display-batch-'+(Get-Date -Format 'yyyyMMdd-HHmmss'))
[void](New-Item -ItemType Directory -Path $root)
function Get-Mode {
    $report=@(& (Join-Path $DevelopmentRoot 'graphics-preflight.exe'))
    if($LASTEXITCODE){throw 'Display preflight failed'}
    $desktop=@($report | Where-Object {$_ -match '^Desktop \d+x\d+ DPI \d+'})
    $signal=@($report | Where-Object {$_ -match '^Active signal \d+x\d+ refresh=\d+/\d+'})
    if($desktop.Count -ne 1 -or $signal.Count -ne 1){throw 'This batch requires one active display path for unambiguous attribution'}
    $m=[regex]::Match($desktop[0],'^Desktop (\d+x\d+) DPI (\d+)')
    $refresh=[regex]::Match($signal[0],'refresh=(\d+)/(\d+)')
    $dpi=[int]$m.Groups[2].Value
    $hz=[double]$refresh.Groups[1].Value/[double]$refresh.Groups[2].Value
    [pscustomobject]@{Case=$m.Groups[1].Value+'@'+[int]($dpi*100/96);Dpi=$dpi;RefreshHz=$hz;Preflight=$report}
}
function Save-Json($value,$path) { ConvertTo-Json -InputObject $value -Depth 8 | Set-Content -LiteralPath $path -Encoding UTF8 }
function Wait-File([string]$Path,[int]$Timeout=10000) {
    $elapsed=[Diagnostics.Stopwatch]::StartNew()
    while(!(Test-Path -LiteralPath $Path) -and $elapsed.ElapsedMilliseconds -lt $Timeout){Start-Sleep -Milliseconds 100}
    if(!(Test-Path -LiteralPath $Path)){throw "Missing test output $Path"}
}
function Assert-Owner([IntPtr]$window) {
    [uint32]$owner=0
    if($window -eq [IntPtr]::Zero -or ![RenderTest]::GetWindowThreadProcessId($window,[ref]$owner) -or $owner -ne $app.Id){
        throw 'The target window does not belong to the batch instance'
    }
}
function Post([IntPtr]$window,[uint32]$message,[int]$parameter=0) {
    Assert-Owner $window
    if(![RenderTest]::PostMessage($window,$message,[IntPtr]$parameter,[IntPtr]::Zero)){throw "Test input $message failed"}
}
function Find-Owned($class,$title) {
    for($i=0;$i -lt 100;$i++){
        if($app.HasExited){throw 'The isolated batch instance exited'}
        $window=[RenderTest]::FindWindowEx([IntPtr]::Zero,[IntPtr]::Zero,$class,$title)
        if($window -ne [IntPtr]::Zero){Assert-Owner $window; return $window}
        Start-Sleep -Milliseconds 100
    }
    throw "The batch did not open $title"
}
function Receive-Motion([IntPtr]$window) {
    $file=Join-Path $data 'scroll-validation.json'
    if(Test-Path -LiteralPath $file){Move-Item -LiteralPath $file -Destination (Join-Path $phase ('superseded-motion-'+[guid]::NewGuid()+'.json'))}
    Post $window 0x800F 4
    Wait-File $file
    $value=Get-Content -LiteralPath $file -Raw | ConvertFrom-Json
    Remove-Item -LiteralPath $file
    return $value
}
function Capture([IntPtr]$window,[string]$kind,[string]$name) {
    $file=Join-Path $data "$kind-web.png"
    if(Test-Path -LiteralPath $file){Move-Item -LiteralPath $file -Destination (Join-Path $phase ('superseded-'+[guid]::NewGuid()+'.png'))}
    $elapsed=[Diagnostics.Stopwatch]::StartNew()
    do {Post $window 0x800D; Start-Sleep -Milliseconds 350} while(!(Test-Path -LiteralPath $file) -and $elapsed.ElapsedMilliseconds -lt 13000)
    Wait-File $file 0
    $destination=Join-Path $phase "$name.png"
    Move-Item -LiteralPath $file -Destination $destination
    $png=[IO.File]::ReadAllBytes($destination)
    if($png.Length -lt 24 -or [BitConverter]::ToString($png,0,8) -ne '89-50-4E-47-0D-0A-1A-0A'){throw "Invalid PNG: $name"}
    $width=[Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($png,16))
    $height=[Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($png,20))
    [pscustomobject]@{Width=$width;Height=$height}
}
function Drive-Wheel([IntPtr]$window,[double]$seconds,[double]$polaritySeconds,[int]$fixedCommand=0) {
    [long]$due=-80000
    $begin=[Diagnostics.Stopwatch]::GetTimestamp()
    if(![IntegratedWheelClock]::SetWaitableTimer($clock,[ref]$due,8,[IntPtr]::Zero,[IntPtr]::Zero,$false)){throw 'Test input timer failed'}
    $sent=0
    try {
        do {
            if([IntegratedWheelClock]::WaitForSingleObject($clock,250) -ne 0){throw 'Test input timer stopped'}
            $end=[Diagnostics.Stopwatch]::GetTimestamp()
            $duration=($end-$begin)/$frequency
            if($duration -ge $seconds){break}
            $direction=if(([math]::Floor($duration/$polaritySeconds)%2) -eq 0){if($fixedCommand){$fixedCommand}else{2}}elseif($fixedCommand){1000+$fixedCommand}else{3}
            # Ownership is checked once per window and again on the readback.
            if(![RenderTest]::PostMessage($window,0x800F,[IntPtr]$direction,[IntPtr]::Zero)){throw 'Wheel injection failed'}
            $sent++
        }while($true)
    } finally {[void][IntegratedWheelClock]::CancelWaitableTimer($clock)}
    [pscustomobject]@{BeginQpc=$begin;EndQpc=$end;QpcHz=$frequency;WheelInputs=$sent}
}
function Get-TestProcessMetrics {
    $processes=Get-Process -Id $app.Id,$gpuPid -ErrorAction Stop
    $processFile=Join-Path $data 'webview2-processes.csv'
    $listed=@(Import-Csv -LiteralPath $processFile)
    if($listed.Count){
        $processes+=@(Get-Process -Id @($listed.pid | Where-Object { [int]$_ -ne $gpuPid } | ForEach-Object {[int]$_}) -ErrorAction SilentlyContinue | Where-Object ProcessName -eq 'msedgewebview2')
    }
    $rows=@($processes | ForEach-Object {
        [pscustomobject]@{Id=$_.Id;Name=$_.ProcessName;CpuSeconds=$_.CPU;PrivateBytes=$_.PrivateMemorySize64;WorkingSetBytes=$_.WorkingSet64;Handles=$_.HandleCount;Threads=$_.Threads.Count}
    })
    [pscustomobject]@{CounterQpc=[Diagnostics.Stopwatch]::GetTimestamp();HostPid=$app.Id;GpuPid=$gpuPid;Processes=$rows}
}
function Test-View([IntPtr]$window,[string]$kind,[string]$name,[string]$heading) {
    $pixels=Capture $window $kind $name
    if([RenderTest]::GetDpiForWindow($window) -ne $mode.Dpi){throw "$name is on the wrong DPI"}
    Post $window 0x800F 1
    Start-Sleep -Milliseconds 180
    $layout=Receive-Motion $window
    if($layout.width -le 0 -or $layout.height -le 0 -or @($layout.headings).Count -eq 0 -or
       !(@($layout.headings) -match $heading)){throw "Unexpected or empty content: $name"}
    if($layout.contentWidth -gt $layout.width+2){$script:failures.Add("$name horizontal overflow") }
    $wheel=$null; $keyboard=$null
    if($layout.range -ge 25){
        [void](Drive-Wheel $window 1.2 ([Math]::Min(.25,[Math]::Max(.05,$layout.range/1300))))
        Start-Sleep -Milliseconds 110
        $wheel=Receive-Motion $window
        if($wheel.events -le 0 -or $wheel.max -le $wheel.min){$script:failures.Add("$name wheel workload did not scroll")}
        Post $window 0x800F 5
        Post $window 0x800F 6
        Start-Sleep -Milliseconds 275
        $pageDown=Receive-Motion $window
        Post $window 0x800F 7
        Start-Sleep -Milliseconds 275
        $returnedTop=Receive-Motion $window
        $keyboard=[pscustomobject]@{PageDown=$pageDown.offset;Home=$returnedTop.offset;ReachedTop=($returnedTop.offset -le 2)}
        if(!$keyboard.ReachedTop){$script:failures.Add("$name keyboard Home did not reach the top")}
    }
    Save-Json ([pscustomobject]@{Name=$name;Dpi=$mode.Dpi;Screenshot=$pixels;Layout=$layout;Wheel=$wheel;Keyboard=$keyboard}) (Join-Path $phase "$name.json")
    $browserTrace=$ChromiumTrace -and $theme -eq 1 -and ($trace -or !$PresentMon) -and (!$TimingSurface -or $TimingSurface -contains $name)
    if(($trace -or $browserTrace) -and $layout.range -ge 70 -and (!$TimingSurface -or $TimingSurface -contains $name)){
        $trials=if($RetryFailedFrom){@($retryCases[$name])}elseif($browserTrace -and !$trace){1}else{1..3}
        $continuous=$browserTrace -and $layout.range -ge 900
        $fixedCommand=if($continuous){1000+[int][math]::Min(50,[math]::Floor($layout.range/32))}
                      elseif($browserTrace){1050}else{0}
        $polaritySeconds=if($continuous){30}elseif($browserTrace){[Math]::Max(.25,$layout.range*.4/63)}
                         else{[Math]::Min(.64,[Math]::Max(.08,$layout.range/1800))}
        foreach($trial in $trials){
            Post $window 0x800F $(if($continuous){10}else{1})
            Start-Sleep -Milliseconds 450
            if($browserTrace){
                $startResult=Join-Path $data 'chromium-start.json'
                if(Test-Path -LiteralPath $startResult){Remove-Item -LiteralPath $startResult}
                Post $window 0x800F 8
                Wait-File $startResult 5000
                $startStatus=Get-Content -LiteralPath $startResult -Raw | ConvertFrom-Json
                if($startStatus.failed -or $startStatus.error){throw 'Chromium tracing is unavailable in this WebView2 runtime'}
            }
            $contentProcess=$null
            if($WindowContent){
                Assert-Owner $window
                $contentFile=Join-Path $phase "$name-$trial-content.csv"
                $contentError=Join-Path $phase "$name-$trial-content.stderr.txt"
                $contentArgs=@($window.ToInt64(),$app.Id,('"' + $contentFile + '"'))
                $contentProcess=Start-Process (Join-Path $DevelopmentRoot 'window-content-timing.exe') -WindowStyle Hidden -PassThru -ArgumentList $contentArgs -RedirectStandardError $contentError
                Start-Sleep -Milliseconds 850
            }
            try{
                $census=@(Import-Csv -LiteralPath (Join-Path $data 'webview2-processes.csv'))
                if(@($census | Where-Object kind -eq '4').pid -notcontains $gpuPid){throw 'The test view did not use the traced GPU process'}
                $rendererPids=@($census | Where-Object kind -eq '1' | ForEach-Object {[int]$_.pid})
                $resourcesBefore=Get-TestProcessMetrics
                $sample=Drive-Wheel $window 19 $polaritySeconds $fixedCommand
                $resourcesAfter=Get-TestProcessMetrics
            }finally{
                if($contentProcess -and (!$contentProcess.WaitForExit(7000) -or $contentProcess.ExitCode -ne 0)){
                    if(!$contentProcess.HasExited){$contentProcess.Kill()}
                    $script:failures.Add("Window content capture failed for $name run $trial")
                }
            }
            $motion=Receive-Motion $window
            $timed.Add([pscustomobject]@{Surface=$name;Run=$trial;BeginQpc=$sample.BeginQpc;EndQpc=$sample.EndQpc;QpcHz=$sample.QpcHz;WheelInputs=$sample.WheelInputs;RefreshHz=$mode.RefreshHz;GpuPid=$gpuPid;ScrollEvents=$motion.events;Min=$motion.min;Max=$motion.max;Range=$motion.range;FixedWheelCommand=$fixedCommand;RendererPids=$rendererPids;ResourcesBefore=$resourcesBefore;ResourcesAfter=$resourcesAfter})
            if($browserTrace){
                Post $window 0x800F 9
                $rawTrace=Join-Path $data 'chromium-scroll.jsonl'
                Wait-File $rawTrace 12000
                Move-Item -LiteralPath $rawTrace -Destination (Join-Path $phase "$name-$trial-chromium.jsonl")
            }
        }
    }
}
function Invoke-Theme([int]$theme,[bool]$requestTrace) {
    $phase=Join-Path $folder $(if($theme -eq 1){'light'}else{'dark'})
    $data=Join-Path $phase 'local-render-data'
    [void](New-Item -ItemType Directory -Path $data -Force)
    $copy=Join-Path $phase 'EyeBreakReminder-DisplayBatch.exe'
    Copy-Item -LiteralPath $binary -Destination $copy
    @('autoStart=0','alarm=0','notifications=0','startup=0','tray=0','restore=0','autoCheckUpdates=0','autoDownloadUpdates=0','width=700','height=490',"theme=$theme",'schedule=0') | Set-Content -LiteralPath (Join-Path $data 'settings.ini') -Encoding ascii
    foreach($day in 'Monday','Tuesday','Wednesday','Thursday','Friday','Saturday','Sunday'){
        @("schedule$day=1","schedule$($day)1=09001700","schedule$($day)2=18002000","schedule$($day)3=21002200") | Add-Content -LiteralPath (Join-Path $data 'settings.ini') -Encoding ascii
    }
    $now=[DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
    1..3000 | ForEach-Object {"$($now-$_*80) $(if($_%5){1}else{0}) 20"} | Set-Content -LiteralPath (Join-Path $data 'history.dat') -Encoding ascii
    $app=Start-Process -FilePath $copy -WorkingDirectory $phase -PassThru
    $main=$calendar=$modal=[IntPtr]::Zero
    $trace=$null
    $gpuPid=0
    $timed=[Collections.Generic.List[object]]::new()
    try{
        $main=Find-Owned 'EyeBreakReminder.LocalRender.Native' 'Eye Break Reminder (Display Validation)'
        Post $main 0x111 12
        Post $main 0x111 131
        [void](Capture $main 'main' 'schedule-preflight')
        $processFile=Join-Path $data 'webview2-processes.csv'
        Wait-File $processFile
        $known=@(Import-Csv -LiteralPath $processFile | Where-Object kind -eq '4')
        if($known.Count -ne 1){throw 'Could not attribute one private WebView2 GPU process'}
        $gpuPid=[int]$known[0].pid
        if((Get-Process -Id $gpuPid -ErrorAction Stop).ProcessName -ne 'msedgewebview2'){throw 'Wrong GPU process'}
        if($requestTrace){
            $traceFile=Join-Path $phase 'presents.csv'
            Write-Host "Windows will show a UAC prompt for PresentMon on this mode. Approve it to collect timing."
            $traceSeconds=if($retryCount){70+26*$retryCount}elseif($TimingSurface){45+75*$TimingSurface.Count}else{760}
            $traceArgs=@('--process_id',$gpuPid,'--timed',$traceSeconds,'--terminate_after_timed','--terminate_on_proc_exit','--session_name',"EBRBatch-$gpuPid",'--v1_metrics','--qpc_time','--no_track_input','--no_console_stats','--output_file',('"' + $traceFile + '"'))
            try {
                $trace=Start-Process (Join-Path $DevelopmentRoot 'PresentMon-2.6.0-x64.exe') -WorkingDirectory $phase -Verb RunAs -WindowStyle Hidden -PassThru -ArgumentList $traceArgs
                $traceClock=[Diagnostics.Stopwatch]::StartNew()
                Start-Sleep -Milliseconds 750
                if($trace.HasExited){throw "PresentMon exited $($trace.ExitCode)"}
            } catch {
                $script:failures.Add('PresentMon unavailable or UAC canceled')
                $_.Exception.Message | Set-Content -LiteralPath (Join-Path $phase 'presentmon-error.txt')
                $trace=$null
            }
        }
        $checks=@(
            @('intervals',130,'Work and break intervals'),@('schedule',131,'Operating schedule'),
            @('alarm',132,'Alarm'),@('reminders',133,'Break reminders'),@('general',134,'Appearance')
        )
        foreach($check in $checks){Post $main 0x111 ([int]$check[1]);Start-Sleep -Milliseconds 320;Test-View $main 'main' $check[0] $check[2]}
        Post $main 0x111 11; Start-Sleep -Milliseconds 330
        Test-View $main 'main' 'history-statistics' 'Break activity'
        Post $main 0x800E 2
        $calendar=Find-Owned 'EyeBreakReminder.StatisticsCalendar' ('Calendar History '+[char]0x2014+' Eye Break Reminder')
        Test-View $calendar 'calendar' 'calendar-daily-history' '.+'
        Post $calendar 0x10; $calendar=[IntPtr]::Zero
        Post $main 0x111 13; Start-Sleep -Milliseconds 330
        Test-View $main 'main' 'about' 'Eye Break Reminder'
        Post $main 0x800E 3
        $modal=Find-Owned '#32770' 'Eye Break Reminder Update'
        Test-View $modal 'updater' 'updater-release-notes' 'Release notes'
        Post $modal 0x10; $modal=[IntPtr]::Zero
        # After all timing passes, check reflow at the native maximize/restore entry point.
        [void][RenderTest]::ShowWindowAsync($main,3)
        Start-Sleep -Milliseconds 400
        [void](Capture $main 'main' 'about-maximised')
        Post $main 0x800F 1; Start-Sleep -Milliseconds 180
        $expanded=Receive-Motion $main
        if($expanded.contentWidth -gt $expanded.width+2){$script:failures.Add('Maximised About horizontal overflow')}
        Save-Json $expanded (Join-Path $phase 'about-maximised-layout.json')
        [void][RenderTest]::ShowWindowAsync($main,9)
        Start-Sleep -Milliseconds 330
        [void](Capture $main 'main' 'about-restored')
        if($trace -and $retryCount -and $timed.Count -ne $retryCount){$script:failures.Add("Requested $retryCount failed trials but measured $($timed.Count)")}
        Save-Json @($timed.ToArray()) (Join-Path $phase 'timing-windows.json')
        foreach($name in 'webview2-processes.csv','webview2-gpu.json') {
            $source=Join-Path $data $name
            if(Test-Path -LiteralPath $source){Copy-Item -LiteralPath $source -Destination $phase}
        }
    }finally{
        if(!$app.HasExited){
            foreach($window in $modal,$calendar,$main){
                if($window -eq [IntPtr]::Zero){continue}
                [uint32]$owner=0
                [void][RenderTest]::GetWindowThreadProcessId($window,[ref]$owner)
                if($owner -eq $app.Id){[void][RenderTest]::PostMessage($window,0x10,[IntPtr]::Zero,[IntPtr]::Zero)}
            }
            if(!$app.WaitForExit(6000)){$app.Kill()}
        }
    }
    if($trace){
        $remaining=[Math]::Max(1000, [int](1000*($traceSeconds+8-$traceClock.Elapsed.TotalSeconds)))
        if(!$trace.WaitForExit($remaining) -or $trace.ExitCode -ne 0 -or !(Test-Path -LiteralPath $traceFile)){
            $script:failures.Add('PresentMon did not finish or produced no CSV')
        } else {
            & python (Join-Path $PSScriptRoot 'summarize-display-presentations.py') $phase
            if($LASTEXITCODE){$script:failures.Add('One or more displayed-present rate or interval gates failed')}
        }
    }
}
$binaryFolder=if($CompositionProbe){'webview2-composition-probe'}elseif($CorrectedBuild){'webview2-timing-corrected'}elseif($ChromiumTrace){'webview2-timing-surfaces'}else{'webview2-display-batch'}
$binary=Join-Path $DevelopmentRoot "$binaryFolder/EyeBreakReminder-DisplayBatch.exe"
if(!(Test-Path -LiteralPath $binary)){throw 'Missing isolated display executable'}
try{
    $batchStart=if($FromCase){[array]::IndexOf($matrix,$FromCase)}else{0}
    $cases=if($Action -eq 'Batch'){$matrix[$batchStart..($matrix.Count-1)]}else{@((Get-Mode).Case)}
    $failureCount=0
    foreach($expected in $cases){
        do{
            if($Action -eq 'Batch'){
                $reply=Read-Host "Set Windows manually to $expected and press Enter when stable, or type stop"
                if($reply -eq 'stop'){return}
            }
            $mode=Get-Mode
            if($mode.Case -ne $expected){Write-Host "Windows reports $($mode.Case). Expected $expected. No tests were started."}
        }while($mode.Case -ne $expected)
        if($mode.RefreshHz -lt 59.9){throw "Display reports $($mode.RefreshHz) Hz. Choose a 60 Hz or 59.94 Hz mode."}
        $folder=Join-Path $root $expected
        [void](New-Item -ItemType Directory -Path $folder)
        Save-Json ([pscustomobject]@{Display=$mode;BinarySha256=(Get-FileHash -LiteralPath $binary).Hash}) (Join-Path $folder 'mode.json')
        $script:failures=[Collections.Generic.List[string]]::new()
        Write-Host "Testing $expected. Keep this mode until the end-of-mode message."
        try{
            Invoke-Theme 1 ($PresentMon -and ($TraceAllModes -or $expected -in $timingModes))
            Invoke-Theme 2 $false
            if((Get-Mode).Case -ne $expected){throw 'Display changed during testing. Evidence must be repeated.'}
        }catch{
            $script:failures.Add($_.Exception.Message)
            Save-Json @($script:failures.ToArray()) (Join-Path $folder 'failures.json')
            throw
        }
        Save-Json @($script:failures.ToArray()) (Join-Path $folder 'failures.json')
        $failureCount += $script:failures.Count
        Write-Host "Evidence saved for $expected ($($script:failures.Count) reported check failures)."
    }
    if($Action -eq 'Batch'){Write-Host 'The display batch has finished. Restore your preferred mode manually.'}
    Write-Output $root
    if($failureCount){exit 1}
}finally{[void][IntegratedWheelClock]::CloseHandle($clock)}
