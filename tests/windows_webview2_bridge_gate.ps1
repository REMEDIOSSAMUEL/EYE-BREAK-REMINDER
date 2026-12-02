param([Parameter(Mandatory)][string]$EvidenceDirectory)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or $env:RUNNER_OS -cne 'Windows'){throw 'Disposable Windows runners only'}
$repo=Split-Path -Parent $PSScriptRoot
$copy=Join-Path $env:RUNNER_TEMP ('ebr-bridge-source-'+[guid]::NewGuid().ToString('N'))
[void](New-Item -ItemType Directory -Path $copy,$EvidenceDirectory)
foreach($name in 'scripts','src','assets','docs'){
    Copy-Item -LiteralPath (Join-Path $repo $name) -Destination $copy -Recurse
}
$header=Join-Path $copy 'src/web_surface.hpp'
$text=[IO.File]::ReadAllText($header)
$hook='    void testClick(std::wstring_view label) {'
if(!$text.Contains($hook)){throw 'Missing isolated test hook'}
$text=$text.Replace($hook,@"
    void testBridgePolicy(int step, const std::wstring& directory) {
        if (!ready()) return;
        if (step == 4) {
            state_->view->ExecuteScript(LR"js((()=>{const n=model.items.find(i=>i.type==='number'&&i.id>0);
                if(!n)return false;
                bridge.postMessage(model.revision+':'+n.id+':not-a-number');
                bridge.postMessage(model.revision+':'+n.id+':10001');
                bridge.postMessage('0:'+n.id+':31');
                bridge.postMessage({revision:model.revision,id:n.id,value:31});
                location.href='https://settings.eyebreak.invalid/blocked-fixture.html';
                return true;})())js",
              Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                [directory](HRESULT status,LPCWSTR json)->HRESULT{
                    if(SUCCEEDED(status)&&json)win::writeAtomic(directory+L"\\policy-injected.json",win::utf8(json));
                    return S_OK;
                }).Get());
        } else if (step == 5) {
            PWSTR source=nullptr;
            if(SUCCEEDED(state_->view->get_Source(&source))&&source){
                win::writeAtomic(directory+L"\\policy-source.txt",win::utf8(source));
                CoTaskMemFree(source);
            }
        } else {
            state_->view->ExecuteScript(LR"js((()=>{const n=model.items.find(i=>i.type==='number'&&i.id>0);
                if(n)bridge.postMessage(model.revision+':'+n.id+':31');})())js",nullptr);
        }
    }
    void testClick(std::wstring_view label) {
"@)
[IO.File]::WriteAllText($header,$text)
$cpp=Join-Path $copy 'src/app.cpp'
$text=[IO.File]::ReadAllText($cpp)
$a='    if(w==1&&a.page==2&&a.settingsSection==SCHEDULE_SECTION)a.mainWeb.testClick(L"Enable operating schedule");'
if(!$text.Contains($a)){throw 'Missing isolated input routing'}
$text=$text.Replace($a,$a+"`n"+'    if(w>=4&&w<=6&&a.page==2)a.mainWeb.testBridgePolicy(int(w),a.directory);')
[IO.File]::WriteAllText($cpp,$text)
$env:EBR_WEBVIEW2_OUTPUT=Join-Path $env:RUNNER_TEMP 'ebr-bridge-fixture'
& "$copy/scripts/build-webview2.cmd" display-batch
if($LASTEXITCODE){throw 'Bridge fixture build failed'}
$data=Join-Path $env:EBR_WEBVIEW2_OUTPUT 'local-render-data'
[void](New-Item -ItemType Directory -Path $data)
$settings=Join-Path $data 'settings.ini'
[IO.File]::WriteAllText($settings,"workMinutes=17`nautoStart=0`nnotifications=0`nstartup=0`ntray=0`nautoCheckUpdates=0`n")
Add-Type -Namespace Ebr -Name BridgeProbe -MemberDefinition '[System.Runtime.InteropServices.DllImport("user32.dll", EntryPoint="PostMessageW")] public static extern bool Post(System.IntPtr h,uint m,System.IntPtr w,System.IntPtr l);'
function Wait-For([scriptblock]$condition,[string]$failure){
    for($turn=0;$turn -lt 100;$turn++){
        if(& $condition){return}
        Start-Sleep -Milliseconds 150
    }
    throw $failure
}
$app=Start-Process -FilePath "$env:EBR_WEBVIEW2_OUTPUT/EyeBreakReminder-DisplayBatch.exe" -PassThru
$window=[IntPtr]::Zero
function Input-Window([uint32]$code,[int]$arg){
    if($app.HasExited -or ![Ebr.BridgeProbe]::Post($window,$code,[IntPtr]$arg,[IntPtr]::Zero)){throw 'Isolated test message failed'}
}
try{
    Wait-For {$app.Refresh(); $app.MainWindowHandle -ne [IntPtr]::Zero} 'Isolated app window unavailable'
    $window=$app.MainWindowHandle
    Input-Window 0x111 12
    Wait-For {Input-Window 0x800D 0;Test-Path -LiteralPath "$data/main-web.png"} 'Embedded settings page did not load'
    $prior=(Get-Content -LiteralPath $settings -Raw)
    if($prior -notmatch '(?m)^workMinutes=17\r?$'){throw 'Expected work-interval fixture value'}
    Input-Window 0x800E 4
    Wait-For {Test-Path -LiteralPath "$data/policy-injected.json"} 'Probe script did not run'
    if((Get-Content -LiteralPath "$data/policy-injected.json" -Raw) -ne 'true'){throw 'Probe could not find a numeric binding'}
    Start-Sleep -Milliseconds 400
    Input-Window 0x800E 5
    Wait-For {Test-Path -LiteralPath "$data/policy-source.txt"} 'Probe source was not sampled'
    $source=Get-Content -LiteralPath "$data/policy-source.txt" -Raw
    if($source -cne 'https://settings.eyebreak.invalid/index.html'){throw 'Navigation outside the approved embedded resource was allowed'}
    if((Get-Content -LiteralPath $settings -Raw) -cne $prior){throw 'Rejected bridge inputs changed settings'}
    Input-Window 0x800E 6
    Wait-For {(Get-Content -LiteralPath $settings -Raw) -match '(?m)^workMinutes=31\r?$'} 'Valid native bridge positive control failed'
    [ordered]@{Status='PASS';Source=$source;InvalidNumericBound=$true;OutOfRangeBound=$true;StaleRevision=$true;NonStringMessage=$true;ValidControlPersisted=$true;FixtureOnly=$true} |
        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $EvidenceDirectory 'webview2-bridge-policy.json')
}finally{
    if(!$app.HasExited -and $window -ne [IntPtr]::Zero){[void][Ebr.BridgeProbe]::Post($window,0x10,[IntPtr]::Zero,[IntPtr]::Zero)}
    if(!$app.WaitForExit(5000)){$app.Kill()}
}
