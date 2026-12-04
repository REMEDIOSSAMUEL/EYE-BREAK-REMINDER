param(
  [Parameter(Mandatory)][string]$ExecutablePath,
  [Parameter(Mandatory)][string]$EvidenceDirectory,
  [switch]$PublishedBaseline,
  [switch]$PublishedV200,
  [switch]$PublishedV201,
  [switch]$OverviewFocusProbe
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or
    $env:RUNNER_OS -cne 'Windows' -or -not [Environment]::UserInteractive) {
  throw 'Use an interactive disposable GitHub-hosted Windows runner.'
}
$evidence = [IO.Path]::GetFullPath($EvidenceDirectory)
$runnerRoot = [IO.Path]::GetFullPath($env:RUNNER_TEMP).TrimEnd('\') + '\'
if (-not $evidence.StartsWith($runnerRoot, [StringComparison]::OrdinalIgnoreCase)) { throw 'Evidence must be under RUNNER_TEMP.' }
$exe = (Resolve-Path -LiteralPath $ExecutablePath).Path
$version = (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion
$hash = (Get-FileHash -LiteralPath $exe).Hash.ToLowerInvariant()
if ($PublishedV201) {
  if ($version -cne '2.0.1' -or $hash -cne '934b1016bf3f949b51981ddcd540bd24b810fa0c9107bfa8899c4864972ffb6e' -or
      (Get-Item -LiteralPath $exe).Length -ne 2832896) {
    throw 'Published v2.0.1 baseline executable identity does not match.'
  }
} elseif ($PublishedV200) {
  if ($version -cne '2.0.0' -or $hash -cne '620771b028a432ca6987722ab8d5cc6530ecdc9a21d57c38e39729b7315016ae') {
    throw 'Published v2.0.0 baseline executable identity does not match.'
  }
} elseif ($PublishedBaseline) {
  if ($version -cne '1.6.0' -or $hash -cne 'dc8c5f305366857225e727616f515d2ec133b9250b2c12a9bbf030dfdb1dba66') {
    throw 'Published baseline executable identity does not match.'
  }
} elseif ($version -cne (Get-Content (Join-Path $PSScriptRoot '../VERSION') -Raw).Trim()) {
  throw "Unexpected executable version $version."
}
$profile = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'EyeBreakReminder'
if ((Test-Path -LiteralPath $profile) -or (Get-Process -Name EyeBreakReminder -ErrorAction SilentlyContinue)) {
  throw 'Existing application data or process detected.'
}
$null = New-Item -ItemType Directory -Path $evidence
$null = New-Item -ItemType Directory -Path $profile
Add-Type -Path (Join-Path $PSScriptRoot 'windows_intelligent_reminders_fixture.cs')
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
$desktop = [Windows.Forms.Screen]::PrimaryScreen.Bounds
$ffmpeg = Get-Command ffmpeg -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class EbrMotion {
  [StructLayout(LayoutKind.Sequential)] public struct ScrollBar {
    public uint Size;
    public int Left, Top, Right, Bottom, Line, ThumbTop, ThumbBottom, Reserved;
    public uint State0, State1, State2, State3, State4, State5;
  }
  [DllImport("user32.dll")] public static extern bool GetScrollBarInfo(IntPtr window, int objectId, ref ScrollBar info);
  [StructLayout(LayoutKind.Sequential)] public struct ScrollRange {
    public uint Size, Mask;
    public int Min, Max;
    public uint Page;
    public int Position, TrackPosition;
  }
  [StructLayout(LayoutKind.Sequential)] public struct Point {
    public int X, Y;
    public Point(int x, int y) { X = x; Y = y; }
  }
  [StructLayout(LayoutKind.Sequential)] public struct GuiThreadInfo {
    public uint Size, Flags;
    public IntPtr Active, Focus, Capture, MenuOwner, MoveSize, Caret;
    public int CaretLeft, CaretTop, CaretRight, CaretBottom;
  }
  [StructLayout(LayoutKind.Sequential)] private struct MouseInput {
    public int X, Y;
    public uint Data, Flags, Time;
    public UIntPtr Extra;
  }
  [StructLayout(LayoutKind.Sequential)] private struct Input {
    public uint Type;
    public MouseInput Mouse;
  }
  [DllImport("user32.dll")] public static extern bool GetScrollInfo(IntPtr window, int bar, ref ScrollRange range);
  [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(Point point);
  [DllImport("user32.dll")] public static extern bool GetCursorPos(out Point point);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr window, IntPtr process);
  [DllImport("user32.dll")] public static extern bool GetGUIThreadInfo(uint thread, ref GuiThreadInfo info);
  [DllImport("user32.dll")] private static extern int GetSystemMetrics(int index);
  [DllImport("user32.dll", SetLastError=true)] private static extern uint SendInput(uint count, Input[] inputs, int size);
  public static bool InjectMouse(int x, int y, uint flags) {
    var input = new Input();
    if ((flags & 1) != 0) {
      input.Mouse.X = (int)((x - GetSystemMetrics(76) + .5) * 65536 / GetSystemMetrics(78));
      input.Mouse.Y = (int)((y - GetSystemMetrics(77) + .5) * 65536 / GetSystemMetrics(79));
      flags |= 0xE000; // ABSOLUTE | VIRTUALDESK | MOVE_NOCOALESCE
    }
    input.Mouse.Flags = flags;
    return SendInput(1, new[] { input }, Marshal.SizeOf(typeof(Input))) == 1;
  }
  [DllImport("user32.dll", EntryPoint="SystemParametersInfoW")]
  public static extern bool ReadPreference(uint action, uint parameter, out int value, uint flags);
  [DllImport("user32.dll", EntryPoint="SystemParametersInfoW")]
  private static extern bool WritePreference(uint action, uint parameter, IntPtr value, uint flags);
  public static bool SetClientAnimation(bool enabled) {
    return WritePreference(0x1043,0,enabled ? new IntPtr(1) : IntPtr.Zero,2);
  }
  public static bool SetDragFullWindows(bool enabled) {
    return WritePreference(0x0025,enabled ? 1u : 0u,IntPtr.Zero,2);
  }
  [DllImport("user32.dll")] public static extern int GetScrollPos(IntPtr window, int bar);
  [StructLayout(LayoutKind.Sequential)] public struct ClientBounds { public int Left, Top, Right, Bottom; }
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr window, ref ClientBounds bounds);
}
"@
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class EbrFontRenderingInfo {
  [DllImport("user32.dll", EntryPoint="SystemParametersInfoW", SetLastError=true)]
  public static extern bool ReadSetting(uint action, uint parameter, out uint value, uint flags);
}
"@
$fontSmoothingEnabled = [uint32]0
$fontSmoothingType = [uint32]0
$fontSmoothingKnown = [EbrFontRenderingInfo]::ReadSetting(0x004A,0,[ref]$fontSmoothingEnabled,0)
$fontSmoothingTypeKnown = [EbrFontRenderingInfo]::ReadSetting(0x200A,0,[ref]$fontSmoothingType,0)
$exitId = [EbrReminderFixture]::RegisterWindowMessageW('EyeBreakReminder.Exit.Native.1')
$showId = [EbrReminderFixture]::RegisterWindowMessageW('EyeBreakReminder.Activate.Native.1')
$samples = [Collections.Generic.List[object]]::new()
$launches = [Collections.Generic.List[object]]::new()
$main = [IntPtr]::Zero
$app = $null

function Wait-For([scriptblock]$Condition, [string]$Name) {
  $timer = [Diagnostics.Stopwatch]::StartNew()
  do {
    if (& $Condition) { return }
    Start-Sleep -Milliseconds 20
  } until ($timer.Elapsed.TotalSeconds -gt 12)
  throw "Timed out: $Name"
}

function Find-Window([string]$Class) {
  $found = @([EbrReminderFixture]::Windows($script:app.Id,$Class) |
    Where-Object { [EbrReminderFixture]::IsWindowVisible($_) })
  if ($found.Count) { return $found[0] }
  return [IntPtr]::Zero
}

function Control([int]$Id, [IntPtr]$Root=$script:main) {
  foreach ($candidate in [EbrReminderFixture]::Children($Root)) {
    if ([EbrReminderFixture]::GetDlgCtrlID($candidate) -eq $Id -and [EbrReminderFixture]::IsWindowVisible($candidate)) {
      return $candidate
    }
  }
  throw "Visible control $Id missing."
}

function Find-AccessibleCombo([IntPtr]$Root,[string]$Name) {
  $roots = [Collections.Generic.List[object]]::new()
  $roots.Add([pscustomobject]@{Handle=$Root;Label='main'})
  $settingsPane = [EbrReminderFixture]::Children($Root) | Where-Object {
    [EbrReminderFixture]::Class($_) -ceq 'EyeBreakReminder.Settings'
  } | Select-Object -First 1
  if ($settingsPane) { $roots.Add([pscustomobject]@{Handle=[IntPtr]$settingsPane;Label='settings-pane'}) }
  foreach ($child in [EbrReminderFixture]::Children($Root)) {
    $class = [EbrReminderFixture]::Class($child)
    if ($class -match '^(Chrome_WidgetWin|Chrome_RenderWidgetHost|WebView2)') {
      $roots.Add([pscustomobject]@{Handle=[IntPtr]$child;Label=$class})
    }
  }
  $diagnostics = [Collections.Generic.List[string]]::new()
  foreach ($candidateRoot in $roots) {
    try {
      $window = [System.Windows.Automation.AutomationElement]::FromHandle($candidateRoot.Handle)
      $elements = $window.FindAll([System.Windows.Automation.TreeScope]::Descendants,
        [System.Windows.Automation.Condition]::TrueCondition)
      foreach ($element in $elements) {
        try { $current = $element.Current } catch { continue }
        $type = $current.ControlType.ProgrammaticName
        $candidateName = [string]$current.Name
        if ($type -match 'ComboBox|List' -or $candidateName -match 'tray|appearance|original|numerical|circular' -or $current.AutomationId -ceq 'field-143') {
          $diagnostics.Add("$($candidateRoot.Label): type=$type name='$candidateName' id='$($current.AutomationId)' focusable=$($current.IsKeyboardFocusable)")
        }
        if ($current.ControlType -eq [System.Windows.Automation.ControlType]::ComboBox -and
            $candidateName.IndexOf($Name,[StringComparison]::OrdinalIgnoreCase) -ge 0) { return $element }
      }
    } catch { $diagnostics.Add("$($candidateRoot.Label): $($_.Exception.Message)") }
  }
  $details = if ($diagnostics.Count) { $diagnostics -join ' | ' } else { 'No named or combo/list controls were returned.' }
  throw "UI Automation did not expose the '$Name' combo box. Scanned $($roots.Count) roots. $details"
}

function Find-BackingCombo([IntPtr]$Root,[int]$Id) {
  foreach ($candidate in [EbrReminderFixture]::Children($Root)) {
    if ([EbrReminderFixture]::GetDlgCtrlID($candidate) -eq $Id -and
        [EbrReminderFixture]::Class($candidate) -ceq 'ComboBox') { return [IntPtr]$candidate }
  }
  throw "Native combo model $Id is missing."
}

function Get-AccessibleComboSelection($Element) {
  $value = $null
  if (-not $Element.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern,[ref]$value)) {
    throw "The accessible combo '$($Element.Current.Name)' has no value pattern."
  }
  return [string]$value.Current.Value
}

