function Invoke-KitProblemReport {
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    Set-KitLauncherProfile 'original' 'dx9'
    $assembly = Join-Path (Split-Path $exe) 'CoD2Unbound.Windows.dll'
    $expectedVersion = (Get-Item -LiteralPath $assembly).VersionInfo.ProductVersion
    $failures = @()

    foreach ($route in 'help','settings') {
        $evidence = New-Folder (Join-Path $Results $route)
        $run = Start-KitDesktopLauncher $exe 'dark'
        $main = [IntPtr]::Zero
        try {
            $main = Get-KitLauncherWindow $run.Process
            Wait-KitHome $main
            Focus-KitPictureWindow $main $run.Process.Id
            $owner = $main
            if ($route -eq 'settings') {
                $owner = Open-KitSettings $main
                Invoke-KitControl (Find-KitControl $owner 'Panes') 'About' -Name
                Invoke-KitControl $owner 'SettingsReportProblem'
            } else {
                [KitDesktop]::Tap(112)
                Invoke-KitControl $main ('Report a Problem' + [char]0x2026) -Name
            }

            $observed = Wait-KitCondition {
                foreach ($window in [KitDesktop]::VisibleProcessWindows($run.Process.Id)) {
                    $copy = Find-KitControl $window 'ProblemReportCopyDetails' -AllowOffscreen
                    if ($copy) { return $window }
                }
            } 10 'the report on any launcher window'
            $front = [KitDesktop]::GetForegroundWindow()
            "Expected=$owner Observed=$observed Foreground=$front Main=$main" |
                Set-Content -LiteralPath (Join-Path $evidence 'report-owner.txt')
            if ($observed -ne $owner -or $front -ne $owner) {
                throw 'The problem report did not open in front on the window that requested it.'
            }

            Save-KitWindow $owner (Join-Path $evidence 'report.png')
            $details = Find-KitControl $owner 'Details that go in the report' -Name -AllowOffscreen
            $text = $null
            if ($details -and $details.TryGetCurrentPattern([Windows.Automation.TextPattern]::Pattern,[ref]$text) -and
                $text.DocumentRange.GetText(16384) -notlike "CoD2 Unbound $expectedVersion*") {
                throw 'The problem-report version differs from the installed launcher.'
            }
        } catch {
            $failures += "${route}: $($_.Exception.Message)"
        } finally {
            # MainWindowHandle can change once a second window or a picker opens.
            # Target the saved main handle and leave the report open for the close.
            [KitDesktop]::CloseOwnedWindow($main)
            $exit = Complete-KitProcess $run $evidence 12
            if ($exit.TimedOut -or $exit.ExitCode -ne 0) {
                $failures += "${route}: the launcher did not close cleanly with the report open."
            }
        }
    }
    if ($failures.Count) { throw ($failures -join ' ') }
}

