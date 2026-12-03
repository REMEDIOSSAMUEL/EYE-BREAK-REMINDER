param(
    [Parameter(Mandatory)][string]$Application,
    [Parameter(Mandatory)][string]$ReleaseResponse,
    [Parameter(Mandatory)][string]$SignedAssets,
    [switch]$ObserveBaseline,
    [switch]$Automatic
)
$ErrorActionPreference = 'Stop'
if ($Automatic -and $ObserveBaseline) { throw 'Use a manual check to reproduce the baseline defect.' }

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public static class UpdaterWindows {
    public delegate bool Callback(IntPtr window, IntPtr data);
    [DllImport("user32.dll")] public static extern bool EnumWindows(Callback callback, IntPtr data);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr window, Callback callback, IntPtr data);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr window, out int pid);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr window, uint command);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr window);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr window);
    [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr window);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr window, int id);
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr window, uint message, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, ExactSpelling=true)] public static extern int GetClassNameW(IntPtr window, StringBuilder name, int size);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, ExactSpelling=true)] public static extern IntPtr SendMessageTimeoutW(IntPtr window, uint message, IntPtr w, StringBuilder text, uint flags, uint timeout, out IntPtr result);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect rect);
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left, Top, Right, Bottom; }

    public static IntPtr[] Windows(int pid) {
        var windows = new List<IntPtr>();
        EnumWindows((window, data) => { int owner; GetWindowThreadProcessId(window, out owner); if (owner == pid) windows.Add(window); return true; }, IntPtr.Zero);
        return windows.ToArray();
    }
    public static IntPtr Child(IntPtr window, int id) {
        IntPtr found = IntPtr.Zero;
        EnumChildWindows(window, (child, data) => { if (GetDlgCtrlID(child) != id) return true; found = child; return false; }, IntPtr.Zero);
        return found;
    }
    public static string Read(IntPtr window) {
        var text = new StringBuilder(2048);
        IntPtr result;
        if (window != IntPtr.Zero) SendMessageTimeoutW(window, 0xD, (IntPtr)text.Capacity, text, 2, 300, out result);
        return text.ToString();
    }
    public static string ClassName(IntPtr window) {
        var name = new StringBuilder(128); GetClassNameW(window, name, name.Capacity); return name.ToString();
    }
}
'@

function Wait-For([scriptblock]$Condition, [string]$Description) {
    $deadline = [DateTime]::UtcNow.AddSeconds(15)
    do {
        $result = & $Condition
        if ($result) { return $result }
        Start-Sleep -Milliseconds 50
    } while ([DateTime]::UtcNow -lt $deadline)
    throw "Timed out waiting for $Description"
}

function Send-Command([IntPtr]$Window, [int]$Id) {
    if (-not [UpdaterWindows]::PostMessageW($Window, 0x111, [IntPtr]$Id, [IntPtr]::Zero)) {
        throw "Could not post command $Id to the test window"
    }
}

function Find-Modal([string]$Heading) {
    foreach ($window in [UpdaterWindows]::Windows($app.Id)) {
        if ([UpdaterWindows]::ClassName($window) -eq '#32770' -and
            [UpdaterWindows]::Read([UpdaterWindows]::GetDlgItem($window, 12320)) -eq $Heading) {
            $window
        }
    }
}

$binary = Get-Item -LiteralPath $Application
$embedded = [Text.Encoding]::Unicode.GetString([IO.File]::ReadAllBytes($binary.FullName))
if (-not $embedded.Contains('test-update-response.txt') -or
    -not $embedded.Contains('EBR_GUI_TEST_DATA_DIRECTORY') -or
    -not $embedded.Contains('EyeBreakReminder.GuiAcceptance.Native.1')) {
    throw 'Build the application with EYEBREAK_TEST_BUILD and EYEBREAK_WEBVIEW2 before running this test.'
}
$testRoot = Join-Path ([IO.Path]::GetTempPath()) ('EBR-updater-ui-' + [guid]::NewGuid().ToString('N'))
$profile = Join-Path $testRoot 'test-data'
New-Item -ItemType Directory -Path $profile | Out-Null
$testExe = Join-Path $testRoot 'EyeBreakReminder.exe'
Copy-Item -LiteralPath $binary.FullName -Destination $testExe
foreach ($name in @('EyeBreakReminder-UpdateManifest.json', 'EyeBreakReminder-UpdateManifest.sig', 'test-update-public-key.bin')) {
    $asset = Join-Path $SignedAssets $name
    if (Test-Path -LiteralPath $asset) { Copy-Item -LiteralPath $asset -Destination $testRoot }
}
$releaseJson = Get-Content -LiteralPath $ReleaseResponse -Raw
[IO.File]::WriteAllText((Join-Path $testRoot 'test-update-response.txt'), "status=200`ndelay_ms=1500`n`n$releaseJson")
$automaticSetting = [int]$Automatic.IsPresent
[IO.File]::WriteAllLines((Join-Path $profile 'settings.ini'), @('autoStart=0', "autoCheckUpdates=$automaticSetting", "autoDownloadUpdates=$automaticSetting", 'tray=0', 'alarm=0', 'notifications=0', 'startup=0', 'schedule=0', 'breakSeconds=60'))