function Click-VisibleTrayAppearance([IntPtr]$NativeCombo) {
  $rect = [EbrReminderFixture+Rect]::new()
  if (-not [EbrReminderFixture]::GetWindowRect($NativeCombo,[ref]$rect)) { throw 'Tray appearance selector bounds are unavailable.' }
  $width = $rect.Right-$rect.Left; $height = $rect.Bottom-$rect.Top
  if ($width -lt 40 -or $height -lt 18) { throw "Tray appearance selector has invalid bounds ($width x $height)." }
  $x = $rect.Left + [int]($width/2); $y = $rect.Top + [int]($height/2)
  if (-not [EbrMotion]::InjectMouse($x,$y,1)) { throw 'Could not move the pointer to the visible tray appearance selector.' }
  Start-Sleep -Milliseconds 40
  if (-not [EbrMotion]::InjectMouse($x,$y,2)) { throw 'Could not press the visible tray appearance selector.' }
  Start-Sleep -Milliseconds 40
  if (-not [EbrMotion]::InjectMouse($x,$y,4)) { throw 'Could not release the visible tray appearance selector.' }
  Wait-For { (Find-AccessibleCombo $script:main 'System tray appearance').Current.HasKeyboardFocus } 'visible tray appearance selector focus'
}

function Click([int]$Id,[IntPtr]$Root=$script:main) {
  $null = [EbrReminderFixture]::Send((Control $Id $Root),0x00F5,[IntPtr]::Zero,[IntPtr]::Zero)
}

function Select-Theme([int]$Theme) {
  $combo = Control 106
  $null = [EbrReminderFixture]::Send($combo,0x014E,[IntPtr]$Theme,[IntPtr]::Zero)
  $null = [EbrReminderFixture]::Send([EbrReminderFixture]::GetParent($combo),0x0111,[IntPtr](0x10000+106),$combo)
  $configured = Get-Content -LiteralPath (Join-Path $profile 'settings.ini')
  if ("theme=$Theme" -cnotin $configured) { throw "Theme $Theme was not applied and persisted." }
}

function Capture([string]$Name,[IntPtr]$Root=$script:main) {
  $null = [EbrReminderFixture]::Activate($Root)
  Wait-For { [EbrReminderFixture]::GetForegroundWindow() -eq $Root } "foreground window for $Name"
  Start-Sleep -Milliseconds 110
  $rect = [EbrReminderFixture+Rect]::new()
  if (-not [EbrReminderFixture]::GetWindowRect($Root,[ref]$rect)) { throw "Bounds unavailable: $Name" }
  $image = [Drawing.Bitmap]::new($rect.Right-$rect.Left,$rect.Bottom-$rect.Top)
  $graphics = [Drawing.Graphics]::FromImage($image)
  try {
    $dc = $graphics.GetHdc()
    try { if (-not [EbrReminderFixture]::PrintWindow($Root,$dc,2)) { throw "Rendering failed: $Name" } }
    finally { $graphics.ReleaseHdc($dc) }
    $colors = [Collections.Generic.HashSet[int]]::new()
    for ($y=10; $y -lt $image.Height; $y+=14) {
      for ($x=10; $x -lt $image.Width; $x+=14) { $null = $colors.Add($image.GetPixel($x,$y).ToArgb()) }
    }
    if ($colors.Count -lt 7) { throw "Rendered window appears blank: $Name" }
    $image.Save((Join-Path $evidence "$Name.png"),[Drawing.Imaging.ImageFormat]::Png)
  } finally { $graphics.Dispose(); $image.Dispose() }
}