function Invoke-KitCloseDialogs {
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $originalHome = $LauncherHome
    $failures = @()
    foreach ($case in 'settings-question','main-question','settings-picker','main-picker','update-check') {
        $evidence = New-Folder (Join-Path $Results $case)
        $LauncherHome = New-KitLauncherTestHome $originalHome (New-Folder (Join-Path $Private $case))
        Set-KitLauncherProfile 'original' 'dx9'
        $run = $feed = $null
        $main = [IntPtr]::Zero
        try {
            $settings = Get-KitLauncherSettings
            if ($case -eq 'update-check') {
                $feed = Start-KitCloseFeed $Private $evidence (Get-KitUpdateTrust).Setup 'NoticeGate'
                $settings.COD2_UNBOUND_TEST_UPDATE_ORIGIN = $feed.Origin
            }
            $run = Start-KitDesktopLauncher $exe 'dark' $settings
            $main = Get-KitLauncherWindow $run.Process
            Wait-KitHome $main
            Focus-KitPictureWindow $main $run.Process.Id
            $owner = $main
            $button = ''
            $picker = [IntPtr]::Zero
            switch ($case) {
                'settings-question' {
                    $owner = Open-KitSettings $main
                    Invoke-KitControl (Find-KitControl $owner 'Panes') 'Advanced' -Name
                    Invoke-KitControl $owner ('Reset Settings' + [char]0x2026) -Name -AllowOffscreen
                    $button = 'Cancel'
                }
                'main-question' {
                    Invoke-KitControl $main 'ConfigsItem'
                    Invoke-KitControl $main 'ConfigsLoadout-kit'
                    Invoke-KitControl $main 'Expert' -Name
                    Invoke-KitControl $main ('Loadout as text' + [char]0x2026) -Name
                    $edit = Wait-KitCondition {
                        Get-KitControls $main 'Loadout as text' -Name -AllowOffscreen | Where-Object {
                            $_.Current.ControlType -eq [Windows.Automation.ControlType]::Edit
                        } | Select-Object -First 1
                    } 8 'the text editor'
                    $edit.SetFocus()
                    [KitDesktop]::Chord(17,35)
                    [KitDesktop]::Tap(13)
                    [KitDesktop]::Tap(65)
                    Invoke-KitControl $main 'Show controls' -Name
                    $button = 'Keep Editing'
                    Wait-KitCondition { Find-KitControl $main 'Discard Edits' -Name } 8 'the discard choice' | Out-Null
                }
                'settings-picker' {
                    $owner = Open-KitSettings $main
                    Invoke-KitControl (Find-KitControl $owner 'Panes') 'Game Data' -Name
                    Invoke-KitControl $owner ('Change' + [char]0x2026) -Name
                }
                'main-picker' { [KitDesktop]::Chord(17,79) }
                'update-check' {
                    $owner = Open-KitSettings $main
                    Invoke-KitControl (Find-KitControl $owner 'Panes') 'Updates' -Name
                    Invoke-KitControl $owner 'UpdateCheck'
                    Wait-KitCondition { Test-Path -LiteralPath "$($feed.Gate).request" } 8 'the held update check' | Out-Null
                }
            }
            if ($button) {
                Wait-KitCondition { Find-KitControl $owner $button -Name } 8 "the $button choice" | Out-Null
                [KitDesktop]::CloseOwnedWindow($main)
                $trace = $run.LauncherTrace
                Wait-KitCondition {
                    Select-String -LiteralPath $trace -SimpleMatch 'close refused for sheet' -Quiet
                } 6 'a close refusal in the launcher trace' | Out-Null
                Wait-KitCondition {
                    [KitDesktop]::GetForegroundWindow() -eq $owner -and (Find-KitControl $owner $button -Name)
                } 6 'the still visible decision and its focused window' | Out-Null
                Save-KitWindow $owner (Join-Path $evidence 'close-refused.png')
            } elseif ($case -like '*-picker') {
                $picker = Wait-KitCondition {
                    $front = [KitDesktop]::GetForegroundWindow()
                    if ([KitDesktop]::IsOwnedWindow($front,$owner) -and ![KitDesktop]::SecurityPrompt()) { $front }
                } 10 'the native picker owned by the requesting window'
                [KitDesktop]::CloseOwnedWindow($main)
                Wait-KitCondition {
                    if ($run.Process.HasExited) { throw 'The launcher exited with a native picker open.' }
                    [KitDesktop]::GetForegroundWindow() -eq $picker -and
                        (Select-String -LiteralPath $run.LauncherTrace -SimpleMatch 'close refused for native modal' -Quiet)
                } 6 'the same native picker in front after the close refusal' | Out-Null
                # A native picker can show folders from the interactive user's profile.
                "Picker=$picker Owner=$owner Foreground=$([KitDesktop]::GetForegroundWindow())" |
                    Set-Content -LiteralPath (Join-Path $evidence 'picker-owner.txt')
            } else {
                Save-KitWindow $owner (Join-Path $evidence 'checking.png')
                $closingRun = $run
                $run = $null
                Complete-KitSingleClose $closingRun $main $evidence $case 'update operation settled cancelled=True' | Out-Null
                continue
            }
            $requests = @(Select-String -LiteralPath $run.LauncherTrace -SimpleMatch 'launcher close requested')
            if ($requests.Count -ne 1 -or $run.Process.HasExited) {
                throw 'The launcher did not keep the modal open after exactly one close request.'
            }
            'One close request. The modal stayed in front and the launcher remained open.' |
                Set-Content -LiteralPath (Join-Path $evidence 'result.txt')
        } catch {
            $failures += "${case}: $($_.Exception.Message)"
        } finally {
            if ($run) {
                # Retire the isolated test process without submitting another close.
                if (!$run.Process.HasExited) { $run.Process.Kill() }
                [void](Complete-KitProcess $run $evidence 5)
            }
            if ($feed) { Stop-KitCloseFeed $feed }
        }
    }
    if ($failures.Count) { throw ($failures -join ' ') }
}

