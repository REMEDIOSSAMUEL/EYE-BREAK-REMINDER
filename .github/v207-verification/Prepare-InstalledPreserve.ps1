param([Parameter(Mandatory)][string]$Checkout)
$ErrorActionPreference='Stop'
$test=Join-Path $Checkout 'tests/windows_production_update_acceptance.ps1'
$feed=Join-Path $Checkout 'tests/production_update_test_feed.py'
$text=[IO.File]::ReadAllText($test)
function Replace-Exact([string]$From,[string]$To) {
    if(!$script:text.Contains($From)){throw "Expected baseline test anchor missing: $From"}
    $script:text=$script:text.Replace($From,$To)
}
Replace-Exact '$waitForCompleteProgress = $ExpectedSuccessorVersion -ceq ''2.0.6'' -or' '$waitForCompleteProgress = $ExpectedSuccessorVersion -in @(''2.0.6'',''2.0.7'') -or'
Replace-Exact '$checkFixtureTransport = $ExpectedSuccessorVersion -ceq ''2.0.6'' -and' '$checkFixtureTransport = $ExpectedSuccessorVersion -in @(''2.0.6'',''2.0.7'') -and'
Replace-Exact '$webViewSuccessor = $ExpectedSuccessorVersion -in @(''2.0.3'',''2.0.4'',''2.0.5'',''2.0.6'')' '$webViewSuccessor = $ExpectedSuccessorVersion -in @(''2.0.3'',''2.0.4'',''2.0.5'',''2.0.6'',''2.0.7'')'
Replace-Exact '    if ($modernSuccessor) {' '    if ($modernSuccessor -and $ExpectedSuccessorVersion -cne ''2.0.7'') {'
Replace-Exact ' [DllImport("user32.dll")] static extern IntPtr GetDlgItem(IntPtr hwnd, int id);' @'
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr hwnd, int id);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr SendMessageW(IntPtr hwnd, uint msg, IntPtr w, IntPtr l);
 [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr hwnd);
 public static bool ChildFits(IntPtr window,int id) {
   var child=GetDlgItem(window,id);
   if(child==IntPtr.Zero||!IsWindowVisible(child))return false;
   EBR_PROD_RECT outer, inner;
   return GetWindowRect(window,out outer)&&GetWindowRect(child,out inner)&&
     outer.Left<=inner.Left&&outer.Top<=inner.Top&&inner.Right<=outer.Right&&inner.Bottom<=outer.Bottom&&
     inner.Left<inner.Right&&inner.Top<inner.Bottom;
 }
'@
Replace-Exact '    Save-Screenshot $choice ''signed-update-offer.png''' @'
    Save-Screenshot $choice 'signed-update-offer.png'
    if($ExpectedSuccessorVersion -ceq '2.0.7'){
      $offerHandle=$choice.Handle
      $notes=[EBR_PROD_UI]::GetDlgItem($offerHandle,12324)
      $actions=@(12001,12002,12003)
      Assert ($notes -ne [IntPtr]::Zero -and [EBR_PROD_UI]::IsWindowVisible($notes) -and
        @($actions | Where-Object {-not [EBR_PROD_UI]::ChildFits($offerHandle,$_)}).Count -eq 0) 'Native release notes and all offer buttons fit immediately'
      $firstLine=[int][EBR_PROD_UI]::SendMessageW($notes,0xCE,[IntPtr]::Zero,[IntPtr]::Zero)
      [void][EBR_PROD_UI]::SendMessageW($notes,0xB6,[IntPtr]::Zero,[IntPtr]8)
      $laterLine=[int][EBR_PROD_UI]::SendMessageW($notes,0xCE,[IntPtr]::Zero,[IntPtr]::Zero)
      Assert ($laterLine -gt $firstLine -and @($actions | Where-Object {-not [EBR_PROD_UI]::ChildFits($offerHandle,$_)}).Count -eq 0) 'Long release notes scroll independently while all actions remain visible' @{first=$firstLine;after=$laterLine}
      Save-Screenshot $choice 'signed-update-notes-scrolled.png'
      1..3 | ForEach-Object { [void][EBR_PROD_UI]::PostMessageW($about.Handle,0x111,[IntPtr]160,[IntPtr]::Zero) }
      Start-Sleep -Milliseconds 400
      $offers=@([EBR_PROD_UI]::Windows($appProcess.Id) | Where-Object {[EBR_PROD_UI]::Title($_) -ceq 'Eye Break Reminder Update'})
      Assert ($offers.Count -eq 1 -and $offers[0] -eq $offerHandle -and
        @($actions | Where-Object {-not [EBR_PROD_UI]::ChildFits($offerHandle,$_)}).Count -eq 0) 'Repeated checks leave one stable native offer'
    }