function Capture-ScreenWindow([string]$Name,[IntPtr]$Root) {
  Wait-For { [EbrReminderFixture]::IsWindowVisible($Root) } "visible native window for $Name"
  Start-Sleep -Milliseconds 250
  $rect = [EbrReminderFixture+Rect]::new()
  if (-not [EbrReminderFixture]::GetWindowRect($Root,[ref]$rect)) { throw "Bounds unavailable: $Name" }
  $width = $rect.Right-$rect.Left
  $height = $rect.Bottom-$rect.Top
  if ($width -lt 80 -or $height -lt 40) { throw "Unexpected window bounds for $Name ($width x $height)." }
  $image = [Drawing.Bitmap]::new($width,$height)
  $graphics = [Drawing.Graphics]::FromImage($image)
  try {
    $graphics.CopyFromScreen($rect.Left,$rect.Top,0,0,$image.Size)
    $colors = [Collections.Generic.HashSet[int]]::new()
    for ($y=2; $y -lt $image.Height; $y+=5) {
      for ($x=2; $x -lt $image.Width; $x+=5) { $null = $colors.Add($image.GetPixel($x,$y).ToArgb()) }
    }
    if ($colors.Count -lt 6) { throw "Rendered window appears blank: $Name" }
    $image.Save((Join-Path $evidence "$Name.png"),[Drawing.Imaging.ImageFormat]::Png)
  } finally { $graphics.Dispose(); $image.Dispose() }
}

function Sample([string]$Stage) {
  $app.Refresh()
  $cpu = $app.TotalProcessorTime.TotalMilliseconds
  $clock = [Diagnostics.Stopwatch]::StartNew()
  Start-Sleep -Seconds 3
  $app.Refresh()
  $cpuEnd = $app.TotalProcessorTime.TotalMilliseconds
  $clock.Stop()
  $processes = @(Get-CimInstance Win32_Process | Select-Object ProcessId,ParentProcessId)
  $pending = [Collections.Generic.Queue[uint32]]::new()
  $pending.Enqueue($app.Id)
  $tree = @()
  while ($pending.Count) {
    $idNow = $pending.Dequeue()
    $tree += Get-Process -Id $idNow -ErrorAction SilentlyContinue
    foreach ($child in $processes | Where-Object ParentProcessId -eq $idNow) { $pending.Enqueue($child.ProcessId) }
  }
  $samples.Add([pscustomobject]@{
    Stage=$Stage; CpuPercentOfOneCore=100*($cpuEnd-$cpu)/$clock.Elapsed.TotalMilliseconds
    PrivateBytes=$app.PrivateMemorySize64; WorkingSetBytes=$app.WorkingSet64
    TreePrivateBytes=($tree | Measure-Object PrivateMemorySize64 -Sum).Sum
    TreeWorkingSetBytes=($tree | Measure-Object WorkingSet64 -Sum).Sum
    Processes=$tree.Count; Threads=$app.Threads.Count; Handles=$app.HandleCount
    User=[EbrReminderFixture]::GetGuiResources($app.Handle,1)
    Gdi=[EbrReminderFixture]::GetGuiResources($app.Handle,0)
  })
}

function Open-App([int]$Theme,[string]$Name,[int]$Width=970,[int]$Height=775,[int]$Accent=7952087,[int]$WorkMinutes=20) {
  $settings = @("workMinutes=$WorkMinutes",'breakSeconds=30',"theme=$Theme",'alarm=0','notifications=0',
    'autoStart=1','startup=0','tray=1','trayExplained=1','restore=0','history=1','autoCheckUpdates=0',
    'autoDownloadUpdates=0','idleDetection=0','fullscreenDetection=0',"width=$Width","height=$Height",
    'customWorkAccent=1',"workAccentColor=$Accent",'customBreakAccent=1','breakAccentColor=1547139')
  [IO.File]::WriteAllLines((Join-Path $profile 'settings.ini'),$settings)
  $timer = [Diagnostics.Stopwatch]::StartNew()
  $script:app = Start-Process -FilePath $exe -WorkingDirectory (Split-Path -Parent $exe) -PassThru
  Wait-For {
    $script:main = Find-Window 'EyeBreakReminder.Native'
    $script:main -ne [IntPtr]::Zero -and [EbrReminderFixture]::IsWindowVisible($script:main)
  } 'application window visible'
  $launches.Add([pscustomobject]@{ Name=$Name; Milliseconds=$timer.Elapsed.TotalMilliseconds
    WindowDpi=[EbrReminderFixture]::GetDpiForWindow($script:main) })
}