function Start-KitCloseFeed([string]$Folder, [string]$Evidence, [IO.FileInfo]$Setup, [string]$GateOption) {
    $folder = New-Folder (Join-Path $Folder 'update-feed')
    $ready = Join-Path $folder 'port'
    $gate = Join-Path $folder 'response-gate'
    $powershell = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
    $server = Join-Path $Kit 'Local-Update-Feed.ps1'
    $arguments = '-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "{0}" -Setup "{1}" -Ready "{2}" -NoticeVersion 0.5.19005 -{3} "{4}"' -f $server,$Setup.FullName,$ready,$GateOption,$gate
    $run = Start-KitProcess $powershell $arguments $folder -NoWindow
    $feed = [pscustomobject]@{ Run=$run; Gate=$gate; Evidence=(New-Folder (Join-Path $Evidence 'update-feed')); Origin='' }
    try {
        $port = Wait-KitCondition {
            if ($run.Process.HasExited) { throw 'The offline update feed exited.' }
            if (Test-Path -LiteralPath $ready) { [IO.File]::ReadAllText($ready) }
        } 12 'the offline update feed'
        $feed.Origin = "http://127.0.0.1:$port/"
        $feed
    } catch {
        Stop-KitCloseFeed $feed
        throw
    }
}

function Stop-KitCloseFeed($Feed) {
    if (!$Feed.Run.Process.HasExited) { $Feed.Run.Process.Kill() }
    [void](Complete-KitProcess $Feed.Run $Feed.Evidence 6)
}

function Assert-KitApprovalCheck($Feed, $Run) {
    $settled = " $($Run.Process.Id) update operation settled"
    if ($Run.Process.HasExited -or $Feed.Run.Process.HasExited -or
        !(Test-Path -LiteralPath "$($Feed.Gate).request") -or (Test-Path -LiteralPath $Feed.Gate) -or
        (Select-String -LiteralPath $Run.LauncherTrace -SimpleMatch $settled -Quiet)) {
        throw 'The update response was no longer held when checking the approval.'
    }
}

function Wait-KitApprovalCheck($Feed, $Run, [switch]$Automatic) {
    Wait-KitCondition { Test-Path -LiteralPath "$($Feed.Gate).request" } 18 'the held update response' | Out-Null
    $started = " $($Run.Process.Id) update operation started install=False automatic=$($Automatic.IsPresent)"
    if (!(Select-String -LiteralPath $Run.LauncherTrace -SimpleMatch $started -Quiet)) {
        throw 'The launcher did not start the expected update check.'
    }
    Assert-KitApprovalCheck $Feed $Run
}

function Complete-KitSingleClose($Run, [IntPtr]$Window, [string]$Evidence, [string]$Case, [string]$Cancelled) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    [KitDesktop]::CloseOwnedWindow($Window)
    [void]$Run.Process.WaitForExit(4000)
    $timer.Stop()
    $exit = Complete-KitProcess $Run $Evidence 0
    $trace = Join-Path $Evidence 'startup-timing.log'
    $requests = @(Select-String -LiteralPath $trace -SimpleMatch 'launcher close requested')
    $settled = Select-String -LiteralPath $trace -SimpleMatch $Cancelled | Select-Object -First 1
    $commit = Select-String -LiteralPath $trace -SimpleMatch 'launcher close committed' | Select-Object -First 1
    $passed = !$exit.TimedOut -and $exit.ExitCode -eq 0 -and $requests.Count -eq 1 -and
        $settled -and $commit -and $requests[0].LineNumber -lt $settled.LineNumber -and $settled.LineNumber -lt $commit.LineNumber
    [pscustomobject]@{ Case=$Case; Milliseconds=$timer.ElapsedMilliseconds; ExitCode=$exit.ExitCode
        TimedOut=$exit.TimedOut; Requests=$requests.Count; Cancelled=[bool]$settled; Passed=[bool]$passed } |
        Export-Csv -LiteralPath (Join-Path $Results 'close-trials.csv') -Append -NoTypeInformation
    if (!$passed) { throw "$Case did not cancel the held operation and exit on its one close request." }
}

