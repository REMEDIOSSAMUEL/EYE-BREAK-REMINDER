param(
    [Parameter(Mandatory)][string]$ExecutablePath,
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-f]{64}$')][string]$ExpectedHash,
    [Parameter(Mandatory)][string]$EvidenceDirectory
)
$ErrorActionPreference='Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or
    $env:RUNNER_OS -cne 'Windows' -or -not [Environment]::UserInteractive) {
    throw 'Use an interactive, disposable GitHub-hosted Windows runner.'
}
$exe=(Resolve-Path -LiteralPath $ExecutablePath).Path
$hash=(Get-FileHash -LiteralPath $exe).Hash.ToLowerInvariant()
if($hash -cne $ExpectedHash){throw 'Wrong production executable.'}
$profile=Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'EyeBreakReminder'
if(Test-Path -LiteralPath $profile){throw 'Existing test profile.'}
$evidence=$EvidenceDirectory
$null=New-Item -ItemType Directory -Path $evidence
Add-Type -Path (Join-Path $PSScriptRoot 'windows_intelligent_reminders_fixture.cs')
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;

public static class EbrContrast {
    [StructLayout(LayoutKind.Sequential)]
    private struct State {
        public uint Size;
        public uint Flags;
        public IntPtr Scheme;
    }
    [DllImport("user32.dll", EntryPoint="SystemParametersInfoW", SetLastError=true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool Parameters(uint action, uint size, ref State state, uint update);
    [DllImport("user32.dll")]
    public static extern uint GetSysColor(int id);

    public static uint GetFlags() {
        var state = new State {Size=(uint)Marshal.SizeOf<State>()};
        if (!Parameters(0x0042, state.Size, ref state, 0))
            throw new System.ComponentModel.Win32Exception();
        return state.Flags;
    }
    public static void Apply(uint flags) {
        var state = new State {Size=(uint)Marshal.SizeOf<State>(), Flags=flags};
        if (!Parameters(0x0043, state.Size, ref state, 2))
            throw new System.ComponentModel.Win32Exception();
    }
}
"@
function Wait-For([scriptblock]$Probe,[string]$State) {
    $time=[Diagnostics.Stopwatch]::StartNew()
    do {
        $result=& $Probe
        if($result){return $result}
        Start-Sleep -Milliseconds 100
    } while($time.Elapsed.TotalSeconds -lt 20)
    throw "Timed out waiting for $State."
}
function Capture([string]$Name) {
    $null=[EbrReminderFixture]::Activate($main)
    $rect=[EbrReminderFixture+Rect]::new()
    if(-not [EbrReminderFixture]::GetWindowRect($main,[ref]$rect)){throw 'Window bounds unavailable.'}
    $image=[Drawing.Bitmap]::new($rect.Right-$rect.Left,$rect.Bottom-$rect.Top)
    $graphics=[Drawing.Graphics]::FromImage($image)
    try{
        $dc=$graphics.GetHdc()
        try{if(-not [EbrReminderFixture]::PrintWindow($main,$dc,2)){throw 'Window capture failed.'}}
        finally{$graphics.ReleaseHdc($dc)}
        $image.Save((Join-Path $evidence "$Name.png"),[Drawing.Imaging.ImageFormat]::Png)
        $c=$image.GetPixel($image.Width-35,$image.Height-55)
        $background=[uint32]$c.R -bor ([uint32]$c.G -shl 8) -bor ([uint32]$c.B -shl 16)
        $label=[EbrReminderFixture+Rect]::new()
        if(-not [EbrReminderFixture]::GetWindowRect($countdown,[ref]$label)){throw 'Countdown bounds unavailable.'}
        $x0=$label.Left-$rect.Left
        $x1=$label.Right-$rect.Left
        $y0=$label.Top-$rect.Top
        $y1=$label.Bottom-$rect.Top
        $base=$image.GetPixel($x0+1,$y0+1)
        $height=0
        for($y=$y0;$y -lt $y1;$y++){
            for($x=$x0;$x -lt $x1;$x++){
                $ink=$image.GetPixel($x,$y)
                if(([Math]::Abs([int]$ink.R-[int]$base.R)+[Math]::Abs([int]$ink.G-[int]$base.G)+
                    [Math]::Abs([int]$ink.B-[int]$base.B)) -gt 192){$height++;break}
            }
        }
        [pscustomobject]@{Background=$background;CountdownInkRows=$height}
    }finally{$graphics.Dispose();$image.Dispose()}
}
$original=[EbrContrast]::GetFlags()
if($original -band 1){throw 'Runner unexpectedly started in Windows Forced Colors.'}
$null=New-Item -ItemType Directory -Path $profile
$settings=Join-Path $profile 'settings.ini'
[IO.File]::WriteAllLines($settings,@('theme=1','customWorkAccent=1','workAccentColor=7952087',
    'alarm=0','notifications=0','autoStart=1','startup=0','tray=0','restore=0','autoCheckUpdates=0',
    'width=960','height=704'))
$app=Start-Process -FilePath $exe -PassThru
try{
    $main=Wait-For {
        [EbrReminderFixture]::Windows($app.Id,'EyeBreakReminder.Native') | Where-Object {
            [EbrReminderFixture]::IsWindowVisible($_)
        } | Select-Object -First 1
    } 'the exact application window'
    $countdown=Wait-For {
        [EbrReminderFixture]::Children($main) | Where-Object {
            [EbrReminderFixture]::GetDlgCtrlID($_) -eq 40 -and [EbrReminderFixture]::IsWindowVisible($_)
        } | Select-Object -First 1
    } 'the Overview countdown'
    $before=Capture '01-before'
    if($before.CountdownInkRows -lt 24){throw 'The initial countdown does not use the large timer typography.'}
    [EbrContrast]::Apply($original -bor 1)
    $null=Wait-For { [EbrContrast]::GetFlags() -band 1 } 'Windows SPI_GETHIGHCONTRAST enabled'
    $during=Wait-For {
        $sample=Capture '02-windows-forced-colors'
        if($sample.Background -ne $before.Background){$sample}
    } 'live application contrast appearance after the Windows notification'
    if($during.CountdownInkRows -lt [Math]::Floor(0.85*$before.CountdownInkRows)){
        throw "Forced Colors reduced the countdown from $($before.CountdownInkRows) to $($during.CountdownInkRows) ink rows."
    }
    $systemWindowColor=[EbrContrast]::GetSysColor(5)
    Write-Host "Hosted theme pixels: before=$($before.Background), during=$($during.Background), GetSysColor=$systemWindowColor."
    [EbrContrast]::Apply($original)
    $null=Wait-For { ([EbrContrast]::GetFlags() -band 1) -eq 0 } 'Windows contrast restored'
    $restored=Wait-For {
        $sample=Capture '03-normal-colors-restored'
        if($sample.Background -eq $before.Background){$sample}
    } 'live application theme restored'
    if($restored.CountdownInkRows -lt [Math]::Floor(0.85*$before.CountdownInkRows)){
        throw 'Restoring the Windows theme shrank the countdown.'
    }
    $settingsText=Get-Content -LiteralPath $settings
    if('workAccentColor=7952087' -cnotin $settingsText){throw 'Custom accent preference changed.'}
    [ordered]@{Status='PASS';SHA256=$hash;ActualDpi=[EbrReminderFixture]::GetDpiForWindow($main);
        NormalColor=$before.Background;ForcedAppColor=$during.Background;OriginalWindowsFlags=$original;
        CountdownInkRowsBefore=$before.CountdownInkRows;CountdownInkRowsForced=$during.CountdownInkRows;
        CountdownInkRowsRestored=$restored.CountdownInkRows;RunnerSystemWindowColor=$systemWindowColor;
        FinalWindowsFlags=[EbrContrast]::GetFlags()} | ConvertTo-Json |
        Set-Content -LiteralPath (Join-Path $evidence 'verification.json') -Encoding utf8
} finally {
    if([EbrContrast]::GetFlags() -ne $original){[EbrContrast]::Apply($original)}
    if(-not $app.HasExited){
        if($main){
            $exit=[EbrReminderFixture]::RegisterWindowMessageW('EyeBreakReminder.Exit.Native.1')
            $null=[EbrReminderFixture]::PostMessageW($main,$exit,[IntPtr]::Zero,[IntPtr]::Zero)
        }
        if(-not $app.WaitForExit(7000)){$app.Kill()}
    }
}