function Scroll-SettingsBottom {
  $pane = [EbrReminderFixture]::Children($script:main) | Where-Object {
    [EbrReminderFixture]::Class($_) -ceq 'EyeBreakReminder.Settings'
  } | Select-Object -First 1
  if (-not $pane) { throw 'Settings pane is missing.' }
  $null = [EbrReminderFixture]::Send($pane,0x0115,[IntPtr]7,[IntPtr]::Zero)
  Start-Sleep -Milliseconds 500
}
function Measure-Motion([string]$Name,[IntPtr]$Window,[switch]$Resize,[switch]$Thumb) {
  $bounds = [EbrReminderFixture+Rect]::new()
  if (-not [EbrReminderFixture]::GetWindowRect($Window,[ref]$bounds)) { throw "Missing bounds for $Name" }
  $video = $null
  $path = Join-Path $evidence "$Name.mp4"
  $process = $script:app
  $pressed = $false
  $observations = [Collections.Generic.List[object]]::new()
  $drag = $null
  $animation = 0
  $animationKnown = [EbrMotion]::ReadPreference(0x1042,0,[ref]$animation,0)
  $dragFullWindows = 0
  $dragFullWindowsKnown = $false
  $dragFullWindowsChanged = $false
  try {
    if ($Resize) {
      $dragFullWindowsKnown = [EbrMotion]::ReadPreference(0x0026,0,[ref]$dragFullWindows,0)
      if (-not $dragFullWindowsKnown) { throw 'Could not read the disposable runner drag-full-windows preference.' }
      if ($dragFullWindows -eq 0) {
        if (-not [EbrMotion]::SetDragFullWindows($true)) { throw 'Could not enable live window contents for the disposable resize capture.' }
        $dragFullWindowsChanged = $true
        $applied = 0
        if (-not [EbrMotion]::ReadPreference(0x0026,0,[ref]$applied,0) -or $applied -eq 0) {
          throw 'The disposable runner did not apply live window contents for resizing.'
        }
      }
    }
    if ($ffmpeg) {
      $size = "$($desktop.Width)x$($desktop.Height)"
      $video = Start-Process -FilePath $ffmpeg.Source -PassThru -NoNewWindow -RedirectStandardError (Join-Path $evidence "$Name-capture.log") -ArgumentList @(
        '-hide_banner','-nostdin','-y','-f','gdigrab','-framerate','60','-video_size',$size,'-i','desktop',
        '-t','3','-c:v','libx264','-preset','ultrafast','-crf','21','-pix_fmt','yuv420p',('"' + $path + '"'))
      Start-Sleep -Milliseconds 400
    }
    if (-not $Resize) { $null = [EbrReminderFixture]::Send($Window,0x0115,[IntPtr]6,[IntPtr]::Zero) }
    if ($Thumb -or $Resize) {
      $drag = [ordered]@{ Status='Unavailable'; TargetWindow=$Window.ToInt64(); HitWindow=$null; HitTest=$null }
      $root = $script:main
      $null = [EbrReminderFixture]::Activate($root)
      Wait-For { [EbrReminderFixture]::GetForegroundWindow() -eq $root } "foreground for $Name"
    }
    if ($Thumb) {
      $bar = [EbrMotion+ScrollBar]::new()
      $bar.Size = [Runtime.InteropServices.Marshal]::SizeOf($bar)
      $range = [EbrMotion+ScrollRange]::new()
      $range.Size = [Runtime.InteropServices.Marshal]::SizeOf($range)
      $range.Mask = 0x17 # SIF_RANGE | SIF_PAGE | SIF_POS | SIF_TRACKPOS
      if (-not [EbrMotion]::GetScrollInfo($Window,1,[ref]$range)) {
        throw "Scrollbar range is unavailable on $Name."
      }
      $minimum = $range.Min
      Wait-For { [EbrMotion]::GetScrollPos($Window,1) -eq $minimum } "scrollbar settled at start for $Name"
      if (-not [EbrMotion]::GetScrollBarInfo($Window,-5,[ref]$bar) -or
          -not [EbrMotion]::GetScrollInfo($Window,1,[ref]$range)) {
        throw "Scrollbar geometry or range is unavailable on $Name."
      }
      $barX = [int][Math]::Floor(($bar.Left+$bar.Right)/2)
      $barY = $bar.Top + [int][Math]::Floor(($bar.ThumbTop+$bar.ThumbBottom)/2)
      $distance = $bar.Bottom-$bar.Top-$bar.Line-$bar.ThumbBottom
      $drag.Bar = [ordered]@{ Left=$bar.Left; Top=$bar.Top; Right=$bar.Right; Bottom=$bar.Bottom
        ArrowHeight=$bar.Line; ThumbTop=$bar.ThumbTop; ThumbBottom=$bar.ThumbBottom; WindowState=$bar.State0; ThumbState=$bar.State3 }
      $drag.Range = [ordered]@{ Minimum=$range.Min; Maximum=$range.Max; Page=$range.Page; InitialPosition=$range.Position }
      $drag.AvailableTravelPixels = $distance
      if (($bar.State0 -band 0x18001) -or ($bar.State3 -band 0x18001) -or
          $bar.ThumbBottom -le $bar.ThumbTop -or $distance -le 0 -or
          $range.Max-$range.Min+1 -le $range.Page) {
        throw "The native scrollbar has no draggable range on $Name."
      }
      $startPoint = [EbrMotion+Point]::new($barX,$barY)
      $expectedHit = 7 # HTVSCROLL
    } elseif ($Resize) {
      if (-not [EbrReminderFixture]::GetWindowRect($Window,[ref]$bounds)) { throw "Missing sizing bounds for $Name." }
      $client = [EbrMotion+ClientBounds]::new()
      if (-not [EbrMotion]::GetClientRect($Window,[ref]$client)) { throw "Missing client bounds for $Name." }
      $drag.InitialSize = [ordered]@{ Width=$bounds.Right-$bounds.Left; Height=$bounds.Bottom-$bounds.Top
        ClientWidth=$client.Right-$client.Left; ClientHeight=$client.Bottom-$client.Top }
      $expectedHit = 17 # HTBOTTOMRIGHT
      $foundGrip = $false
      foreach ($inset in 2,4,6,8,10,12) {
        $startPoint = [EbrMotion+Point]::new($bounds.Right-$inset,$bounds.Bottom-$inset)
        $hitParam = [IntPtr](($startPoint.Y -shl 16) -bor ($startPoint.X -band 0xffff))
        if ([EbrMotion]::WindowFromPoint($startPoint) -eq $Window -and
            [EbrReminderFixture]::Send($Window,0x0084,[IntPtr]::Zero,$hitParam).ToInt64() -eq $expectedHit) {
          $foundGrip = $true
          break
        }
      }
      if (-not $foundGrip) { throw "Could not find the native bottom-right sizing grip for $Name." }
    }
    if ($Thumb -or $Resize) {
      $drag.Start = [ordered]@{ X=$startPoint.X; Y=$startPoint.Y }
      $drag.HitWindow = [EbrMotion]::WindowFromPoint($startPoint).ToInt64()
      $hitParam = [IntPtr](($startPoint.Y -shl 16) -bor ($startPoint.X -band 0xffff))
      $drag.HitTest = [EbrReminderFixture]::Send($Window,0x0084,[IntPtr]::Zero,$hitParam).ToInt64()
      if ($drag.HitWindow -ne $Window.ToInt64() -or $drag.HitTest -ne $expectedHit) {
        throw "The native drag target was not under the cursor for $Name."
      }
      if (-not [EbrMotion]::InjectMouse($startPoint.X,$startPoint.Y,1)) { throw "Mouse move injection failed for $Name." }
      $cursor = [EbrMotion+Point]::new(0,0)
      Wait-For { [EbrMotion]::GetCursorPos([ref]$cursor) -and $cursor.X -eq $startPoint.X -and $cursor.Y -eq $startPoint.Y } "cursor over native drag target for $Name"
      if (-not [EbrMotion]::InjectMouse(0,0,2)) { throw "Mouse button down injection failed for $Name." }
      $pressed = $true
      $thread = [EbrMotion]::GetWindowThreadProcessId($Window,[IntPtr]::Zero)
      $gui = [EbrMotion+GuiThreadInfo]::new()
      $gui.Size = [Runtime.InteropServices.Marshal]::SizeOf($gui)
      $deadline = [Diagnostics.Stopwatch]::StartNew()
      do {
        if ([EbrMotion]::GetGUIThreadInfo($thread,[ref]$gui)) {
          $drag.CaptureWindow = $gui.Capture.ToInt64()
          $drag.MoveSizeWindow = $gui.MoveSize.ToInt64()
          $drag.GuiFlags = $gui.Flags
          if ($gui.Capture -eq $Window -or ($Resize -and $gui.MoveSize -eq $Window)) { break }
        }
        Start-Sleep -Milliseconds 10
      } while ($deadline.ElapsedMilliseconds -lt 500)
      if ($gui.Capture -ne $Window -and (-not $Resize -or $gui.MoveSize -ne $Window)) {
        throw "The native drag operation did not capture the mouse on $Name."
      }
      $drag.Status = 'Captured'
    }
    $process.Refresh()
    $initialCpu = $process.TotalProcessorTime.TotalMilliseconds
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $deltaSequence = -120,120,-30,-30,-30,-30,-120,120,-120,120,-120
    $sampleTimes = 80,340,520,550,580,610,870,908,946,984,1022
    $sampleIndex = 0
    $x = [int](($bounds.Left + $bounds.Right) / 2)
    $y = [int](($bounds.Top + $bounds.Bottom) / 2)
    $point = [IntPtr](($y -shl 16) -bor ($x -band 0xffff))
    $observedBounds = [EbrReminderFixture+Rect]::new()
    while ($clock.Elapsed.TotalMilliseconds -lt 1350) {
      $now = $clock.Elapsed.TotalMilliseconds
      $delta = 0
      if ($Resize) {
        $fraction = if ($now -le 650) { $now/650 } else { 1-0.8*[Math]::Min(1,($now-650)/550) }
        $requestedX = $startPoint.X - [int](140*$fraction)
        $requestedY = $startPoint.Y - [int](160*$fraction)
        if (-not [EbrMotion]::InjectMouse($requestedX,$requestedY,1)) { throw "Native sizing move injection failed for $Name." }
      } elseif ($Thumb) {
        $fraction = if ($now -le 650) { 0.85*$now/650 } else { 0.85-0.55*[Math]::Min(1,($now-650)/550) }
        $requestedY = $barY + [int]($distance*$fraction)
        if (-not [EbrMotion]::InjectMouse($barX,$requestedY,1)) { throw "Mouse drag move injection failed for $Name." }
      } elseif ($sampleIndex -lt $sampleTimes.Count -and $now -ge $sampleTimes[$sampleIndex]) {
        $delta = $deltaSequence[$sampleIndex++]
        if (-not [EbrReminderFixture]::PostMessageW($Window,0x020A,[IntPtr]($delta -shl 16),$point)) { throw "Wheel message failed for $Name" }
      }
      $sample = [ordered]@{Milliseconds=$now; WheelDelta=$delta; Position=[EbrMotion]::GetScrollPos($Window,1)}
      if ($Thumb) {
        $sample.RequestedY = $requestedY
        if ([EbrMotion]::GetCursorPos([ref]$cursor)) { $sample.CursorX=$cursor.X; $sample.CursorY=$cursor.Y }
        if ([EbrMotion]::GetScrollInfo($Window,1,[ref]$range)) { $sample.TrackPosition=$range.TrackPosition }
      } elseif ($Resize) {
        $sample.RequestedX = $requestedX
        $sample.RequestedY = $requestedY
        if ([EbrMotion]::GetCursorPos([ref]$cursor)) { $sample.CursorX=$cursor.X; $sample.CursorY=$cursor.Y }
        if ([EbrReminderFixture]::GetWindowRect($Window,[ref]$observedBounds)) {
          $sample.WindowWidth = $observedBounds.Right-$observedBounds.Left
          $sample.WindowHeight = $observedBounds.Bottom-$observedBounds.Top
        }
        if ([EbrMotion]::GetClientRect($Window,[ref]$client)) {
          $sample.ClientWidth = $client.Right-$client.Left
          $sample.ClientHeight = $client.Bottom-$client.Top
        }
      }
      $observations.Add([pscustomobject]$sample)
      Start-Sleep -Milliseconds (2 + 14*[int]($Resize -or $Thumb))
    }
    $clock.Stop()
    if ($pressed) {
      if (-not [EbrMotion]::InjectMouse(0,0,4)) { throw "Mouse button release injection failed for $Name." }
      $pressed = $false
    }
    if ($Thumb) {
      $drag.PeakPosition = ($observations | Measure-Object Position -Maximum).Maximum
      $drag.EndPosition = [EbrMotion]::GetScrollPos($Window,1)
      $drag.Status = if ($drag.PeakPosition -gt $drag.Range.InitialPosition -and
                        $observations[-1].Position -lt $drag.PeakPosition) { 'Verified' } else { 'Position did not follow drag in both directions' }
    } elseif ($Resize) {
      Wait-For { [EbrMotion]::GetGUIThreadInfo($thread,[ref]$gui) -and
        $gui.Capture -ne $Window -and $gui.MoveSize -ne $Window } "native sizing gesture released for $Name"
      if (-not [EbrReminderFixture]::GetWindowRect($Window,[ref]$observedBounds) -or
          -not [EbrMotion]::GetClientRect($Window,[ref]$client)) { throw "Missing final sizing bounds for $Name." }
      $drag.FinalSize = [ordered]@{ Width=$observedBounds.Right-$observedBounds.Left; Height=$observedBounds.Bottom-$observedBounds.Top
        ClientWidth=$client.Right-$client.Left; ClientHeight=$client.Bottom-$client.Top }
      $drag.DragFullWindowsInitially = ($dragFullWindows -ne 0)
      $changed = @($observations | Where-Object {
        $_.PSObject.Properties['WindowWidth'] -and $_.PSObject.Properties['ClientWidth'] -and
        (($_.WindowWidth -ne $drag.InitialSize.Width -and $_.ClientWidth -ne $drag.InitialSize.ClientWidth) -or
         ($_.WindowHeight -ne $drag.InitialSize.Height -and $_.ClientHeight -ne $drag.InitialSize.ClientHeight))
      })
      $drag.ChangedSizeSamples = $changed.Count
      $finalChanged = ($drag.FinalSize.Width -ne $drag.InitialSize.Width -and $drag.FinalSize.ClientWidth -ne $drag.InitialSize.ClientWidth) -or
                      ($drag.FinalSize.Height -ne $drag.InitialSize.Height -and $drag.FinalSize.ClientHeight -ne $drag.InitialSize.ClientHeight)
      $drag.Status = if ($changed.Count) { 'Verified' } elseif ($finalChanged) { 'Changed after drag release only' } else { 'Window and client dimensions did not change' }
    }
    if ($Resize) {
      if ($dragFullWindowsChanged) {
        if (-not [EbrMotion]::SetDragFullWindows($dragFullWindows -ne 0)) { throw 'Could not restore the disposable runner drag-full-windows preference.' }
        $dragFullWindowsChanged = $false
      }
      $restoredPreference = 0
      if (-not [EbrMotion]::ReadPreference(0x0026,0,[ref]$restoredPreference,0) -or $restoredPreference -ne $dragFullWindows) {
        throw 'The disposable runner drag-full-windows preference was not restored.'
      }
      $drag.PreferenceRestored = $true
    }
    $process.Refresh()
    $cpu = 100*($process.TotalProcessorTime.TotalMilliseconds-$initialCpu)/$clock.Elapsed.TotalMilliseconds
    $captured = $video -and $video.WaitForExit(10000) -and $video.ExitCode -eq 0 -and (Test-Path -LiteralPath $path)
    $ffprobe = Get-Command ffprobe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    $videoMetrics = if ($captured -and $ffprobe) {
      & $ffprobe.Source -v error -select_streams v:0 -show_entries stream=width,height,r_frame_rate,avg_frame_rate,nb_frames,duration -of json $path | ConvertFrom-Json
    }
    $intervals = [Collections.Generic.List[double]]::new()
    $changeCount = 0
    $previousPosition = $observations[0].Position
    $previousTime = $null
    foreach ($sample in $observations) {
      if ($sample.Position -eq $previousPosition) { continue }
      $changeCount++
      if ($null -ne $previousTime) {
        $interval = $sample.Milliseconds - $previousTime
        if ($interval -le 85) { $intervals.Add($interval) }
      }
      $previousPosition = $sample.Position
      $previousTime = $sample.Milliseconds
    }
    $sorted = @($intervals | Sort-Object)
    [ordered]@{
      Surface=$Name; DesktopWidth=$desktop.Width; DesktopHeight=$desktop.Height
      WindowDpi=[EbrReminderFixture]::GetDpiForWindow($Window); CpuPercentOfOneCore=$cpu
      ClientAreaAnimation=$(if ($animationKnown) { $animation -ne 0 })
      CaptureRequestedFps=60; VideoCaptured=[bool]$captured; Video=$videoMetrics
      ObservedPositionChanges=$changeCount; Drag=$drag; Samples=$observations.ToArray()
      ActivePositionUpdateMedianMs=$(if ($sorted.Count) { $sorted[[int][Math]::Floor(($sorted.Count-1)*0.5)] })
      ActivePositionUpdateP95Ms=$(if ($sorted.Count) { $sorted[[int][Math]::Ceiling(($sorted.Count-1)*0.95)] })
      Timing='Scroll position sampling measures observed scrollbar updates. Video capture cadence and display presentation are separate.'
    } | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $evidence "$Name-motion.json")
    if (($Thumb -or $Resize) -and $drag.Status -ne 'Verified') { throw "Native drag evidence failed for $Name." }
  } catch {
    if ($Thumb -or $Resize) {
      [ordered]@{ Error=$_.Exception.Message; Drag=$drag; Samples=$observations.ToArray() } |
        ConvertTo-Json -Depth 5 | Set-Content (Join-Path $evidence "$Name-drag-diagnostic.json")
    }
    throw
  } finally {
    if ($pressed) { $null = [EbrMotion]::InjectMouse(0,0,4) }
    if ($dragFullWindowsChanged) { $null = [EbrMotion]::SetDragFullWindows($dragFullWindows -ne 0) }
    if ($video) {
      if (-not $video.HasExited) { $video.Kill(); $video.WaitForExit() }
      $video.Dispose()
    }
  }
}
function Stop-App {
  if (-not $app -or $app.HasExited) { return }
  $null = [EbrReminderFixture]::PostMessageW($main,$exitId,[IntPtr]::Zero,[IntPtr]::Zero)
  if (-not $app.WaitForExit(10000)) { throw 'Owned application did not exit.' }
  if ($app.ExitCode -ne 0) { throw "Exit code $($app.ExitCode)." }
  $app.Dispose()
  $script:app = $null
}