'@
Replace-Exact '    if($ExpectedSuccessorVersion -ceq ''2.0.6''){Invoke-Button $choice ''Download & Install'' -Visible -WaitSeconds 10}' '    if($ExpectedSuccessorVersion -in @(''2.0.6'',''2.0.7'')){Invoke-Button $choice ''Download & Install'' -Visible -WaitSeconds 10}'
Replace-Exact '    Save-Screenshot (Find-Dialog ''Downloading Eye Break Reminder'' $appProcess.Id 30) ''signed-update-progress.png''' @'
    $progress = Find-Dialog 'Downloading Eye Break Reminder' $appProcess.Id 30
    Save-Screenshot $progress 'signed-update-progress.png'
    if($ExpectedSuccessorVersion -ceq '2.0.7'){
      $bar=[EBR_PROD_UI]::GetDlgItem($progress.Handle,12328)
      $install=[EBR_PROD_UI]::GetDlgItem($progress.Handle,12001)
      Assert ($bar -ne [IntPtr]::Zero -and [EBR_PROD_UI]::IsWindowVisible($bar) -and
        $install -ne [IntPtr]::Zero -and -not [EBR_PROD_UI]::IsWindowEnabled($install)) 'Progress is visible and installation is disabled while downloading'
      1..3 | ForEach-Object { [void][EBR_PROD_UI]::PostMessageW($about.Handle,0x111,[IntPtr]160,[IntPtr]::Zero) }
      $positions=@(1..6 | ForEach-Object {
        $windows=@([EBR_PROD_UI]::Windows($appProcess.Id) | Where-Object {[EBR_PROD_UI]::Title($_) -ceq 'Eye Break Reminder Update'})
        if($windows.Count -ne 1 -or $windows[0] -ne $progress.Handle){throw 'Download presented a duplicate updater modal.'}
        [int][EBR_PROD_UI]::SendMessageW($bar,0x408,[IntPtr]::Zero,[IntPtr]::Zero)
        Start-Sleep -Milliseconds 230
      })
      $monotonic=$true
      for($index=1;$index -lt $positions.Count;$index++){if($positions[$index] -lt $positions[$index-1]){$monotonic=$false}}
      Assert ($monotonic -and $positions[-1] -gt $positions[0]) 'The same download modal advances monotonically after repeated checks' $positions
    }
'@
Replace-Exact '    Save-Screenshot $ready ''signed-update-ready.png''' @'
    Save-Screenshot $ready 'signed-update-ready.png'
    if($ExpectedSuccessorVersion -ceq '2.0.7'){
      $accept=[EBR_PROD_UI]::GetDlgItem($ready.Handle,12001)
      Assert ($ready.Handle -eq $progress.Handle -and [EBR_PROD_UI]::ChildFits($ready.Handle,12001) -and
        [EBR_PROD_UI]::IsWindowEnabled($accept) -and -not $appProcess.HasExited -and
        (Get-FileHash -LiteralPath $installedExe).Hash -ieq $ExpectedBaselineExecutableSHA256) 'Verified payload still requires explicit consent and leaves the predecessor installed'
    }
'@
$start=$text.IndexOf('    $samples = @(for ($i = 0; $i -lt 6;')
$end=$text.IndexOf('    if ($ExpectedSuccessorVersion -in @(', $start)
if($start -lt 0 -or $end -le $start){throw 'Missing optional resource smoke anchors'}
$nl=[string][char]10
$text=$text.Substring(0,$start)+'    if($ExpectedSuccessorVersion -cne ''2.0.7''){'+$nl+
    $text.Substring($start,$end-$start)+'    }'+$nl+$text.Substring($end)
[IO.File]::WriteAllText($test,$text,[Text.UTF8Encoding]::new($false))
$body=[IO.File]::ReadAllText($feed)
$notes=@'
    if version == "v2.0.7":
        release["body"] = (
            "This version-only maintenance release is intended to verify the automatic updater "
            "improvements introduced in v2.0.6. There are no functional changes."
            + "".join(f"\n\nIsolated scrolling fixture paragraph {i}." for i in range(1, 20))
        )
'@
$marker='    encoded_release = json.dumps(release, separators=(",", ":")).encode("utf-8")'
if(!$body.Contains($marker)){throw 'Missing controlled feed release body anchor'}
$body=$body.Replace($marker,$notes+$nl+$marker).Replace('payload_delay=0.12 if args.manifest else 0,','payload_delay=0.30 if args.version == "v2.0.7" else (0.12 if args.manifest else 0),')
[IO.File]::WriteAllText($feed,$body,[Text.UTF8Encoding]::new($false))