function Invoke-KitCloseWhileBusy {
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $originalHome = $LauncherHome
    $setup = (Get-KitUpdateTrust).Setup
    $failures = @()
    $cases = @(1..20 | ForEach-Object { "refresh-$_", "automatic-check-$_" })
    $cases += 'row-refresh','update-download'
    foreach ($case in $cases) {
        $evidence = New-Folder (Join-Path $Results $case)
        $folder = New-Folder (Join-Path $Private $case)
        $LauncherHome = New-KitLauncherTestHome $originalHome $folder
        Set-KitLauncherProfile 'original' 'dx9'
        $run = $feed = $listener = $null
        try {
            $settings = Get-KitLauncherSettings
            if ($case -like '*refresh*') {
                $listener = [Net.Sockets.UdpClient]::new([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
                $port = $listener.Client.LocalEndPoint.Port
                if ($case -eq 'row-refresh') {
                    $endpoint = "127.0.0.1:$port"
                    @{ cache=@(@{address=$endpoint; ping=0; players=@()
                        fields=@{hostname='Offline close test';mapname='mp_toujane';protocol='118'}}) } |
                        ConvertTo-Json -Depth 5 -Compress |
                        Set-Content -LiteralPath (Join-Path $LauncherHome 'launcher\launcher-library.json') -Encoding ASCII
                    $settings.COD2_UNBOUND_TEST_NAVIGATION_HOLD = '1'
                } else { $settings.COD2_UNBOUND_TEST_MASTER_PORT = [string]$port }
            } else {
                $gateOption = if ($case -eq 'update-download') { 'DownloadGate' } else { 'NoticeGate' }
                $feed = Start-KitCloseFeed $folder $evidence $setup $gateOption
                $settings.COD2_UNBOUND_TEST_UPDATE_ORIGIN = $feed.Origin
            }
            $run = Start-KitDesktopLauncher $exe 'dark' $settings
            $main = Get-KitLauncherWindow $run.Process
            Wait-KitHome $main
            if ($listener) {
                Invoke-KitControl $main 'ServersItem'
                if ($case -eq 'row-refresh') {
                    $listItem = [Windows.Automation.PropertyCondition]::new(
                        [Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ListItem)
                    $row = Wait-KitCondition {
                        $list = Find-KitControl $main 'ServerList'
                        if ($list) {
                            $list.FindAll([Windows.Automation.TreeScope]::Descendants,$listItem) |
                                Where-Object { $_.Current.Name -like 'Offline close test*' -and !$_.Current.IsOffscreen } |
                                Select-Object -First 1
                        }
                    } 8 'the offline server row'
                    Focus-KitPictureWindow $main $run.Process.Id
                    $row.SetFocus()
                    [KitDesktop]::Chord(16,121)
                    Invoke-KitControl $main 'Refresh This Server' -Name
                    $cancelled = 'server row refresh cancelled'
                } else {
                    Start-KitPublicRefresh $main
                    $cancelled = 'server list refresh settled cancelled=True'
                }
                Wait-KitCondition { $listener.Available -gt 0 } 2 'the loopback master query' | Out-Null
            } else {
                if ($case -eq 'update-download') {
                    $owner = Open-KitSettings $main
                    Invoke-KitControl (Find-KitControl $owner 'Panes') 'Updates' -Name
                    Invoke-KitControl $owner 'UpdateCheck'
                    Wait-KitCondition { Find-KitControl $owner 'UpdateInstall' } 12 'the local update offer' | Out-Null
                    Invoke-KitControl $owner 'UpdateInstall'
                }
                Wait-KitCondition { Test-Path -LiteralPath "$($feed.Gate).request" } 18 'the held HTTP response' | Out-Null
                if ($case -eq 'update-download') {
                    Save-KitWindow $owner (Join-Path $evidence 'downloading.png')
                } elseif (!(Select-String -LiteralPath $run.LauncherTrace -SimpleMatch 'update operation started install=False automatic=True' -Quiet)) {
                    throw 'The held check did not come from the automatic startup check.'
                }
                $cancelled = 'update operation settled cancelled=True'
            }
            $closingRun = $run
            $run = $null
            Complete-KitSingleClose $closingRun $main $evidence $case $cancelled
            if ($case -eq 'update-download') {
                $staging = Join-Path $LauncherHome 'launcher\updates'
                if ((Test-Path -LiteralPath $staging) -and
                    (Get-ChildItem -LiteralPath $staging -Recurse -File | Where-Object Name -Match '\.exe$|^pending\.txt$')) {
                    throw 'The cancelled download left a Setup file or a pending install.'
                }
            }
        } catch {
            $failures += "${case}: $($_.Exception.Message)"
        } finally {
            if ($run) { Stop-KitLauncher $run $evidence }
            if ($feed) { Stop-KitCloseFeed $feed }
            if ($listener) { $listener.Dispose() }
        }
    }
    if ($failures.Count) { throw ($failures -join ' ') }
}