function Record-OverviewFocus([string]$Step) {
  if (-not $OverviewFocusProbe) { return }
  $focus = [EbrReminderFixture]::Focused($script:main)
  $nav = foreach ($id in 10..13) {
    $button = Control $id
    if ([EbrReminderFixture]::Send($button,0x00F0,[IntPtr]::Zero,[IntPtr]::Zero).ToInt64() -eq 1) { $id }
  }
  $bounds = [EbrReminderFixture+Rect]::new()
  [void][EbrReminderFixture]::GetWindowRect($script:main,[ref]$bounds)
  [ordered]@{
    Step=$Step; Utc=[DateTime]::UtcNow.ToString('o'); FocusId=[EbrReminderFixture]::GetDlgCtrlID($focus)
    FocusText=[EbrReminderFixture]::Text($focus); SelectedSidebar=@($nav)
    OverviewActionVisible=(@([EbrReminderFixture]::Children($script:main) | Where-Object {
      [EbrReminderFixture]::GetDlgCtrlID($_) -eq 53 -and [EbrReminderFixture]::IsWindowVisible($_)
    }).Count -eq 1)
    ForegroundIsMain=([EbrReminderFixture]::GetForegroundWindow() -eq $script:main)
    WindowDpi=[EbrReminderFixture]::GetDpiForWindow($script:main)
    WindowWidth=$bounds.Right-$bounds.Left; WindowHeight=$bounds.Bottom-$bounds.Top
  } | ConvertTo-Json -Compress | Add-Content -LiteralPath (Join-Path $evidence 'focus-trace.jsonl')
}
function Test-OverviewBreakpoint([int]$theme) {
  Open-App $theme 'text-scale-150-breakpoint' 790 700
  $statusControl = Control 51
  Record-OverviewFocus 'launch'
  $settingsAction = Control 53
  [void][EbrReminderFixture]::Activate($script:main)
  Wait-For { [EbrReminderFixture]::GetForegroundWindow() -eq $script:main } 'foreground Overview at the layout breakpoint'
  if (-not [EbrReminderFixture]::Focus((Control 10))) { throw 'Could not focus Overview at the layout breakpoint.' }
  $focusPath = [Collections.Generic.List[int]]::new()
  $seenFocus = @{}
  $focus = [EbrReminderFixture]::Focused($script:main)
  $focusPath.Add([EbrReminderFixture]::GetDlgCtrlID($focus))
  $seenFocus[[string]$focus.ToInt64()] = $true
  Record-OverviewFocus 'initial-focus'
  for ($tab=0; $tab -lt 64 -and $focus -ne $settingsAction; $tab++) {
    $prior = $focus
    [EbrReminderFixture]::PressKey(0x09)
    Wait-For { [EbrReminderFixture]::Focused($script:main) -ne $prior } 'Tab advances through the Overview controls'
    $focus = [EbrReminderFixture]::Focused($script:main)
    $focusPath.Add([EbrReminderFixture]::GetDlgCtrlID($focus))
    Record-OverviewFocus "Tab $($tab+1)"
    if (-not [EbrReminderFixture]::IsWindowVisible($settingsAction) -or
        [EbrReminderFixture]::Send((Control 10),0x00F0,[IntPtr]::Zero,[IntPtr]::Zero).ToInt64() -ne 1) {
      throw "Tab changed the active Overview page at control $([EbrReminderFixture]::GetDlgCtrlID($focus))."
    }
    $focusKey = [string]$focus.ToInt64()
    if ($seenFocus.ContainsKey($focusKey)) { break }
    $seenFocus[$focusKey] = $true
  }
  if ($focus -ne $settingsAction) { throw ("Tab did not reach the Overview reminder settings action. Focus path: {0}" -f ($focusPath -join ' -> ')) }
  $statusBounds = [EbrReminderFixture+Rect]::new()
  $windowBounds = [EbrReminderFixture+Rect]::new()
  Wait-For {
    [EbrReminderFixture]::GetWindowRect($statusControl,[ref]$statusBounds) -and
      [EbrReminderFixture]::GetWindowRect($script:main,[ref]$windowBounds) -and
      $statusBounds.Top -ge $windowBounds.Top -and $statusBounds.Bottom -le $windowBounds.Bottom
  } 'Overview reminder rows scroll fully into view near the 150 percent layout breakpoint'
  $minimumReadableWidth = [Math]::Ceiling(215 * [EbrReminderFixture]::GetDpiForWindow($script:main) / 96.0)
  if (($statusBounds.Right - $statusBounds.Left) -lt $minimumReadableWidth) {
    throw 'Overview reminder rows are too narrow to show the labels and badges at 150 percent text scaling.'
  }
  if ($focusPath.IndexOf(52) -lt 0) { throw 'View history must precede Open settings in the Overview Tab order.' }
  $accessibleAction = [Windows.Automation.AutomationElement]::FromHandle($settingsAction)
  if ($accessibleAction.Current.ControlType -ne [Windows.Automation.ControlType]::Button -or
      -not $accessibleAction.Current.HasKeyboardFocus -or $accessibleAction.Current.IsOffscreen) {
    throw 'Open settings did not expose visible accessible button focus.'
  }
  Capture 'overview-reminders-text-scale-150-breakpoint'
  [EbrReminderFixture]::PressShiftTab()
  Wait-For { [EbrReminderFixture]::Focused($script:main) -eq (Control 52) } 'Shift+Tab returns from Open settings to View history'
  Record-OverviewFocus 'Shift+Tab'
  [EbrReminderFixture]::PressKey(0x09)
  Wait-For { [EbrReminderFixture]::Focused($script:main) -eq $settingsAction } 'Tab returns from View history to Open settings'
  [EbrReminderFixture]::PressKey(0x0D)
  Wait-For {
    $destination = Control 12
    $reminders = @([EbrReminderFixture]::Children($script:main) | Where-Object {
      [EbrReminderFixture]::GetDlgCtrlID($_) -eq 133
    })
    # The native section state is synchronized independently of whether WebView2 paints its fields.
    $reminders.Count -eq 1 -and
      [EbrReminderFixture]::Send($reminders[0],0x00F0,[IntPtr]::Zero,[IntPtr]::Zero).ToInt64() -eq 1 -and
      [EbrReminderFixture]::Send($destination,0x00F0,[IntPtr]::Zero,[IntPtr]::Zero).ToInt64() -eq 1 -and
      -not [EbrReminderFixture]::IsWindowVisible($settingsAction) -and
      [EbrReminderFixture]::Focused($script:main) -eq $destination
  } 'Enter opens Reminder settings and focuses its sidebar destination'
  Record-OverviewFocus 'Enter on Open settings'
  Capture 'overview-reminders-keyboard-activation'
  Stop-App
}

