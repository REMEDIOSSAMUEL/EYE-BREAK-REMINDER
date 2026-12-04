param(
  [Parameter(Mandatory=$true)][string]$ExecutablePath,
  [string]$EvidenceDirectory='build/hotfix-user-object-evidence/soak',
  [ValidateRange(10,200)][int]$Cycles=120,
  [ValidateSet('1.2.0','1.2.1','1.3.0','1.4.0','1.5.0','1.6.0','2.0.0','2.0.1','2.0.2','2.0.3','2.0.4','2.0.5','2.0.6','2.1.0')][string]$ExpectedProductVersion='1.2.1',
  [ValidateSet('Growth','NoGrowth')][string]$ExpectedResourceBehavior='NoGrowth',
  [switch]$PickerPersistenceProbe,
  [switch]$TrayAppearanceCoverage,
  [switch]$TrayAppearanceProbe,
  [switch]$TrayRestoreLifecycleProbe
)
$ErrorActionPreference='Stop'
if(($TrayAppearanceCoverage-or$TrayAppearanceProbe-or$TrayRestoreLifecycleProbe)-and$ExpectedProductVersion-ne'2.1.0'){throw 'Tray appearance coverage and probes are reserved for the v2.1.0 candidate.'}
. (Join-Path $PSScriptRoot 'windows_resource_telemetry.ps1')
. (Join-Path $PSScriptRoot 'windows_soak_profile_cleanup.ps1')
[void][IO.Directory]::CreateDirectory($EvidenceDirectory)
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
$native=@"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public struct EBR_SOAK_RECT { public int Left,Top,Right,Bottom; }
[System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential,CharSet=System.Runtime.InteropServices.CharSet.Unicode)]
public struct EBR_SOAK_NOTIFYICONDATA {
 public uint cbSize; public IntPtr hWnd; public uint uID; public uint uFlags; public uint uCallbackMessage; public IntPtr hIcon;
 [System.Runtime.InteropServices.MarshalAs(System.Runtime.InteropServices.UnmanagedType.ByValTStr,SizeConst=128)] public string szTip;
 public uint dwState; public uint dwStateMask;
 [System.Runtime.InteropServices.MarshalAs(System.Runtime.InteropServices.UnmanagedType.ByValTStr,SizeConst=256)] public string szInfo;
 public uint uTimeoutOrVersion;
 [System.Runtime.InteropServices.MarshalAs(System.Runtime.InteropServices.UnmanagedType.ByValTStr,SizeConst=64)] public string szInfoTitle;
 public uint dwInfoFlags; public Guid guidItem; public IntPtr hBalloonIcon;
}
public static class EBR_SOAK_NATIVE {
 public delegate bool EnumProc(IntPtr hwnd,IntPtr data);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback,IntPtr data);
 [DllImport("user32.dll",SetLastError=true)] private static extern bool EnumChildWindows(IntPtr parent,EnumProc callback,IntPtr data);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowW(string cls,string title);
 [DllImport("user32.dll",SetLastError=true)] public static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetClassNameW(IntPtr hwnd,StringBuilder text,int max);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetWindowTextW(IntPtr hwnd,StringBuilder text,int max);
 [DllImport("user32.dll",SetLastError=true)] public static extern int GetDlgCtrlID(IntPtr hwnd);
 [DllImport("user32.dll",SetLastError=true)] public static extern IntPtr GetParent(IntPtr hwnd);
 [DllImport("user32.dll",SetLastError=true)] public static extern IntPtr SendMessageW(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp);
 [DllImport("user32.dll",SetLastError=true)] public static extern bool PostMessageW(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern uint RegisterWindowMessageW(string name);
 [DllImport("user32.dll",CharSet=CharSet.Unicode,SetLastError=true)] public static extern bool SetWindowTextW(IntPtr hwnd,string text);
 [DllImport("user32.dll",SetLastError=true)] public static extern IntPtr SendMessageTimeoutW(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp,uint flags,uint timeout,out IntPtr result);
 [DllImport("user32.dll",SetLastError=true)] public static extern bool IsWindow(IntPtr hwnd);
 [DllImport("user32.dll",SetLastError=true)] public static extern bool IsWindowVisible(IntPtr hwnd);
 [DllImport("user32.dll",SetLastError=true)] public static extern bool IsWindowEnabled(IntPtr hwnd);
 [DllImport("user32.dll",SetLastError=true)] public static extern bool IsIconic(IntPtr hwnd);
 [DllImport("user32.dll",SetLastError=true)] public static extern bool ShowWindow(IntPtr hwnd,int command);
 [DllImport("user32.dll",SetLastError=true)] public static extern bool SetForegroundWindow(IntPtr hwnd);
 [DllImport("user32.dll",SetLastError=true)] public static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll",SetLastError=true)] public static extern bool GetWindowRect(IntPtr hwnd,out EBR_SOAK_RECT rect);
 [DllImport("user32.dll",SetLastError=true)] private static extern bool GetClientRect(IntPtr hwnd,out EBR_SOAK_RECT rect);
 [DllImport("user32.dll",SetLastError=true)] private static extern int GetWindowLongW(IntPtr hwnd,int index);
 [DllImport("user32.dll",SetLastError=true)] public static extern int GetGuiResources(IntPtr process,uint flags);
 [DllImport("shell32.dll",CharSet=CharSet.Unicode,EntryPoint="Shell_NotifyIconW",SetLastError=true)] public static extern bool ShellNotifyIconW(uint message,ref EBR_SOAK_NOTIFYICONDATA data);
 public static string ClassName(IntPtr hwnd){StringBuilder b=new StringBuilder(256);GetClassNameW(hwnd,b,b.Capacity);return b.ToString();}
 public static string Text(IntPtr hwnd){StringBuilder b=new StringBuilder(512);GetWindowTextW(hwnd,b,b.Capacity);return b.ToString();}
 public static IntPtr FindWindow(int pid,string cls){IntPtr found=IntPtr.Zero;EnumProc cb=delegate(IntPtr h,IntPtr ignored){uint owner;GetWindowThreadProcessId(h,out owner);if(owner==(uint)pid&&IsWindowVisible(h)&&String.Equals(ClassName(h),cls,StringComparison.Ordinal)){found=h;return false;}return true;};EnumWindows(cb,IntPtr.Zero);GC.KeepAlive(cb);return found;}
 public static int CountWindows(int pid,string cls){int n=0;EnumProc cb=delegate(IntPtr h,IntPtr ignored){uint owner;GetWindowThreadProcessId(h,out owner);if(owner==(uint)pid&&(String.IsNullOrEmpty(cls)||String.Equals(ClassName(h),cls,StringComparison.Ordinal)))n++;return true;};EnumWindows(cb,IntPtr.Zero);GC.KeepAlive(cb);return n;}
 public static IntPtr ChildById(IntPtr root,int id){IntPtr found=IntPtr.Zero;EnumProc cb=delegate(IntPtr h,IntPtr ignored){if(GetDlgCtrlID(h)==id){found=h;return false;}return true;};EnumChildWindows(root,cb,IntPtr.Zero);GC.KeepAlive(cb);return found;}
 public static bool HasPagePresentationCover(IntPtr root){EBR_SOAK_RECT client;if(!GetClientRect(root,out client))return false;bool found=false;EnumProc cb=delegate(IntPtr h,IntPtr ignored){if(!IsWindowVisible(h)||!String.Equals(ClassName(h),"STATIC",StringComparison.Ordinal)||(GetWindowLongW(h,-20)&0x00080000)==0)return true;EBR_SOAK_RECT rect;if(GetWindowRect(h,out rect)&&(rect.Right-rect.Left>=client.Right-client.Left-2)&&(rect.Bottom-rect.Top>=client.Bottom-client.Top-2)){found=true;return false;}return true;};EnumChildWindows(root,cb,IntPtr.Zero);GC.KeepAlive(cb);return found;}
 public static int User(IntPtr p){return GetGuiResources(p,1);}
 public static int Gdi(IntPtr p){return GetGuiResources(p,0);}
 public static bool Click(IntPtr h){if(h==IntPtr.Zero)return false;IntPtr r;return SendMessageTimeoutW(h,0x00F5,IntPtr.Zero,IntPtr.Zero,2,5000,out r)!=IntPtr.Zero;}
}
"@
if(-not ('EBR_SOAK_NATIVE' -as [type])){Add-Type -TypeDefinition $native -ErrorAction Stop}
$script:events=[Collections.Generic.List[object]]::new()
$script:metrics=[Collections.Generic.List[object]]::new()
$script:cycleRecords=[Collections.Generic.List[object]]::new()
$script:screenshots=[Collections.Generic.List[string]]::new()
$script:process=$null;$script:main=[IntPtr]::Zero;$script:ownedData=$false;$script:dataPath=$null;$script:trayAppearance=0;$script:trayAppearanceTelemetry=$null
$script:started=[Diagnostics.Stopwatch]::StartNew();$script:startUtc=[DateTime]::UtcNow
function Add-Event([string]$Name,[string]$Status,$Details=$null){$script:events.Add([pscustomobject]@{Name=$Name;Status=$Status;Details=$Details;Utc=[DateTime]::UtcNow.ToString('o')})}
function Check([bool]$ok,[string]$Name,$Details=$null){if($ok){Add-Event $Name 'PASS' $Details}else{Add-Event $Name 'FAIL' $Details}}
function Status(){ $h=[EBR_SOAK_NATIVE]::ChildById($script:main,41);if($h -eq [IntPtr]::Zero){return ''};return [EBR_SOAK_NATIVE]::Text($h) }
function CountdownText(){ $h=[EBR_SOAK_NATIVE]::ChildById($script:main,40);if($h -eq [IntPtr]::Zero){return ''};return [EBR_SOAK_NATIVE]::Text($h).Trim() }
function CountdownSeconds(){ $m=[regex]::Match((CountdownText),'^(\d+):(\d{2})$');if(-not $m.Success){return -1};return ([int]$m.Groups[1].Value*60)+[int]$m.Groups[2].Value }
function TimerPageState(){
 $timerNav=[EBR_SOAK_NATIVE]::ChildById($script:main,10);$settingsNav=[EBR_SOAK_NATIVE]::ChildById($script:main,12);$reset=[EBR_SOAK_NATIVE]::ChildById($script:main,21);$countdown=[EBR_SOAK_NATIVE]::ChildById($script:main,40)
 $timerSelected=$timerNav-ne[IntPtr]::Zero-and[EBR_SOAK_NATIVE]::SendMessageW($timerNav,0x00F0,[IntPtr]::Zero,[IntPtr]::Zero).ToInt32()-eq1
 $settingsSelected=$settingsNav-ne[IntPtr]::Zero-and[EBR_SOAK_NATIVE]::SendMessageW($settingsNav,0x00F0,[IntPtr]::Zero,[IntPtr]::Zero).ToInt32()-eq1
 return [pscustomobject]@{MainVisible=[EBR_SOAK_NATIVE]::IsWindowVisible($script:main);MainIconic=[EBR_SOAK_NATIVE]::IsIconic($script:main);TimerSelected=$timerSelected;SettingsSelected=$settingsSelected;ResetVisible=$reset-ne[IntPtr]::Zero-and[EBR_SOAK_NATIVE]::IsWindowVisible($reset);CountdownVisible=$countdown-ne[IntPtr]::Zero-and[EBR_SOAK_NATIVE]::IsWindowVisible($countdown);PagePresentationCover=[EBR_SOAK_NATIVE]::HasPagePresentationCover($script:main);Countdown=CountdownText}
}
function TimerPageActive(){ $s=TimerPageState;return ($s.MainVisible-and-not$s.MainIconic-and$s.TimerSelected-and-not$s.SettingsSelected-and$s.ResetVisible-and$s.CountdownVisible-and-not$s.PagePresentationCover) }
function BreakWindow(){[EBR_SOAK_NATIVE]::FindWindow($script:process.Id,'EyeBreakReminder.Break')}
function Sample([int]$Cycle,[string]$Stage){
 $script:process.Refresh();if($script:process.HasExited){throw 'Application exited during soak.'}
 $proc=$script:process
 $diagnosticSample=($Cycle -eq 0 -or $Cycle -eq 1 -or $Cycle % 10 -eq 0)
 $childProcesses=@();$tcpConnectionCount=$null;$updateStagingFileCount=$null
 if($diagnosticSample){
  try{$childProcesses=@(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($proc.Id)" -ErrorAction Stop)}catch{Add-Event 'Child-process telemetry unavailable' 'NOT TESTED' $_.Exception.Message}
  $tcpSample=Get-ProcessTcpConnectionCount -ProcessId $proc.Id
  $tcpConnectionCount=$tcpSample.Count
  if(-not $tcpSample.Available){Add-Event 'TCP-connection telemetry unavailable' 'NOT TESTED' $tcpSample.Error}
  try{$updatesRoot=Join-Path $script:dataPath 'updates';$updateStagingFileCount=if(Test-Path -LiteralPath $updatesRoot -PathType Container){@(Get-ChildItem -LiteralPath $updatesRoot -Force -File -Recurse -ErrorAction Stop).Count}else{0}}catch{Add-Event 'Update-staging telemetry unavailable' 'NOT TESTED' $_.Exception.Message}
 }
 $row=[pscustomobject]@{
  Utc=[DateTime]::UtcNow.ToString('o');ElapsedSeconds=[math]::Round($script:started.Elapsed.TotalSeconds,1);Cycle=$Cycle;Stage=$Stage;ProcessId=$proc.Id
  UserObjects=[EBR_SOAK_NATIVE]::User($proc.Handle);GdiObjects=[EBR_SOAK_NATIVE]::Gdi($proc.Handle);HandleCount=$proc.HandleCount
  ThreadCount=$proc.Threads.Count;DiagnosticSample=$diagnosticSample;ChildProcessCount=if($diagnosticSample){$childProcesses.Count}else{$null};ChildProcessNames=if($diagnosticSample){(@($childProcesses|ForEach-Object{$_.Name})-join ';')}else{$null};TcpConnectionCount=$tcpConnectionCount;UpdateStagingFileCount=$updateStagingFileCount
  WorkingSetBytes=$proc.WorkingSet64;PrivateBytes=$proc.PrivateMemorySize64;CpuTotalMilliseconds=$proc.TotalProcessorTime.TotalMilliseconds
  TopLevelWindows=[EBR_SOAK_NATIVE]::CountWindows($proc.Id,$null);BreakWindowCount=[EBR_SOAK_NATIVE]::CountWindows($proc.Id,'EyeBreakReminder.Break')
  TimerStatus=(Status);TimerCountdown=(CountdownText);TrayAppearance=$script:trayAppearance;NotificationSetting='disabled in isolated soak fixture'
 }
 $script:metrics.Add($row);return $row
}
function Wait-Until([scriptblock]$Condition,[int]$Timeout,[string]$Stage,[int]$Cycle,[int]$PollMilliseconds=200){
 $watch=[Diagnostics.Stopwatch]::StartNew();$nextSample=0
 while($watch.Elapsed.TotalSeconds -lt $Timeout){
  if(& $Condition){return $true}
  if($watch.Elapsed.TotalSeconds -ge $nextSample){[void](Sample $Cycle $Stage);$nextSample=$watch.Elapsed.TotalSeconds+5}
  # Wait-Until uses caller-selected polling intervals to limit cross-process UI polling.
  Start-Sleep -Milliseconds $PollMilliseconds
 }
 return $false
}
function Wait-Break([int]$Timeout,[int]$Cycle){
 $script:observedBreak=[IntPtr]::Zero
 if(-not (Wait-Until {$script:observedBreak=BreakWindow;($script:observedBreak) -ne [IntPtr]::Zero} $Timeout 'waiting-for-break' $Cycle)){throw "Cycle $Cycle did not open a break window within $Timeout seconds."}
 return $script:observedBreak
}
function Wait-Closed([IntPtr]$Window,[int]$Timeout,[int]$Cycle,[string]$Action){
 if(-not (Wait-Until {(-not [EBR_SOAK_NATIVE]::IsWindow($Window)) -and (BreakWindow -eq [IntPtr]::Zero) -and (Status) -match 'Running'} $Timeout "closing-$Action" $Cycle)){throw "Cycle $Cycle did not return to work after $Action; status=$(Status)."}
}
function Capture([IntPtr]$Window,[string]$Name){
 if([EBR_SOAK_NATIVE]::GetForegroundWindow() -ne $Window){return}
 $r=New-Object EBR_SOAK_RECT;if(-not [EBR_SOAK_NATIVE]::GetWindowRect($Window,[ref]$r)){return}
 $w=$r.Right-$r.Left;$h=$r.Bottom-$r.Top;if($w -lt 100 -or $h -lt 100){return}
 $bmp=[Drawing.Bitmap]::new($w,$h);$g=[Drawing.Graphics]::FromImage($bmp)
 try{$g.CopyFromScreen($r.Left,$r.Top,0,0,$bmp.Size);$file=Join-Path $EvidenceDirectory $Name;$bmp.Save($file,[Drawing.Imaging.ImageFormat]::Png);$script:screenshots.Add($file);return $true}finally{$g.Dispose();$bmp.Dispose()}
}
function Set-Theme([int]$Theme,[int]$Cycle){
 if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($script:main,12))){throw 'Settings navigation did not respond.'}
 if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($script:main,134))){throw 'Appearance section did not respond.'}
 $combo=[EBR_SOAK_NATIVE]::ChildById($script:main,106);if($combo -eq [IntPtr]::Zero){throw 'Theme selector was not found.'}
 [void][EBR_SOAK_NATIVE]::SendMessageW($combo,0x014E,[IntPtr]$Theme,[IntPtr]::Zero)
 [void][EBR_SOAK_NATIVE]::SendMessageW([EBR_SOAK_NATIVE]::GetParent($combo),0x0111,[IntPtr]((1 -shl 16)-bor 106),$combo)
 $saved=Get-Content -LiteralPath (Join-Path $script:dataPath 'settings.ini') -Raw
 Check ($saved -match ("(?m)^theme=$Theme$")) "Cycle $Cycle persisted theme $Theme"
 if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($script:main,10))){throw 'Timer navigation did not respond after theme change.'}
}
function Get-SavedSetting([string]$Key){$content=Get-Content -LiteralPath (Join-Path $script:dataPath 'settings.ini') -Raw;$match=[regex]::Match($content,"(?m)^$([regex]::Escape($Key))=(.*)$");if(-not $match.Success){return $null};return $match.Groups[1].Value}
function Set-TrayAppearance([int]$Appearance,[int]$Cycle){
 if(-not($TrayAppearanceCoverage-or$TrayAppearanceProbe-or$TrayRestoreLifecycleProbe)){throw 'Tray appearance switching was requested outside the tray feature soak or focused appearance probe.'}
 if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($script:main,12))){throw "Cycle $Cycle Settings navigation failed before tray appearance change."}
 if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($script:main,134))){throw "Cycle $Cycle Appearance section failed before tray appearance change."}
 $combo=[EBR_SOAK_NATIVE]::ChildById($script:main,143);if($combo-eq[IntPtr]::Zero-or[EBR_SOAK_NATIVE]::ClassName($combo)-ne'ComboBox'){throw 'System tray appearance selector was not found.'}
 [void][EBR_SOAK_NATIVE]::SendMessageW($combo,0x014E,[IntPtr]$Appearance,[IntPtr]::Zero)
 $selected=[EBR_SOAK_NATIVE]::SendMessageW($combo,0x0147,[IntPtr]::Zero,[IntPtr]::Zero);if($selected.ToInt32()-ne$Appearance){throw "Tray appearance $Appearance could not be selected."}
 [void][EBR_SOAK_NATIVE]::SendMessageW([EBR_SOAK_NATIVE]::GetParent($combo),0x0111,[IntPtr]((1-shl 16)-bor 143),$combo)
 $saved=Get-SavedSetting 'trayAppearance';if($saved-cne[string]$Appearance){throw "Tray appearance $Appearance was not immediately persisted (saved '$saved')."}
 $script:trayAppearance=$Appearance
 Check $true "Cycle $Cycle saved tray appearance $Appearance" ([pscustomobject]@{TrayAppearance=$Appearance;SettingFileValue=$saved})
 if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($script:main,10))){throw 'Timer navigation did not respond after tray appearance change.'}
 if(-not(Wait-Until {TimerPageActive} 10 'tray-appearance-timer-page-ready' $Cycle)){throw "Cycle $Cycle timer-page transition did not finish after selecting the tray appearance; state=$(ConvertTo-Json (TimerPageState) -Compress), status=$(Status)."}
}
function Simulate-TaskbarCreated([int]$Cycle){
 $data=[EBR_SOAK_NOTIFYICONDATA]::new()
 $data.cbSize=[uint32][Runtime.InteropServices.Marshal]::SizeOf([type][EBR_SOAK_NOTIFYICONDATA])
 $data.hWnd=$script:main;$data.uID=1;$data.szTip='';$data.szInfo='';$data.szInfoTitle=''
 $deleted=[EBR_SOAK_NATIVE]::ShellNotifyIconW(2,[ref]$data)
 if(-not $deleted){throw "Cycle $Cycle could not remove only the isolated app tray icon before recreation simulation."}
 $message=[EBR_SOAK_NATIVE]::RegisterWindowMessageW('TaskbarCreated')
 if($message-lt0xC000){throw 'TaskbarCreated did not resolve to a registered Windows message.'}
 $result=[IntPtr]::Zero
 $sent=[EBR_SOAK_NATIVE]::SendMessageTimeoutW($script:main,$message,[IntPtr]::Zero,[IntPtr]::Zero,[uint32]2,[uint32]5000,[ref]$result)
 if($sent-eq[IntPtr]::Zero){throw 'The isolated application did not process the TaskbarCreated recreation message.'}
 Start-Sleep -Milliseconds 150
 $readded=[EBR_SOAK_NATIVE]::ShellNotifyIconW(2,[ref]$data)
 if(-not $readded){throw 'The app-scoped TaskbarCreated message did not restore the app tray registration.'}
 $result=[IntPtr]::Zero
 $sent=[EBR_SOAK_NATIVE]::SendMessageTimeoutW($script:main,$message,[IntPtr]::Zero,[IntPtr]::Zero,[uint32]2,[uint32]5000,[ref]$result)
 if($sent-eq[IntPtr]::Zero){throw 'The isolated application did not restore its tray registration after the confirmation probe.'}
 Check $true 'Application tray icon survives app-scoped TaskbarCreated recreation simulation' ([pscustomobject]@{Cycle=$Cycle;Simulation='Removed only the isolated HWND/uID icon, sent registered TaskbarCreated, verified NIM_ADD through a second delete, then re-added it';ExplorerTerminated=$false;ApplicationRunning=(-not$script:process.HasExited);TrayAppearance=$script:trayAppearance})
}
function Restore-IsolatedTray([int]$Cycle){
 $activate=[EBR_SOAK_NATIVE]::RegisterWindowMessageW('EyeBreakReminder.Activate.Native.1')
 if(-not [EBR_SOAK_NATIVE]::PostMessageW($script:main,$activate,[IntPtr]::Zero,[IntPtr]::Zero)){throw "Cycle $Cycle app tray restore could not be requested."}
 if(-not(Wait-Until {[EBR_SOAK_NATIVE]::IsWindowVisible($script:main)-and-not[EBR_SOAK_NATIVE]::IsIconic($script:main)} 5 'restore-main-window' $Cycle)){throw "Cycle $Cycle main window did not restore through the app's tray activation."}
}
function Test-ActiveBreakRestart([int]$Cycle){
 # Deliberately terminate only the owned test app during a break and verify its documented fresh-work restart behavior.
 if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($script:main,22))){throw 'Active-break restart probe could not start a manual break.'}
 $restartWindow=Wait-Break 12 $Cycle;$settingsHashBeforeRestart=(Get-FileHash -LiteralPath (Join-Path $script:dataPath 'settings.ini') -Algorithm SHA256).Hash;$oldPid=$script:process.Id;$script:process.Kill();if(-not $script:process.WaitForExit(10000)){throw 'Test application failed to exit for restart probe.'}
 $script:process.Dispose();$script:process=Start-Process -FilePath $exe -WorkingDirectory (Split-Path -Parent $exe) -PassThru;$script:main=[IntPtr]::Zero
 $opened=Wait-Until {$script:main=[EBR_SOAK_NATIVE]::FindWindow($script:process.Id,'EyeBreakReminder.Native');$script:main-ne[IntPtr]::Zero} 30 'restart-main-window' $Cycle
 $restored=$opened -and (Wait-Until {(Status)-match'Running' -and (BreakWindow)-eq[IntPtr]::Zero} 10 'restart-fresh-work' $Cycle)
 $settingsPreserved=(Get-FileHash -LiteralPath (Join-Path $script:dataPath 'settings.ini') -Algorithm SHA256).Hash -ceq $settingsHashBeforeRestart
 Check ($restored -and $settingsPreserved) 'Restart during an active break restores work state and preserves settings without replaying a break' ([pscustomobject]@{OldPid=$oldPid;NewPid=$script:process.Id;Status=if($script:main-ne[IntPtr]::Zero){Status}else{''};BreakWindowCount=[EBR_SOAK_NATIVE]::CountWindows($script:process.Id,'EyeBreakReminder.Break');SettingsPreserved=$settingsPreserved;SettingsSHA256=$settingsHashBeforeRestart})
}
function Measure-HiddenTray([int]$Seconds,[int]$Cycle){
 $pageState=TimerPageState
 if(-not(TimerPageActive)){throw "Cycle $Cycle hidden-tray measurement requires the Timer page to be selected; state=$(ConvertTo-Json $pageState -Compress), status=$(Status)."}
 Check $true "Cycle $Cycle hidden countdown probe starts on the selected Timer page with no presentation cover" $pageState
 $reset=[EBR_SOAK_NATIVE]::ChildById($script:main,21)
 if(-not[EBR_SOAK_NATIVE]::Click($reset)){throw "Cycle $Cycle could not reset the synthetic work interval before hidden-tray measurement."}
 if(-not(Wait-Until {(Status)-match'^Running' -and (CountdownSeconds)-ge55 -and (CountdownSeconds)-le60} 5 'hidden-tray-work-interval-reset' $Cycle)){throw "Cycle $Cycle did not start a fresh running work interval before hidden-tray measurement; status=$(Status), countdown=$(CountdownText)."}
 $resetStart=CountdownSeconds
 # Leave the app message loop idle, then observe before the unchanged eight-second deadline.
 $refreshWatch=[Diagnostics.Stopwatch]::StartNew()
 Start-Sleep -Milliseconds 7900
 $refreshStatus=Status;$refreshCountdown=CountdownSeconds;$refreshElapsedMs=$refreshWatch.ElapsedMilliseconds
 $decreased=($refreshElapsedMs -lt 8000 -and $refreshStatus -match '^Running' -and $refreshCountdown -ge0 -and $refreshCountdown -lt $resetStart)
 if(-not$decreased){
  $beforeDiagnostic=CountdownSeconds;$posted=[EBR_SOAK_NATIVE]::PostMessageW($script:main,0x0113,[IntPtr]1,[IntPtr]::Zero)
  $forcedRefresh=$posted-and(Wait-Until {(Status)-match'^Running' -and (CountdownSeconds)-lt$resetStart} 3 'diagnostic-render-timer-message' $Cycle)
  $diagnostic=[pscustomobject]@{TimerPageState=TimerPageState;CountdownAtReset=$resetStart;NaturalRefreshElapsedMilliseconds=$refreshElapsedMs;CountdownAtNaturalRefreshObservation=$refreshCountdown;StatusAtNaturalRefreshObservation=$refreshStatus;CountdownBeforeDiagnostic=$beforeDiagnostic;StatusBeforeDiagnostic=(Status);RenderTimerMessagePosted=$posted;CountdownAfterDiagnostic=CountdownSeconds;StatusAfterDiagnostic=(Status);CountdownChangedAfterDiagnostic=$forcedRefresh;DiagnosticOnly=$true}
  Add-Event "Cycle $Cycle natural countdown did not change; one diagnostic WM_TIMER was posted" 'INFO' $diagnostic
  throw "Cycle $Cycle work countdown did not decrease before the hidden-tray measurement; status=$(Status), countdown=$(CountdownText), diagnostic=$(ConvertTo-Json $diagnostic -Compress)."
 }
 $before=$refreshCountdown
 if($before-le($Seconds+5)){throw "Cycle $Cycle needs more than $($Seconds+5) work seconds to avoid crossing the break during its hidden-tray measurement; got $before."}
 if(-not [EBR_SOAK_NATIVE]::PostMessageW($script:main,0x0010,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Closing to the tray could not be requested.'}
 if(-not (Wait-Until {-not [EBR_SOAK_NATIVE]::IsWindowVisible($script:main)} 5 'main-window-hidden-to-tray' $Cycle)){throw 'The main window did not hide to the notification area.'}
 $cpuBefore=$script:process.TotalProcessorTime.TotalMilliseconds;$watch=[Diagnostics.Stopwatch]::StartNew();$sampleCount=0
 while($watch.Elapsed.TotalSeconds-lt$Seconds){$wait=[math]::Min(5,$Seconds-$watch.Elapsed.TotalSeconds);Start-Sleep -Milliseconds ([int]($wait*1000));[void](Sample $Cycle ("hidden-tray-mode-{0}"-f$script:trayAppearance));$sampleCount++}
 $script:process.Refresh();$cpuAfter=$script:process.TotalProcessorTime.TotalMilliseconds;$cpuPercent=[math]::Round(100*($cpuAfter-$cpuBefore)/(1000*[math]::Max(.001,$watch.Elapsed.TotalSeconds)),3)
 $activate=[EBR_SOAK_NATIVE]::RegisterWindowMessageW('EyeBreakReminder.Activate.Native.1')
 if(-not [EBR_SOAK_NATIVE]::PostMessageW($script:main,$activate,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'The isolated test app could not restore from its tray-hidden state.'}
 $visible=Wait-Until {[EBR_SOAK_NATIVE]::IsWindowVisible($script:main)} 5 'main-window-restored-from-tray' $Cycle
 $refreshed=$visible-and(Wait-Until {(Status)-match'^Running' -and (CountdownSeconds)-ge0 -and (CountdownSeconds)-lt$before} 5 'main-window-countdown-refreshed-after-tray-restore' $Cycle)
 $after=CountdownSeconds;$afterStatus=Status
 Check ($sampleCount-ge4-and$visible-and$refreshed-and$after-ge0-and$after-lt$before-and($afterStatus-match'^Running')) 'Hidden tray countdown kept advancing during a real-duration work-state observation' ([pscustomobject]@{TrayAppearance=$script:trayAppearance;Seconds=$watch.Elapsed.TotalSeconds;CountdownBefore=$before;CountdownRefreshElapsedMilliseconds=$refreshElapsedMs;CountdownAfter=$after;StatusAfter=$afterStatus;RefreshedAfterRestore=$refreshed;CpuPercentOfOneCore=$cpuPercent;Samples=$sampleCount})
 return [pscustomobject]@{TrayAppearance=$script:trayAppearance;DurationSeconds=[math]::Round($watch.Elapsed.TotalSeconds,2);CpuPercentOfOneCore=$cpuPercent;Samples=$sampleCount;CountdownBefore=$before;CountdownRefreshSeconds=[math]::Round($refreshElapsedMs/1000,3);CountdownAfter=$after;StatusAfter=$afterStatus;RefreshedAfterRestore=$refreshed}
}
function Read-AccentPreference([string]$ColorKey,[string]$CustomKey){
 $content=Get-Content -LiteralPath (Join-Path $script:dataPath 'settings.ini') -Raw
 [pscustomobject]@{
  Color=[regex]::Match($content,"(?m)^$([regex]::Escape($ColorKey))=(.*)$").Groups[1].Value
  Custom=[regex]::Match($content,"(?m)^$([regex]::Escape($CustomKey))=(.*)$").Groups[1].Value
 }
}
function Get-PickerFieldText([IntPtr]$Field){
 $messageResult=[IntPtr]::Zero;$sent=[EBR_SOAK_NATIVE]::SendMessageTimeoutW($Field,0x000E,[IntPtr]::Zero,[IntPtr]::Zero,[uint32]2,[uint32]3000,[ref]$messageResult)
 if($sent-eq[IntPtr]::Zero){throw "Timed out reading ChooseColorW RGB edit length for HWND 0x$('{0:X}' -f $Field.ToInt64())."}
 $capacity=[Math]::Max(2,$messageResult.ToInt32()+2);$buffer=[Runtime.InteropServices.Marshal]::AllocHGlobal($capacity*2)
 try{$messageResult=[IntPtr]::Zero;$sent=[EBR_SOAK_NATIVE]::SendMessageTimeoutW($Field,0x000D,[IntPtr]::new($capacity),$buffer,[uint32]2,[uint32]3000,[ref]$messageResult);if($sent-eq[IntPtr]::Zero){throw "Timed out reading ChooseColorW RGB edit text for HWND 0x$('{0:X}' -f $Field.ToInt64())."};return [Runtime.InteropServices.Marshal]::PtrToStringUni($buffer)}
 finally{[Runtime.InteropServices.Marshal]::FreeHGlobal($buffer)}
}
function Set-PickerRgb([IntPtr]$Dialog,[int]$Red,[int]$Green,[int]$Blue){
 foreach($item in @(@{Id=706;Value=$Red},@{Id=707;Value=$Green},@{Id=708;Value=$Blue})){
  $field=[EBR_SOAK_NATIVE]::ChildById($Dialog,$item.Id);if($field-eq[IntPtr]::Zero-or[EBR_SOAK_NATIVE]::ClassName($field)-ne'Edit'){throw "ChooseColorW RGB field $($item.Id) is missing."}
  [void][EBR_SOAK_NATIVE]::SendMessageW($field,0x00B1,[IntPtr]::Zero,[IntPtr](-1))
  [void][EBR_SOAK_NATIVE]::SendMessageW($field,0x0102,[IntPtr]0x08,[IntPtr]::Zero)
  foreach($digit in ([string]$item.Value).ToCharArray()){[void][EBR_SOAK_NATIVE]::SendMessageW($field,0x0102,[IntPtr][int][char]$digit,[IntPtr]::Zero)}
  $notification=($item.Id -bor (0x0300 -shl 16));[void][EBR_SOAK_NATIVE]::SendMessageW([EBR_SOAK_NATIVE]::GetParent($field),0x0111,[IntPtr]$notification,$field)
  $actual=(Get-PickerFieldText $field).Trim();if($actual-ne[string]$item.Value){throw "ChooseColorW RGB field $($item.Id) did not retain the native character input ($actual)."}
 }
}
function Invoke-PickerOperation([int]$Cycle){
 $work=($Cycle%2-eq 1);$buttonId=if($work){127}else{128};$mode=if($work){'Work'}else{'Break'};$desired=if($work){@(139,92,246)}else{@(249,115,22)};$desiredColor=if($work){0x8B5CF6}else{0xF97316};$cancelColor=if($work){@(1,2,3)}else{@(3,2,1)};$key=if($work){'workAccentColor'}else{'breakAccentColor'};$customKey=if($work){'customWorkAccent'}else{'customBreakAccent'}
 $before=Read-AccentPreference $key $customKey
 [void](Sample $Cycle 'before-picker')
 if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($script:main,12))){throw "Cycle $Cycle Settings navigation failed before $mode picker."}
 if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($script:main,134))){throw "Cycle $Cycle Appearance section failed before $mode picker."}
 $button=[EBR_SOAK_NATIVE]::ChildById($script:main,$buttonId);if($button-eq[IntPtr]::Zero-or-not[EBR_SOAK_NATIVE]::IsWindowEnabled($button)){throw "Cycle $Cycle $mode picker button is missing or disabled."}
 # BN_CLICKED is zero: post the real WM_COMMAND low word and source HWND.
 $wParam=[IntPtr]$buttonId;if(-not[EBR_SOAK_NATIVE]::PostMessageW($script:main,0x0111,$wParam,$button)){throw "Cycle $Cycle asynchronous $mode picker command failed."}
 $watch=[Diagnostics.Stopwatch]::StartNew();$dialog=[IntPtr]::Zero;while($watch.Elapsed.TotalSeconds-lt8){$dialog=[EBR_SOAK_NATIVE]::FindWindow($script:process.Id,'#32770');if($dialog-ne[IntPtr]::Zero){break};Start-Sleep -Milliseconds 50};if($dialog-eq[IntPtr]::Zero){throw "Cycle $Cycle native $mode colour picker did not open."}
 [void](Sample $Cycle 'picker-open')
 $accept=($Cycle%4-eq 1-or$Cycle%4-eq 2)
 if($accept){Set-PickerRgb $dialog $desired[0] $desired[1] $desired[2]}else{Set-PickerRgb $dialog $cancelColor[0] $cancelColor[1] $cancelColor[2]}
 $resultId=if($accept){1}else{2};$resultButton=[EBR_SOAK_NATIVE]::ChildById($dialog,$resultId);if($resultButton-eq[IntPtr]::Zero-or-not[EBR_SOAK_NATIVE]::Click($resultButton)){throw "Cycle $Cycle native picker $(if($accept){'OK'}else{'Cancel'}) failed."}
 $watch=[Diagnostics.Stopwatch]::StartNew();while([EBR_SOAK_NATIVE]::IsWindow($dialog)-and$watch.Elapsed.TotalSeconds-lt8){Start-Sleep -Milliseconds 50};if([EBR_SOAK_NATIVE]::IsWindow($dialog)){throw "Cycle $Cycle native picker failed to close."}
 [void](Sample $Cycle 'picker-closed')
 if($accept){$expectedFlag='1';$expectedValue=[string]$desiredColor}else{$expectedFlag=$before.Custom;$expectedValue=$before.Color}
 $first=Read-AccentPreference $key $customKey;$actual=$first
 $persistence=[Diagnostics.Stopwatch]::StartNew()
 # ChooseColorW closes the window before its caller applies and saves the selection.
 while($accept-and($actual.Custom-ne$expectedFlag-or$actual.Color-ne$expectedValue)-and$persistence.ElapsedMilliseconds-lt5000){
  Start-Sleep -Milliseconds 25
  $actual=Read-AccentPreference $key $customKey
 }
 Check ($actual.Custom-eq$expectedFlag-and$actual.Color-eq$expectedValue) "Cycle $Cycle $mode picker $(if($accept){'OK'}else{'Cancel'}) $(if($accept){'persists selected RGB'}else{'preserves saved RGB'})" ([pscustomobject]@{Mode=$mode;Accepted=$accept;ExpectedCustom=$expectedFlag;ActualCustom=$actual.Custom;ExpectedColor=$expectedValue;ActualColor=$actual.Color;FirstCustom=$first.Custom;FirstColor=$first.Color;PersistenceWaitMs=$persistence.ElapsedMilliseconds})
 if(-not[EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($script:main,10))){throw "Cycle $Cycle Timer navigation failed after $mode picker."}
}
function Act-On-Break([IntPtr]$Window,[string]$Action,[int]$Cycle){
 switch($Action){
  'Skip' {if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($Window,24))){throw "Cycle $Cycle Skip button failed."};Wait-Closed $Window 12 $Cycle 'Skip'}
  'Complete' {if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($Window,23))){throw "Cycle $Cycle I'm back button failed."};Wait-Closed $Window 12 $Cycle "I'm back"}
  'Escape' {
   [void][EBR_SOAK_NATIVE]::SetForegroundWindow($Window)
   $foregroundConfirmed=Wait-Until {[EBR_SOAK_NATIVE]::GetForegroundWindow()-eq$Window} 3 'escape-foreground' $Cycle
   if($foregroundConfirmed){
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
    $escapeClosed=Wait-Until {(-not [EBR_SOAK_NATIVE]::IsWindow($Window)) -and (BreakWindow)-eq[IntPtr]::Zero -and (Status)-match'Running'} 5 'escape-key-delivery' $Cycle
    if($escapeClosed){Add-Event 'Escape keyboard input closed reminder' 'PASS'}
    else{
     Add-Event 'Escape keyboard input closed reminder' 'FAIL' 'Foreground was confirmed, but the reminder remained open after the Escape key was sent.'
     if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($Window,24))){throw "Cycle $Cycle Escape failed and Skip cleanup did not respond."}
     Wait-Closed $Window 12 $Cycle 'Skip after Escape failure'
    }
   }else{
    Add-Event 'Escape keyboard input delivered to reminder' 'NOT TESTED' 'Runner did not grant or confirm foreground focus, so this environment could not exercise the real Escape key path.'
    if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($Window,24))){throw "Cycle $Cycle Escape was unavailable and Skip cleanup did not respond."}
    Wait-Closed $Window 12 $Cycle 'Skip after Escape input unavailable'
   }
  }
  'Close' {[void][EBR_SOAK_NATIVE]::SendMessageW($Window,0x0010,[IntPtr]::Zero,[IntPtr]::Zero);Wait-Closed $Window 12 $Cycle 'window close'}
  'Natural' {Wait-Closed $Window 45 $Cycle 'natural completion'}
 }
}
function Snooze-Window([IntPtr]$Window,[int]$Cycle){
 if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($Window,25))){throw "Cycle $Cycle Snooze did not respond."}
 if(-not (Wait-Until {(Status) -match 'Snoozed' -and (BreakWindow) -eq [IntPtr]::Zero} 10 'snoozed-state' $Cycle)){throw "Cycle $Cycle Snoozed status not observed."}
 [void](Sample $Cycle 'snoozed-window-closed')
 return Wait-Break 80 $Cycle
}
function Median([double[]]$Values){$s=@($Values|Sort-Object);if($s.Count%2){return [double]$s[[int][math]::Floor($s.Count/2)]};return ([double]$s[$s.Count/2-1]+[double]$s[$s.Count/2])/2}
function Slope([double[]]$Values){$n=$Values.Count;if($n-lt 2){return 0.0};$sx=$n*($n+1)/2.0;$sy=($Values|Measure-Object -Sum).Sum;$sxx=$n*($n+1)*(2*$n+1)/6.0;$sxy=0.0;for($i=0;$i-lt $n;$i++){$sxy+=($i+1)*$Values[$i]};return ($n*$sxy-$sx*$sy)/($n*$sxx-$sx*$sx)}
function Summary([string]$Name,[string]$Property,[int]$FirstCycle=1){$rows=@($script:cycleRecords|Where-Object{[int]$_.Cycle-ge$FirstCycle});if($rows.Count-lt5){throw "At least five cycle samples are required for the $Name summary beginning at cycle $FirstCycle."};$v=[double[]]@($rows|ForEach-Object{[double]$_.$Property});[pscustomobject]@{Resource=$Name;FirstCycle=$FirstCycle;CycleSamples=$rows.Count;StartMedian=(Median ([double[]]@($v|Select-Object -First 5)));EndMedian=(Median ([double[]]@($v|Select-Object -Last 5)));SlopePerCycle=[math]::Round((Slope $v),5);Minimum=($v|Measure-Object -Minimum).Minimum;Maximum=($v|Measure-Object -Maximum).Maximum}}
function SummaryFromMetrics([string]$Name,[string]$Property){
 $byCycle=@($script:metrics|Group-Object Cycle|Sort-Object{[int]$_.Name})
 $v=[double[]]@($byCycle|ForEach-Object{$samples=[double[]]@($_.Group|ForEach-Object{[double]$_.$Property});[double](Median $samples)})
 [pscustomobject]@{Resource=$Name;StartMedian=(Median ([double[]]@($v|Select-Object -First 5)));EndMedian=(Median ([double[]]@($v|Select-Object -Last 5)));SlopePerCycle=[math]::Round((Slope $v),5);Minimum=($v|Measure-Object -Minimum).Minimum;Maximum=($v|Measure-Object -Maximum).Maximum;CycleGroups=$v.Count;Aggregation='median of every process sample grouped by cycle'}
}
$script:result=$null
try{
 if($env:GITHUB_ACTIONS-ne'true' -or $env:RUNNER_ENVIRONMENT-ne'github-hosted' -or $env:RUNNER_OS-ne'Windows'){throw 'Refusing a long soak outside a disposable GitHub-hosted Windows runner.'}
 $exe=(Resolve-Path -LiteralPath $ExecutablePath -ErrorAction Stop).Path;$version=(Get-Item -LiteralPath $exe).VersionInfo;$hash=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()
 if($version.ProductName-ne'Eye Break Reminder' -or $version.ProductVersion-notmatch ('^'+[regex]::Escape($ExpectedProductVersion)+'(\.0)?$')){throw "Expected Eye Break Reminder $ExpectedProductVersion, got $($version.ProductName) $($version.ProductVersion)."}
 if($ExpectedProductVersion-eq'1.2.0' -and $hash-cne'2895c80f942dd03186305d913516700552524ec5ba9a77da0dab457a3265fcc6'){throw "Published v1.2.0 hash mismatch: $hash"}
 if(-not [Environment]::UserInteractive -or [EBR_SOAK_NATIVE]::FindWindowW('Shell_TrayWnd',$null)-eq[IntPtr]::Zero){throw 'Interactive Explorer desktop unavailable; this is not an equivalent soak.'}
 $script:dataPath=Join-Path ([Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData)) 'EyeBreakReminder'
 if(Test-Path -LiteralPath $script:dataPath){throw "Refusing to overwrite existing test profile data: $script:dataPath"}
 if([EBR_SOAK_NATIVE]::FindWindowW('EyeBreakReminder.Native',$null)-ne[IntPtr]::Zero){throw 'Refusing to run alongside an existing application.'}
 [void][IO.Directory]::CreateDirectory($script:dataPath);$script:ownedData=$true
 $settings=@('workMinutes=1','breakSeconds=30','theme=2','breakModeColors=1','alarm=0','notifications=0','repeat=0','snooze=1','autoStart=1','startup=0','tray=1','restore=1','history=1','trayExplained=1','trayAppearance=0')-join"`n"
 if($settings.Contains("`r")){throw 'Test settings fixture must use LF-only newlines because the production settings reader parses raw bytes.'}
 [IO.File]::WriteAllText((Join-Path $script:dataPath 'settings.ini'),$settings,[Text.UTF8Encoding]::new($false))
 $script:process=Start-Process -FilePath $exe -WorkingDirectory (Split-Path -Parent $exe) -PassThru
 if(-not (Wait-Until {$script:main=[EBR_SOAK_NATIVE]::FindWindow($script:process.Id,'EyeBreakReminder.Native');$script:main-ne[IntPtr]::Zero} 30 'initial-main-window' 0)){throw 'Application main window did not appear.'}
 if(-not (Wait-Until {(Status)-match'Running'} 10 'initial-running' 0)){throw "Timer did not start; status=$(Status)."}
 for($n=0;$n-lt 12;$n++){Start-Sleep -Seconds 1;[void](Sample 0 'idle-baseline')}
 $warm=@($script:metrics|Where-Object{$_.Stage -eq 'idle-baseline'}|ForEach-Object{[double]$_.UserObjects});$idleRange=[double](($warm|Measure-Object -Maximum).Maximum)-[double](($warm|Measure-Object -Minimum).Minimum)
 Add-Event 'Idle resource baseline captured' 'INFO' ([pscustomobject]@{Samples=$warm.Count;UserMinimum=($warm|Measure-Object -Minimum).Minimum;UserMaximum=($warm|Measure-Object -Maximum).Maximum;UserRange=$idleRange})
 $workControl=[EBR_SOAK_NATIVE]::ChildById($script:main,100);$breakControl=[EBR_SOAK_NATIVE]::ChildById($script:main,101);$workSetting=[EBR_SOAK_NATIVE]::Text($workControl).Trim();$breakSetting=[EBR_SOAK_NATIVE]::Text($breakControl).Trim()
 $traySetting=if($ExpectedProductVersion-eq'2.1.0'){Get-SavedSetting 'trayAppearance'}else{$null};$trayDefaultValid=$ExpectedProductVersion-ne'2.1.0'-or$traySetting-eq'0'
 Check ($workSetting -eq '1' -and $breakSetting -eq '30' -and $trayDefaultValid) 'Isolated UI loaded the one-minute work interval, 30-second break and applicable tray default' ([pscustomobject]@{WorkMinutes=$workSetting;BreakSeconds=$breakSetting;ExpectedProductVersion=$ExpectedProductVersion;TrayAppearance=$traySetting;SettingsSHA256=(Get-FileHash -LiteralPath (Join-Path $script:dataPath 'settings.ini') -Algorithm SHA256).Hash})
 if($workSetting -ne '1' -or $breakSetting -ne '30' -or -not$trayDefaultValid){throw "Test profile settings were not loaded through the application UI; work=$workSetting break=$breakSetting tray=$traySetting."}
 if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($script:main,21))){throw 'Timer reset button did not respond before the scheduled soak.'}
 $timerFile=Join-Path $script:dataPath 'timer.dat';$savedTimer=(Get-Content -LiteralPath $timerFile -Raw).Trim()-split'\s+'
 if($savedTimer.Count-ne 6 -or [math]::Abs([double]::Parse($savedTimer[3],[System.Globalization.CultureInfo]::InvariantCulture)-60.0)-gt 0.01){throw "Reset did not persist a 60-second work interval to timer.dat: $($savedTimer -join ' ')."}
 $countdownStart=CountdownSeconds
 if($countdownStart -lt 55 -or $countdownStart -gt 60){throw "Reset timer countdown should be near one minute; UI shows '$(CountdownText)' and saved duration $($savedTimer[3]) seconds."}
 if(-not (Wait-Until {(CountdownSeconds) -lt $countdownStart} 8 'real-countdown-decreasing' 0)){throw "The real application countdown did not decrease from $countdownStart seconds; UI shows '$(CountdownText)'."}
 Add-Event 'Real application countdown decreased after reset' 'PASS' ([pscustomobject]@{StartSeconds=$countdownStart;ObservedSeconds=(CountdownSeconds);SavedDurationSeconds=$savedTimer[3];Mode='Unaccelerated production executable'})
 if($TrayRestoreLifecycleProbe){
  Set-TrayAppearance 0 0
  [void][EBR_SOAK_NATIVE]::ShowWindow($script:main,6)
  if(-not(Wait-Until {-not [EBR_SOAK_NATIVE]::IsWindowVisible($script:main)} 5 'minimized-to-tray' 0)){throw 'The configured minimize operation did not hide the window in the tray.'}
  [void][EBR_SOAK_NATIVE]::ShowWindow($script:main,9)
  if(-not(Wait-Until {TimerPageActive} 5 'raw-restore-visible' 0)){throw 'Raw ShowWindow restore did not reveal the Timer page.'}
  if(-not [EBR_SOAK_NATIVE]::Click([EBR_SOAK_NATIVE]::ChildById($script:main,21))){throw 'Could not reset the timer after the raw restore.'}
  $rawStart=CountdownSeconds
  $watch=[Diagnostics.Stopwatch]::StartNew()
  Start-Sleep -Milliseconds 7900
  $rawEnd=CountdownSeconds
  $elapsed=$watch.ElapsedMilliseconds
  Add-Event 'Raw ShowWindow restore countdown observation (diagnostic)' 'INFO' ([pscustomobject]@{Before=$rawStart;After=$rawEnd;ElapsedMilliseconds=$elapsed;Timer=TimerPageState})
  [void][EBR_SOAK_NATIVE]::ShowWindow($script:main,6)
  if(-not(Wait-Until {-not [EBR_SOAK_NATIVE]::IsWindowVisible($script:main)} 5 'minimized-before-app-restore' 0)){throw 'Could not repeat the tray minimize operation.'}
  Restore-IsolatedTray 0
  Check (TimerPageActive) 'App activation restores the selected Timer page from minimize-to-tray'
  $originalHidden=Measure-HiddenTray 20 0
  Set-TrayAppearance 1 0
  $numericalHidden=Measure-HiddenTray 20 0
  Set-TrayAppearance 2 0
  $circularHidden=Measure-HiddenTray 20 0
  Simulate-TaskbarCreated 0
  Test-ActiveBreakRestart 0
  $script:result=[pscustomobject]@{Version=$ExpectedProductVersion;SHA256=$hash;Mode='Focused frozen tray restore and lifecycle';RequestedCycles=0;CompletedCycles=0;TrayAppearanceTelemetry=[pscustomobject]@{OriginalHidden=$originalHidden;NumericalHidden=$numericalHidden;CircularHidden=$circularHidden};Events=@();Pass=0;Fail=0;NotTested=0}
  return
 }
 if($TrayAppearanceProbe){
  [void][EBR_SOAK_NATIVE]::ShowWindow($script:main,6)
  if(-not(Wait-Until {[EBR_SOAK_NATIVE]::IsIconic($script:main)} 5 'tray-probe-minimize' 0)){throw 'Focused tray probe could not minimize the isolated main window.'}
  [void][EBR_SOAK_NATIVE]::ShowWindow($script:main,9)
  if(-not(Wait-Until {[EBR_SOAK_NATIVE]::IsWindowVisible($script:main)-and-not[EBR_SOAK_NATIVE]::IsIconic($script:main)} 5 'tray-probe-restore' 0)){throw 'Focused tray probe could not restore the isolated main window.'}
  Check $true 'Focused tray probe restored the isolated main window before switching appearances'
  Set-TrayAppearance 1 0
  $numericalHidden=Measure-HiddenTray 20 0
  Set-TrayAppearance 2 0
  $circularHidden=Measure-HiddenTray 20 0
  Set-TrayAppearance 0 0
  $originalHidden=Measure-HiddenTray 20 0
  $script:trayAppearanceTelemetry=[pscustomobject]@{OriginalHidden=$originalHidden;NumericalHidden=$numericalHidden;CircularHidden=$circularHidden;Comparison='real-duration hidden-window samples from the same isolated process'}
  Add-Event 'Hidden CPU activity compared across all three tray modes' 'INFO' $script:trayAppearanceTelemetry
  $script:result=[pscustomobject]@{Application='Eye Break Reminder';Test='Tray appearance persistence and hidden countdown probe';Version=$ExpectedProductVersion;SHA256=$hash;Mode='Tray appearance state, real hidden countdown and persistence probe after minimize and restore';RequestedCycles=0;CompletedCycles=0;AppearanceSequence=@(1,2,0);TrayAppearanceTelemetry=$script:trayAppearanceTelemetry;Screenshots=$script:screenshots.ToArray();Events=@();Pass=0;Fail=0;NotTested=0}
  return
 }
 $cycleLimit=if($PickerPersistenceProbe){4}else{$Cycles}
 for($i=1;$i-le$cycleLimit;$i++){
  if($TrayAppearanceCoverage){$appearance=if($i-le10){0}elseif($i-le55){1}elseif($i-le100){2}elseif($i%2-eq1){1}else{2};if($appearance-ne$script:trayAppearance){Set-TrayAppearance $appearance $i}}
  $before=Sample $i 'before-break-window'
  $window=Wait-Break 105 $i
  $opened=[EBR_SOAK_NATIVE]::CountWindows($script:process.Id,'EyeBreakReminder.Break')
  if($opened-ne 1){throw "Cycle $i expected one break window; got $opened."}
  $open=Sample $i 'break-window-open'
  if($i-eq 1 -or $i-eq [math]::Ceiling($Cycles/2) -or $i-eq $Cycles){[void](Capture $window ("break-window-cycle-{0:D4}.png"-f$i))}
  if($i%30-eq 0){
   $window=Snooze-Window $window $i
   $window=Snooze-Window $window $i
   Act-On-Break $window 'Skip' $i
   $action='Snooze twice then Skip';$windowCount=3
  }else{
   switch($i%5){1{$action='Skip'} 2{$action='Complete'} 3{$action='Escape'} 4{$action='Close'} 0{$action='Natural'}}
   Act-On-Break $window $action $i;$windowCount=1
  }
  Start-Sleep -Milliseconds 300;$after=Sample $i 'after-break-closed'
  $row=[pscustomobject]@{Cycle=$i;TrayAppearance=$script:trayAppearance;Action=$action;BreakWindowsOpened=$windowCount;UserBefore=$before.UserObjects;UserDuring=$open.UserObjects;UserAfter=$after.UserObjects;GdiBefore=$before.GdiObjects;GdiDuring=$open.GdiObjects;GdiAfter=$after.GdiObjects;HandlesBefore=$before.HandleCount;HandlesAfter=$after.HandleCount;PrivateBytesAfter=$after.PrivateBytes;WorkingSetAfter=$after.WorkingSetBytes;CpuMsAfter=$after.CpuTotalMilliseconds;WindowsAfter=$after.TopLevelWindows;BreakWindowsAfter=$after.BreakWindowCount;StatusAfter=$after.TimerStatus;ElapsedSeconds=$after.ElapsedSeconds}
  $script:cycleRecords.Add($row);Check ($after.BreakWindowCount-eq 0 -and $after.TimerStatus-match'Running') "Cycle $i reminder window closed and work resumed" $row
  if($i%20-eq 0){Set-Theme (($i/20)%5) $i}
  if($i-le100){Invoke-PickerOperation $i}
  if($i%10-eq 0){[void][EBR_SOAK_NATIVE]::ShowWindow($script:main,6);if(-not(Wait-Until {[EBR_SOAK_NATIVE]::IsIconic($script:main)} 5 'minimize-main-window' $i)){throw "Cycle $i main window did not minimize."};[void](Sample $i 'main-window-minimized');Restore-IsolatedTray $i;[void](Sample $i 'main-window-restored');Check $true "Cycle $i minimize and restore preserves the main window"}
  if($i%25-eq 0){
   $pause=[EBR_SOAK_NATIVE]::ChildById($script:main,20)
   if(-not [EBR_SOAK_NATIVE]::Click($pause)){throw "Cycle $i Pause did not respond."}
   if(-not (Wait-Until {(Status)-match'Paused'} 5 'pause-state' $i)){throw "Cycle $i pause state not observed."}
   if(-not [EBR_SOAK_NATIVE]::Click($pause)){throw "Cycle $i Resume did not respond."}
   if(-not (Wait-Until {(Status)-match'Running'} 5 'resume-state' $i)){throw "Cycle $i resume state not observed."}
   Check $true "Cycle $i pause and resume preserved timer operation"
  }
  if($i%10-eq 0){Write-Output ("{0}/{1} scheduled cycles; USER={2}; GDI={3}; handles={4}; elapsed={5}"-f$i,$Cycles,$after.UserObjects,$after.GdiObjects,$after.HandleCount,$script:started.Elapsed.ToString('hh\:mm\:ss'))}
 }
 if($TrayAppearanceCoverage){
  $originalCycles=@($script:cycleRecords|Where-Object{$_.TrayAppearance-eq0}).Count;$numericalCycles=@($script:cycleRecords|Where-Object{$_.TrayAppearance-eq1}).Count;$circularCycles=@($script:cycleRecords|Where-Object{$_.TrayAppearance-eq2}).Count
  Check ($originalCycles-ge10-and$numericalCycles-ge40-and$circularCycles-ge40) 'Mandatory soak exercised Original, Numerical and Circular modes plus repeated switching' ([pscustomobject]@{OriginalCycles=$originalCycles;NumericalCycles=$numericalCycles;CircularCycles=$circularCycles;RapidSwitchCycles=10})
 }
 if($PickerPersistenceProbe){
  $script:result=[pscustomobject]@{Version=$ExpectedProductVersion;SHA256=$hash;Mode='Focused picker persistence';CompletedCycles=$script:cycleRecords.Count;DurationSeconds=[math]::Round($script:started.Elapsed.TotalSeconds,1);Events=@();Pass=0;Fail=0;NotTested=0}
  return
 }
 $pickerOk=@($script:events|Where-Object{$_.Name-match'picker OK' -and $_.Status-eq'PASS'}).Count;$pickerCancel=@($script:events|Where-Object{$_.Name-match'picker Cancel' -and $_.Status-eq'PASS'}).Count
 Check ($Cycles-ge110-and$pickerOk-ge50-and$pickerCancel-ge50) 'Combined soak completed at least 110 reminder cycles and 100 native picker operations with both OK and Cancel' ([pscustomobject]@{ReminderCycles=$script:cycleRecords.Count;PickerOk=$pickerOk;PickerCancel=$pickerCancel;PickerTotal=$pickerOk+$pickerCancel})
 $user=Summary 'USER objects' 'UserAfter';$gdi=Summary 'GDI objects' 'GdiAfter';$handles=Summary 'process handles' 'HandlesAfter';$private=Summary 'private bytes' 'PrivateBytesAfter';$working=Summary 'working set bytes' 'WorkingSetAfter'
 $diagnosticRows=@($script:metrics|Where-Object{$_.DiagnosticSample});$incompleteDiagnosticRows=@($diagnosticRows|Where-Object{$null-eq$_.ChildProcessCount-or$null-eq$_.TcpConnectionCount-or$null-eq$_.UpdateStagingFileCount})
 Check ($diagnosticRows.Count-ge12-and$incompleteDiagnosticRows.Count-eq0) 'Periodic child-process, TCP-connection and updater-staging-file telemetry collected' ([pscustomobject]@{DiagnosticSamples=$diagnosticRows.Count;IncompleteSamples=$incompleteDiagnosticRows.Count;ChildProcessCounts=@($diagnosticRows|ForEach-Object{$_.ChildProcessCount});TcpConnectionCounts=@($diagnosticRows|ForEach-Object{$_.TcpConnectionCount});UpdateStagingFileCounts=@($diagnosticRows|ForEach-Object{$_.UpdateStagingFileCount});Sampling='cycle 0, cycle 1 and every tenth cycle'})
 $drift=$user.EndMedian-$user.StartMedian
 if($ExpectedResourceBehavior-eq'Growth'){$minimum=[math]::Max(4,[math]::Floor($Cycles*0.5));Check ($user.SlopePerCycle-ge 0.5 -and $drift-ge$minimum) 'Published v1.2.0 reproduces sustained USER-object growth' ([pscustomobject]@{SlopePerCycle=$user.SlopePerCycle;StartMedian=$user.StartMedian;EndMedian=$user.EndMedian;Drift=$drift;MinimumExpectedDrift=$minimum;Basis='Half the observed approximately +2 USER objects per break window.'})}
 else{$limit=$idleRange+1;Check ($user.SlopePerCycle-le($limit/[math]::Max(1,$Cycles)) -and $drift-le$limit) 'Candidate USER-object trend remains within measured idle noise' ([pscustomobject]@{SlopePerCycle=$user.SlopePerCycle;StartMedian=$user.StartMedian;EndMedian=$user.EndMedian;Drift=$drift;IdleRange=$idleRange;AllowedDrift=$limit;Basis='Idle range plus one USER object; sustained positive trend is rejected.'})}
 Check (@($script:cycleRecords|Where-Object{$_.BreakWindowsAfter -ne 0}).Count-eq 0) 'All scheduled break windows were destroyed'
 $gdiWarmupCycles=12;$gdiSteady=Summary 'GDI objects steady state' 'GdiAfter' ($gdiWarmupCycles+1);$gdiSteadyDrift=$gdiSteady.EndMedian-$gdiSteady.StartMedian;$handleDrift=$handles.EndMedian-$handles.StartMedian;$privateDrift=$private.EndMedian-$private.StartMedian;$workingDrift=$working.EndMedian-$working.StartMedian
 Check ($gdi.SlopePerCycle-le0.10-and$gdiSteadyDrift-le2-and$gdiSteady.SlopePerCycle-le0.10) 'GDI-object trend stays bounded after UI and tray-renderer warm-up across repeated reminder, picker, settings and theme cycles' ([pscustomobject]@{ColdStartTrend=$gdi;SteadyStateTrend=$gdiSteady;WarmupCycles=$gdiWarmupCycles;AllowedSteadyMedianDrift=2;AllowedFullRunSlopePerCycle=0.10;AllowedSteadySlopePerCycle=0.10})
 Check ($handleDrift-le5-and$handles.SlopePerCycle-le0.15) 'Process-handle trend has no sustained growth across the combined soak' ([pscustomobject]@{Trend=$handles;AllowedMedianDrift=5;AllowedSlopePerCycle=0.15})
 Check ($privateDrift-le4194304-and$private.SlopePerCycle-le65536) 'Private-byte trend remains bounded across the combined soak' ([pscustomobject]@{Trend=$private;AllowedMedianDrift=4194304;AllowedSlopePerCycle=65536})
 Check ($workingDrift-le20971520-and$working.SlopePerCycle-le262144) 'Working-set trend remains bounded across the combined soak' ([pscustomobject]@{Trend=$working;AllowedMedianDrift=20971520;AllowedSlopePerCycle=262144})
 if($TrayAppearanceCoverage){
  Set-TrayAppearance 0 ($Cycles+1);$originalHidden=Measure-HiddenTray 20 ($Cycles+1)
  Set-TrayAppearance 1 ($Cycles+2);$numericalHidden=Measure-HiddenTray 20 ($Cycles+2)
  Set-TrayAppearance 2 ($Cycles+3);$circularHidden=Measure-HiddenTray 20 ($Cycles+3)
   Simulate-TaskbarCreated ($Cycles+4)
  $script:trayAppearanceTelemetry=[pscustomobject]@{OriginalHidden=$originalHidden;NumericalHidden=$numericalHidden;CircularHidden=$circularHidden;Comparison='real-duration hidden-window samples from the same isolated process'}
  Add-Event 'Hidden CPU activity compared across all three tray modes' 'INFO' $script:trayAppearanceTelemetry
 }
 Add-Event 'Picker and window interaction coverage' 'INFO' ([pscustomobject]@{PickerOperations=@($script:events|Where-Object{$_.Name-match'picker (OK|Cancel)'}).Count;PickerOK=@($script:events|Where-Object{$_.Name-match'picker OK'}).Count;PickerCancel=@($script:events|Where-Object{$_.Name-match'picker Cancel'}).Count;MinimizeRestoreCycles=[int][math]::Floor($Cycles/10);ReminderCycles=$script:cycleRecords.Count})
 Test-ActiveBreakRestart ($Cycles+1)
 $script:result=[pscustomobject]@{Application='Eye Break Reminder';Test='Comparative scheduled break-window soak';Version=$ExpectedProductVersion;SHA256=$hash;ExpectedBehavior=$ExpectedResourceBehavior;Mode=if($TrayAppearanceCoverage){'Scheduled real timer; Original/Numerical/Circular tray coverage'}else{'Scheduled real timer'};TrayAppearanceTelemetry=$script:trayAppearanceTelemetry;RequestedCycles=$Cycles;CompletedCycles=$script:cycleRecords.Count;BreakWindowsCreated=($script:cycleRecords|Measure-Object BreakWindowsOpened -Sum).Sum;DurationSeconds=[math]::Round($script:started.Elapsed.TotalSeconds,1);Environment=[pscustomobject]@{OS=(Get-CimInstance Win32_OperatingSystem).Caption;OSVersion=[Environment]::OSVersion.VersionString;OSArchitecture=[Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString();ProcessArchitecture=[Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture.ToString();Interactive=[Environment]::UserInteractive;Runner=$env:RUNNER_ENVIRONMENT};IdleUserRange=$idleRange;UserObjects=$user;GdiObjects=$gdi;GdiObjectsSteadyState=$gdiSteady;GdiWarmupCycles=$gdiWarmupCycles;Handles=$handles;PrivateBytes=$private;WorkingSet=$working;ThreadCountSummary=(SummaryFromMetrics 'threads' 'ThreadCount');DiagnosticSamples=$diagnosticRows.Count;DiagnosticTelemetryComplete=($incompleteDiagnosticRows.Count-eq0);Screenshots=$script:screenshots.ToArray();MetricSamples=$script:metrics.Count;Events=$script:events.ToArray();Cycles=$script:cycleRecords.ToArray();Pass=(@($script:events|Where-Object{$_.Status -eq 'PASS'}).Count);Fail=(@($script:events|Where-Object{$_.Status -eq 'FAIL'}).Count);NotTested=(@($script:events|Where-Object{$_.Status -eq 'NOT TESTED'}).Count);CompletedUtc=[DateTime]::UtcNow.ToString('o')}
}catch{Add-Event 'Resource soak runner' 'FAIL' $_.Exception.ToString()}
finally{
$script:processStopped=$true
 if($script:process){try{$script:process.Refresh();if(-not $script:process.HasExited){$script:process.Kill();if(-not $script:process.WaitForExit(10000)){throw 'Owned application did not stop.'}}}catch{$script:processStopped=$false;Add-Event 'Owned process cleanup' 'FAIL' $_.Exception.Message}}
 if($script:ownedData -and $script:processStopped){try{$attempts=Remove-SoakProfile $script:dataPath;Add-Event 'Isolated app data cleanup' 'PASS' @{Attempts=$attempts}}catch{Add-Event 'Isolated app data cleanup' 'FAIL' $_.Exception.Message}}
 elseif($script:ownedData){Add-Event 'Isolated app data preserved because process termination was not confirmed' 'FAIL' $script:dataPath}
 if($script:cycleRecords.Count){$script:cycleRecords|Export-Csv -LiteralPath (Join-Path $EvidenceDirectory 'cycle-results.csv') -NoTypeInformation -Encoding utf8}
 if($script:metrics.Count){
  $script:metrics|Export-Csv -LiteralPath (Join-Path $EvidenceDirectory 'resource-time-series.csv') -NoTypeInformation -Encoding utf8
  $width=1200;$chartHeight=1260;$panelHeight=190;$left=115;$right=1160;$plotWidth=$right-$left
  $svg=[Text.StringBuilder]::new()
  [void]$svg.AppendLine('<svg xmlns="http://www.w3.org/2000/svg" width="1200" height="'+$chartHeight+'" viewBox="0 0 1200 '+$chartHeight+'">')
  [void]$svg.AppendLine('<rect width="1200" height="'+$chartHeight+'" fill="white"/>')
  [void]$svg.AppendLine('<text x="600" y="30" text-anchor="middle" font-family="Segoe UI,Arial" font-size="20" fill="#111">Eye Break Reminder '+$ExpectedProductVersion+' resource soak</text>')
  $panels=@(
   @{Name='USER objects';Property='UserObjects';Color='#1664a0';Scale=1.0},
   @{Name='GDI objects';Property='GdiObjects';Color='#16855b';Scale=1.0},
   @{Name='Process handles';Property='HandleCount';Color='#a05016';Scale=1.0},
   @{Name='Private bytes (MiB)';Property='PrivateBytes';Color='#7446a3';Scale=1048576.0},
   @{Name='Working set (MiB)';Property='WorkingSetBytes';Color='#296f84';Scale=1048576.0},
   @{Name='Threads';Property='ThreadCount';Color='#9a3b61';Scale=1.0}
  )
  for($panelIndex=0;$panelIndex-lt$panels.Count;$panelIndex++){
   $panel=$panels[$panelIndex];$top=55+$panelIndex*($panelHeight+10);$bottom=$top+$panelHeight
   $values=[double[]]@($script:metrics|ForEach-Object{[double]$_.$($panel.Property)/[double]$panel.Scale})
   $min=($values|Measure-Object -Minimum).Minimum;$max=($values|Measure-Object -Maximum).Maximum
   if($max-le$min){$max=$min+1}
   [void]$svg.AppendLine(('<text x="15" y="{0}" font-family="Segoe UI,Arial" font-size="14" fill="#222">{1}</text>'-f($top+18),$panel.Name))
   for($grid=0;$grid-le4;$grid++){
    $y=$top+20+($panelHeight-35)*$grid/4.0;$label=[math]::Round($max-($max-$min)*$grid/4.0,1)
    [void]$svg.AppendLine(('<line x1="{0}" y1="{1}" x2="{2}" y2="{1}" stroke="#dddddd"/><text x="108" y="{3}" text-anchor="end" font-family="Segoe UI,Arial" font-size="10" fill="#555">{4}</text>'-f$left,$y,$right,($y+4),$label))
   }
   $points=[Collections.Generic.List[string]]::new()
   for($point=0;$point-lt$values.Count;$point++){
    $x=$left+($plotWidth*$point/[math]::Max(1,$values.Count-1));$y=$top+20+($panelHeight-35)*(($max-$values[$point])/($max-$min))
    $points.Add(('{0:0.0},{1:0.0}'-f$x,$y))
   }
   [void]$svg.AppendLine(('<polyline fill="none" stroke="{0}" stroke-width="1.5" points="{1}"/>'-f$panel.Color,($points-join' ')))
   [void]$svg.AppendLine(('<text x="{0}" y="{1}" font-family="Segoe UI,Arial" font-size="10" fill="#555">sample 1</text><text x="{2}" y="{1}" text-anchor="end" font-family="Segoe UI,Arial" font-size="10" fill="#555">sample {3}</text>'-f$left,($bottom-3),$right,$values.Count))
  }
  [void]$svg.AppendLine('</svg>')
  [IO.File]::WriteAllText((Join-Path $EvidenceDirectory 'resource-trends.svg'),$svg.ToString(),[Text.UTF8Encoding]::new($false))
 }
 if($script:result){$script:result.Events=$script:events.ToArray();$script:result.Pass=(@($script:events|Where-Object{$_.Status -eq 'PASS'}).Count);$script:result.Fail=(@($script:events|Where-Object{$_.Status -eq 'FAIL'}).Count);$script:result.NotTested=(@($script:events|Where-Object{$_.Status -eq 'NOT TESTED'}).Count);$script:result|ConvertTo-Json -Depth 8|Set-Content -LiteralPath (Join-Path $EvidenceDirectory 'soak-summary.json') -Encoding utf8;$script:result|ConvertTo-Json -Depth 6}
 else{$failure=[pscustomobject]@{Version=$ExpectedProductVersion;Mode='Scheduled';CyclesRequested=$Cycles;CyclesCompleted=$script:cycleRecords.Count;Events=$script:events.ToArray();Fail=(@($script:events|Where-Object{$_.Status -eq 'FAIL'}).Count)};$failure|ConvertTo-Json -Depth 6|Set-Content -LiteralPath (Join-Path $EvidenceDirectory 'soak-summary.json') -Encoding utf8;$failure|ConvertTo-Json -Depth 6}
}
if(-not $script:result -or $script:result.Fail-gt 0){exit 1}
