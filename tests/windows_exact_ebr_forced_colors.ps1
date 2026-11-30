param([Parameter(Mandatory)][string]$ExecutablePath)
$ErrorActionPreference='Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or
    $env:RUNNER_OS -cne 'Windows' -or -not [Environment]::UserInteractive) {
    throw 'Use an interactive, disposable GitHub-hosted Windows runner.'
}
$exe=(Resolve-Path -LiteralPath $ExecutablePath).Path
$hash=(Get-FileHash -LiteralPath $exe).Hash.ToLowerInvariant()
if($hash -cne 'e3ffff7d622176b09a009dfcdc25b51cd3c11338b1429604a2d100cfc2df8318'){throw 'Wrong production executable.'}
$profile=Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'EyeBreakReminder'
if(Test-Path -LiteralPath $profile){throw 'Existing test profile.'}
$evidence=Join-Path $env:RUNNER_TEMP 'ebr-forced-colors'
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
        return [uint32]($c.R -bor ($c.G -shl 8) -bor ($c.B -shl 16))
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
    $before=Capture '01-before'
    [EbrContrast]::Apply($original -bor 1)
    $null=Wait-For { [EbrContrast]::GetFlags() -band 1 } 'Windows SPI_GETHIGHCONTRAST enabled'
    $expected=[EbrContrast]::GetSysColor(5)
    $during=Wait-For {
        $sample=Capture '02-windows-forced-colors'
        if($sample -eq $expected -and $sample -ne $before){[pscustomobject]@{Color=$sample}}
    } 'live application use of the Windows system window color'
    [EbrContrast]::Apply($original)
    $null=Wait-For { ([EbrContrast]::GetFlags() -band 1) -eq 0 } 'Windows contrast restored'
    $null=Wait-For {(Capture '03-normal-colors-restored') -eq $before} 'live application theme restored'
    $settingsText=Get-Content -LiteralPath $settings
    if('workAccentColor=7952087' -cnotin $settingsText){throw 'Custom accent preference changed.'}
    [ordered]@{Status='PASS';SHA256=$hash;ActualDpi=[EbrReminderFixture]::GetDpiForWindow($main);
        NormalColor=$before;ForcedWindowsColor=$during.Color;OriginalWindowsFlags=$original;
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