$originalAnimation = 0
$animationKnown = [EbrMotion]::ReadPreference(0x1042,0,[ref]$originalAnimation,0)
try {
  if ($animationKnown -and -not [EbrMotion]::SetClientAnimation($true)) {
    Write-Warning 'The disposable desktop rejected enabling client-area animation.'
  }
  if ($OverviewFocusProbe) {
    $key = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey('Software\Microsoft\Accessibility')
    $previous = $key.GetValue('TextScaleFactor')
    $kind = if ($null -ne $previous) { $key.GetValueKind('TextScaleFactor') }
    try {
      $key.SetValue('TextScaleFactor',150,[Microsoft.Win32.RegistryValueKind]::DWord)
      Test-OverviewBreakpoint 2
    } catch {
      if ($script:main -ne [IntPtr]::Zero -and [EbrReminderFixture]::IsWindowVisible($script:main)) {
        Capture 'overview-breakpoint-failure'
      }
      throw
    } finally {
      if ($null -eq $previous) { $key.DeleteValue('TextScaleFactor',$false) }
      else { $key.SetValue('TextScaleFactor',$previous,$kind) }
      $key.Dispose()
    }
    return
  }
  $stamp = [DateTimeOffset]::Now.ToUnixTimeSeconds()
  [IO.File]::WriteAllLines((Join-Path $profile 'history.dat'),@("$stamp 1 20","$stamp 1 20","$stamp 0 5"))
  foreach ($theme in 2,1) {
    $mode = if ($theme -eq 2) {'dark'} else {'light'}
    Open-App $theme $mode
    Capture "$mode-overview"
    if (-not ($PublishedBaseline -or $PublishedV200) -and ([EbrReminderFixture]::Text((Control 48)) -cne '2' -or [EbrReminderFixture]::Text((Control 54)) -cne 'Completed breaks')) {
      throw 'Today does not reconcile with the three synthetic outcomes.'
    }
    if (-not ($PublishedBaseline -or $PublishedV200)) {
      $reminderRows = [EbrReminderFixture]::Text((Control 51))
      foreach ($expected in @('Idle detection','Off','Inactivity threshold','Idle pause','Inactive',
          'Full-screen detection','Reminder deferral','Not deferred')) {
        if (-not $reminderRows.Contains($expected)) { throw "Overview reminder status is missing '$expected'." }
      }
      if ($reminderRows -notmatch 'Inactivity threshold\s+\d+ min') { throw 'Overview reminder status has no configured inactivity threshold.' }
    }
    if ($theme -eq 2) { Sample 'visible-countdown' }
    if (-not [EbrReminderFixture]::Focus((Control 20))) { throw 'Could not focus Pause.' }
    [EbrReminderFixture]::PressKey(0x0D)
    Wait-For { [EbrReminderFixture]::Text((Control 20)) -ceq 'Resume' } 'keyboard pause'
    Capture "$mode-manual-pause"
    Click 20
    Click 12
    for ($id=130;$id -le 134;$id++) {
      Click $id
      Capture "$mode-settings-$id"
      if (-not ($PublishedBaseline -or $PublishedV200 -or $PublishedV201) -and $id -eq 134) {
        $appearance = Find-AccessibleCombo $main 'System tray appearance'
        if (-not $appearance.Current.IsKeyboardFocusable) { throw 'System tray appearance is not keyboard focusable.' }
        $selected = Get-AccessibleComboSelection $appearance
        if ($selected -cne 'Original icon (Default)') { throw "Missing tray appearance setting did not select Original by default; got '$selected'." }
        $backingCombo = Find-BackingCombo $main 143
        Click-VisibleTrayAppearance $backingCombo
        [EbrReminderFixture]::PressKey(0x28)
        Wait-For { 'trayAppearance=1' -cin (Get-Content -LiteralPath (Join-Path $profile 'settings.ini')) } 'Down selects Numerical countdown'
        if ('trayAppearance=1' -cnotin (Get-Content -LiteralPath (Join-Path $profile 'settings.ini'))) { throw 'Keyboard selection of Numerical countdown was not saved.' }
        $appearance = Find-AccessibleCombo $main 'System tray appearance'
        if ((Get-AccessibleComboSelection $appearance) -cne 'Numerical countdown') { throw 'Keyboard selection did not expose Numerical countdown to assistive technology.' }
        Click-VisibleTrayAppearance $backingCombo
        [EbrReminderFixture]::PressKey(0x28)
        Wait-For { 'trayAppearance=2' -cin (Get-Content -LiteralPath (Join-Path $profile 'settings.ini')) } 'Down selects Circular progress indicator'
        if ('trayAppearance=2' -cnotin (Get-Content -LiteralPath (Join-Path $profile 'settings.ini'))) { throw 'Keyboard selection of Circular progress indicator was not saved.' }
        $appearance = Find-AccessibleCombo $main 'System tray appearance'
        if ((Get-AccessibleComboSelection $appearance) -cne 'Circular progress indicator') { throw 'Keyboard selection did not expose Circular progress indicator to assistive technology.' }
        Click-VisibleTrayAppearance $backingCombo
        [EbrReminderFixture]::PressKey(0x24)
        Wait-For { 'trayAppearance=0' -cin (Get-Content -LiteralPath (Join-Path $profile 'settings.ini')) } 'Home restores Original icon'
        if ('trayAppearance=0' -cnotin (Get-Content -LiteralPath (Join-Path $profile 'settings.ini'))) { throw 'Keyboard restoration of Original icon was not saved.' }
        $appearance = Find-AccessibleCombo $main 'System tray appearance'
        if ((Get-AccessibleComboSelection $appearance) -cne 'Original icon (Default)') { throw 'Keyboard restoration did not expose Original icon to assistive technology.' }
        Capture "$mode-settings-tray-appearance-keyboard"
      }
      if (-not ($PublishedBaseline -or $PublishedV200) -and $id -eq 130) {
        $interval = Control 100
        if (-not [EbrReminderFixture]::Focus($interval)) { throw 'Interval input did not receive keyboard focus.' }
        $originalInterval = [int][EbrReminderFixture]::Text($interval)
        [EbrReminderFixture]::PressKey(0x26)
        Wait-For { [int][EbrReminderFixture]::Text($interval) -eq ($originalInterval + 1) } 'Up Arrow increases the precise work interval'
        [EbrReminderFixture]::PressKey(0x28)
        Wait-For { [int][EbrReminderFixture]::Text($interval) -eq $originalInterval } 'Down Arrow restores the precise work interval'
        Capture "$mode-settings-input-focused"
      }
      if ($id -in 131,133,134) {
        Scroll-SettingsBottom
        Capture "$mode-settings-$id-bottom"
      }
    }
    if ($theme -eq 2) {
      Sample 'settings-open'
      Click 131
      $pane = [EbrReminderFixture]::Children($main) | Where-Object {
        [EbrReminderFixture]::Class($_) -ceq 'EyeBreakReminder.Settings'
      } | Select-Object -First 1
      Measure-Motion 'settings-scroll' $pane
      Measure-Motion 'settings-scrollbar-drag' $pane -Thumb
      if ($animationKnown -and [EbrMotion]::SetClientAnimation($false)) {
        try { Measure-Motion 'settings-reduced-motion' $pane }
        finally { $null = [EbrMotion]::SetClientAnimation($true) }
      }
      Measure-Motion 'settings-resize' $main -Resize
    }
    if ($PublishedBaseline) { Click 135 } else { Click 13 }
    Capture "$mode-about"
    Scroll-SettingsBottom
    Capture "$mode-about-bottom"
    if ($theme -eq 2) { Measure-Motion 'about-scroll' $pane }
    Click 11
    Capture "$mode-history"
    if ($theme -eq 2) {
      Sample 'history-open'
      if (-not ($PublishedBaseline -or $PublishedV200)) {
        $dashboard = [EbrReminderFixture]::Children($main) | Where-Object {
          [EbrReminderFixture]::Class($_) -ceq 'EyeBreakReminder.Statistics'
        } | Select-Object -First 1
        Measure-Motion 'history-scroll' $dashboard
        Click 1024
        Wait-For { (Find-Window 'EyeBreakReminder.StatisticsCalendar') -ne [IntPtr]::Zero } 'calendar'
        $calendar = Find-Window 'EyeBreakReminder.StatisticsCalendar'
        Capture 'dark-calendar' $calendar
        Measure-Motion 'calendar-scroll' $calendar
        Click 5103 $calendar
      }
    }
    Click 10
    $null = [EbrReminderFixture]::PostMessageW((Control 22),0x00F5,[IntPtr]::Zero,[IntPtr]::Zero)
    Wait-For { (Find-Window 'EyeBreakReminder.Break') -ne [IntPtr]::Zero } 'active break'
    $breakWindow = Find-Window 'EyeBreakReminder.Break'
    Capture "$mode-break" $breakWindow
    if ($theme -eq 2) { Sample 'active-break' }
    Click 24 $breakWindow
    if ($theme -eq 2) {
      $null = [EbrReminderFixture]::PostMessageW($main,0x0010,[IntPtr]::Zero,[IntPtr]::Zero)
      Wait-For { -not [EbrReminderFixture]::IsWindowVisible($main) } 'close to tray'
      Sample 'tray-hidden'
      $menuAnchor = [IntPtr]((120 -shl 16) -bor 120)
      $null = [EbrReminderFixture]::PostMessageW($main,0x8001,$menuAnchor,[IntPtr]0x007B)
      Wait-For { (Find-Window '#32768') -ne [IntPtr]::Zero } 'native tray menu'
      Capture-ScreenWindow 'dark-tray-menu' (Find-Window '#32768')
      [EbrReminderFixture]::PressKey(0x1B)
      Wait-For { (Find-Window '#32768') -eq [IntPtr]::Zero } 'native tray menu dismissal'
      for ($cycle=0;$cycle -lt 10;$cycle++) {
        $null = [EbrReminderFixture]::PostMessageW($main,$showId,[IntPtr]::Zero,[IntPtr]::Zero)
        Wait-For { [EbrReminderFixture]::IsWindowVisible($main) } 'restore from tray'
        $null = [EbrReminderFixture]::PostMessageW($main,0x0010,[IntPtr]::Zero,[IntPtr]::Zero)
        Wait-For { -not [EbrReminderFixture]::IsWindowVisible($main) } 'repeat close to tray'
      }
      Sample 'tray-after-10-cycles'
    }
    Stop-App
  }
  if (-not ($PublishedBaseline -or $PublishedV200)) {
    $key = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey('Software\Microsoft\Accessibility')
    $oldScale = $key.GetValue('TextScaleFactor')
    $oldKind = if ($null -ne $oldScale) { $key.GetValueKind('TextScaleFactor') }
    try {
      foreach ($scale in 100,125,150) {
        $key.SetValue('TextScaleFactor',$scale,[Microsoft.Win32.RegistryValueKind]::DWord)
        $theme = if ($scale -eq 125) { 1 } else { 2 }
        foreach ($size in @(
          @{ Name='narrow'; Width=660; Height=670 },
          @{ Name='wide'; Width=1100; Height=850 }
        )) {
          Open-App $theme "text-scale-$scale-$($size.Name)" $size.Width $size.Height
          $suffix = if ($size.Name -eq 'narrow') { '' } else { '-wide' }
          Capture "overview-text-scale-$scale$suffix"
          if (-not [EbrReminderFixture]::Focus((Control 10))) { throw 'Could not focus Overview.' }
          [EbrReminderFixture]::PressKey(0x28)
          Wait-For { [EbrReminderFixture]::IsWindowVisible((Control 11)) -and
            [EbrReminderFixture]::Focused($script:main) -eq (Control 11) } 'sidebar Down navigates to History'
          Click 12
          Click 133
          Capture "reminders-text-scale-$scale$suffix"
          $monitorControl = Control 105
          if (-not [EbrReminderFixture]::Focus($monitorControl)) { throw 'Preferred monitor did not receive keyboard focus.' }
          $settingsPane = [EbrReminderFixture]::GetParent($monitorControl)
          Wait-For {
            $fieldBounds = [EbrReminderFixture+Rect]::new()
            $paneBounds = [EbrReminderFixture+Rect]::new()
            [EbrReminderFixture]::GetWindowRect($monitorControl,[ref]$fieldBounds) -and
              [EbrReminderFixture]::GetWindowRect($settingsPane,[ref]$paneBounds) -and
              $fieldBounds.Top -ge $paneBounds.Top -and $fieldBounds.Bottom -le $paneBounds.Bottom
          } 'Focused reminder setting scrolls fully into view'
          Capture "reminders-text-scale-$scale$suffix-focused"
          Stop-App
        }
        if ($scale -eq 150) {
          Test-OverviewBreakpoint $theme
        }
      }
    } finally {
      if ($null -eq $oldScale) { $key.DeleteValue('TextScaleFactor',$false) }
      else { $key.SetValue('TextScaleFactor',$oldScale,$oldKind) }
      $key.Dispose()
    }
    Open-App 2 'timer-progress' 970 775 7952087 1
    Capture 'overview-progress-start'
    Start-Sleep -Seconds 28
    Capture 'overview-progress-middle'
    Start-Sleep -Seconds 22
    Capture 'overview-progress-near-end'
    Stop-App
    Open-App 0 'follow-windows'
    Capture 'follow-windows-overview'
    Click 12
    Click 134
    Sample 'before-theme-switches'
    foreach ($case in @{ Name='light-live';Theme=1 },@{ Name='dark-live';Theme=2 },
      @{ Name='high-contrast-dark';Theme=3 },@{ Name='high-contrast-light';Theme=4 }) {
      Select-Theme $case.Theme
      Capture "$($case.Name)-settings"
      if ($case.Name -eq 'high-contrast-light') {
        Capture-ScreenWindow "$($case.Name)-settings-live" $script:main
      }
      Click 10
      Capture "$($case.Name)-overview"
      Click 12
      Click 134
    }
    for ($cycle=0;$cycle -lt 5;$cycle++) { Select-Theme 1; Select-Theme 2 }
    Select-Theme 0
    Sample 'after-theme-switches'
    Stop-App
    foreach ($accent in '3B82F6','8B5CF6','22C55E','EF4444','F97316','FFFFFF','000000') {
      foreach ($theme in 1,2) {
        $mode = if ($theme -eq 1) { 'light' } else { 'dark' }
        Open-App $theme "accent-$accent-$mode" 900 735 ([Convert]::ToInt32($accent,16))
        Capture "overview-accent-$accent-$mode"
        Click 12
        Click 134
        if ([EbrReminderFixture]::Text((Control 125)) -cne "#$accent") { throw "Accent $accent was not restored in $mode." }
        Stop-App
      }
    }
  }
} finally {
  if ($animationKnown -and -not [EbrMotion]::SetClientAnimation($originalAnimation -ne 0)) {
    Write-Warning 'The disposable desktop rejected restoring the original animation setting.'
  }
  if ($app) {
    if (-not $app.HasExited) { $app.Kill(); $null = $app.WaitForExit(10000) }
    $app.Dispose()
  }
  $samples | Export-Csv -LiteralPath (Join-Path $evidence 'resources.csv') -NoTypeInformation
  [ordered]@{Version=$version;SHA256=$hash;ExecutableBytes=(Get-Item -LiteralPath $exe).Length;
    Launches=$launches.ToArray();Environment=[Environment]::OSVersion.VersionString
    FontSmoothingEnabled=$(if ($fontSmoothingKnown) { $fontSmoothingEnabled -ne 0 } else { $null })
    FontSmoothingType=$(if ($fontSmoothingTypeKnown) { $fontSmoothingType } else { $null })
    RemoteSession=([EbrReminderFixture]::GetSystemMetrics(0x1000) -ne 0)} |
    ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $evidence 'startup.json') -Encoding UTF8
  # The profile was absent before this harness and only contains the synthetic fixture.
  foreach ($name in 'settings.ini','timer.dat','history.dat','settings.ini.tmp','timer.dat.tmp','history.dat.tmp') {
    $file = Join-Path $profile $name
    if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
  }
  if (@(Get-ChildItem -LiteralPath $profile -Force).Count -eq 0) { [IO.Directory]::Delete($profile) }
}