$start = [Diagnostics.ProcessStartInfo]::new($testExe)
$start.WorkingDirectory = $testRoot
$start.UseShellExecute = $false
$start.Environment['EBR_GUI_TEST_DATA_DIRECTORY'] = $profile
$start.Environment['EBR_GUI_TEST_UPDATE_ASSET_PATH'] = (Join-Path $SignedAssets 'EyeBreakReminder.exe')
$start.Environment['EBR_GUI_TEST_UPDATE_DELAY_MS'] = '175'
$app = [Diagnostics.Process]::Start($start)
try {
    $main = Wait-For { [UpdaterWindows]::Windows($app.Id) | Where-Object { [UpdaterWindows]::ClassName($_) -eq 'EyeBreakReminder.Native' } } 'isolated main window'
    Send-Command $main 13
    $button = Wait-For { $child = [UpdaterWindows]::Child($main, 160); if ($child -ne [IntPtr]::Zero) { $child } } 'Check for Updates button'
    if (-not $Automatic) { Send-Command $main 160 }
    Wait-For { ([UpdaterWindows]::Read($button)).StartsWith('Checking') -and -not [UpdaterWindows]::IsWindowEnabled($button) } 'immediate checking feedback and disabled button' | Out-Null
    1..5 | ForEach-Object { Send-Command $main 160 }
    if (-not $Automatic) {
        $offer = Wait-For { Find-Modal 'Eye Break Reminder Update Available' } 'authenticated update offer'
        Send-Command $offer 12001
    }
    $progress = Wait-For { Find-Modal 'Downloading Eye Break Reminder' } 'download dialog'
    Wait-For { [UpdaterWindows]::IsWindowVisible($progress) } 'visible download dialog' | Out-Null
    $rect = [UpdaterWindows+Rect]::new()
    [UpdaterWindows]::GetWindowRect($progress, [ref]$rect) | Out-Null
    $observation = [ordered]@{
        AppVersion = $binary.VersionInfo.ProductVersion
        AutomaticDownload = $Automatic.IsPresent
        Dialog = [long]$progress
        Owner = [long][UpdaterWindows]::GetWindow($progress, 4)
        Main = [long]$main
        Foreground = [long][UpdaterWindows]::GetForegroundWindow()
        MainVisible = [UpdaterWindows]::IsWindowVisible($main)
        ProgressVisible = [UpdaterWindows]::IsWindowVisible($progress)
        ProgressBounds = @($rect.Left, $rect.Top, $rect.Right, $rect.Bottom)
        UpdateWindowsInZOrder = @([UpdaterWindows]::Windows($app.Id) | Where-Object { $_ -eq $main -or $_ -eq $progress } | ForEach-Object { [long]$_ })
        CheckButtonEnabledDuringDownload = [UpdaterWindows]::IsWindowEnabled($button)
        StatusDuringDownload = [UpdaterWindows]::Read([UpdaterWindows]::Child($main, 162))
    }
    1..4 | ForEach-Object { Send-Command $main 160 }
    Start-Sleep -Milliseconds 2400
    $duplicate = @(Find-Modal 'Eye Break Reminder Update Available')
    $observation['SecondOfferDuringDownload'] = $duplicate.Count -gt 0
    $observation['MainStatusAfterRepeatedCheck'] = [UpdaterWindows]::Read([UpdaterWindows]::Child($main, 162))
    if ($ObserveBaseline) {
        if (-not $observation.CheckButtonEnabledDuringDownload -or -not $observation.SecondOfferDuringDownload) {
            throw 'The baseline did not reproduce update re-entry'
        }
        $observation['DuplicateAboveProgress'] = @([UpdaterWindows]::Windows($app.Id) | Where-Object { $_ -eq $progress -or $_ -in $duplicate })[0] -in $duplicate
        foreach ($window in $duplicate) { Send-Command $window 12002 }
    } else {
        if ($observation.Owner -ne $observation.Main -or $observation.UpdateWindowsInZOrder[0] -ne $observation.Dialog -or
            $observation.CheckButtonEnabledDuringDownload -or $observation.SecondOfferDuringDownload -or
            $observation.MainStatusAfterRepeatedCheck -notmatch 'Downloading the verified update.*\d+%') {
            throw 'Download did not remain a single visible transaction with progress in About'
        }
        $bar = [UpdaterWindows]::GetDlgItem($progress, 12328)
        if (-not [UpdaterWindows]::IsWindowVisible($bar)) { throw 'The native progress bar is not visible' }
        [UpdaterWindows]::PostMessageW($main, 0x8004, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
        Send-Command $main 22
        $reminder = Wait-For { [UpdaterWindows]::Windows($app.Id) | Where-Object { [UpdaterWindows]::ClassName($_) -eq 'EyeBreakReminder.Break' } } 'eye-break reminder'
        Wait-For {
            -not [UpdaterWindows]::IsWindowVisible($progress) -and
            [UpdaterWindows]::Read([UpdaterWindows]::Child($main, 162)) -match 'will return when your eye break ends'
        } 'a hidden progress dialog with an explanation during the break' | Out-Null
        if (-not [UpdaterWindows]::IsWindowVisible($main)) { throw 'A queued tray-hide message hid the main window during the update' }
        Send-Command $reminder 24
        Wait-For { [UpdaterWindows]::IsWindowVisible($progress) } 'the same download dialog restored after the break' | Out-Null
        $observation['SameDialogRestoredAfterBreak'] = $true
    }
    $ready = Wait-For { Find-Modal 'Ready to install.' } 'verified download with explicit install confirmation'
    $observation['InstallEnabledAfterVerification'] = [UpdaterWindows]::IsWindowEnabled([UpdaterWindows]::GetDlgItem($ready, 12001))
    if (-not $observation.InstallEnabledAfterVerification) { throw 'Verified download did not enable Install Update' }
    if (-not $ObserveBaseline) {
        $body = [UpdaterWindows]::Read([UpdaterWindows]::GetDlgItem($ready, 12321))
        if ($body -notmatch 'SHA-256 digest matches GitHub' -or $body -notmatch '\(100%\)') {
            throw 'The dialog does not display the verified 100% result'
        }
    }
    if ($Automatic) {
        Send-Command $ready 12001
        $offer = Wait-For { Find-Modal 'Eye Break Reminder Update Available' } 'separate installation options after automatic download'
        $preserve = [UpdaterWindows]::Read([UpdaterWindows]::GetDlgItem($offer, 12101))
        if ($preserve -notmatch 'Preserve my settings') { throw 'Preserve Settings is missing from the installation options' }
        Send-Command $offer 12002
        $observation['SeparateAutomaticInstallConsent'] = $true
    } else {
        Send-Command $ready 12202
    }
    Wait-For { @(Get-ChildItem -LiteralPath (Join-Path $profile 'updates') -Force).Count -eq 0 } 'staging cleanup after cancellation' | Out-Null
    Wait-For { [UpdaterWindows]::IsWindowEnabled($button) } 'Check for Updates re-enabled after cancellation' | Out-Null
    $observation['StagingEmptyAfterCancel'] = $true
    if (-not $ObserveBaseline) {
        Send-Command $main 160
        $offer = Wait-For { Find-Modal 'Eye Break Reminder Update Available' } 'a new offer after the first download was cancelled'
        Send-Command $offer 12002
        Wait-For { [UpdaterWindows]::IsWindowEnabled($button) } 'Check for Updates re-enabled after Remind Me Later' | Out-Null
        Send-Command $main 160
        $offer = Wait-For { Find-Modal 'Eye Break Reminder Update Available' } 'an explicit check after Remind Me Later'
        Send-Command $offer 2
        $observation['ManualRetryAfterRemindMeLater'] = $true
    }
    [pscustomobject]$observation | ConvertTo-Json
} finally {
    if (-not $app.HasExited) {
        # The process was launched from this isolated copy and is never an installed instance.
        $app.Kill()
        $app.WaitForExit()
    }
    $app.Dispose()
    Write-Host "Isolated diagnostic files retained in $testRoot"
}
