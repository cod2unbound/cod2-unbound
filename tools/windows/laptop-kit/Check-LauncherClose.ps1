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
                $entry = New-RunContext 'close-update-feed'
                $ready = Join-Path $entry.Folder 'port'
                $gate = Join-Path $entry.Folder 'release-gate'
                $setup = (Get-KitUpdateTrust).Setup
                $powershell = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
                $server = Join-Path $Kit 'Local-Update-Feed.ps1'
                $arguments = '-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "{0}" -Setup "{1}" -Ready "{2}" -NoticeVersion 0.5.19005 -NoticeGate "{3}"' -f $server,$setup.FullName,$ready,$gate
                $feed = Start-KitProcess $powershell $arguments $entry.Folder -NoWindow
                $port = Wait-KitCondition {
                    if ($feed.Process.HasExited) { throw 'The offline update feed exited.' }
                    if (Test-Path -LiteralPath $ready) { [IO.File]::ReadAllText($ready) }
                } 12 'the offline update feed'
                $settings.COD2_UNBOUND_TEST_UPDATE_ORIGIN = "http://127.0.0.1:$port/"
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
                    Wait-KitCondition {
                        Find-KitControl $owner ('Checking for updates' + [char]0x2026) -Name -AllowOffscreen
                    } 8 'the in-progress update check' | Out-Null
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
                Invoke-KitControl $owner $button -Name
                Wait-KitCondition {
                    Select-String -LiteralPath $trace -SimpleMatch 'sheet finished kind=ContentDialog result=None' -Quiet
                } 6 'the cancelled sheet to finish closing' | Out-Null
            } elseif ($case -like '*-picker') {
                $picker = Wait-KitCondition {
                    $front = [KitDesktop]::GetForegroundWindow()
                    if ([KitDesktop]::IsOwnedWindow($front,$owner) -and ![KitDesktop]::SecurityPrompt()) { $front }
                } 10 'the native picker owned by the requesting window'
                [KitDesktop]::CloseOwnedWindow($main)
                Start-Sleep -Milliseconds 400
                if ($run.Process.HasExited -or [KitDesktop]::GetForegroundWindow() -ne $picker) {
                    throw 'The native picker did not stay in front on a close request.'
                }
                Save-KitWindow $picker (Join-Path $evidence 'close-refused.png')
                [KitDesktop]::Tap(27)
                Wait-KitCondition { [KitDesktop]::GetForegroundWindow() -ne $picker } 8 'the native picker to dismiss' | Out-Null
            } else {
                [KitDesktop]::CloseOwnedWindow($main)
                Wait-KitCondition {
                    Find-KitControl $owner 'An update is in progress. Finish or cancel it before closing the launcher.' -Name -AllowOffscreen
                } 8 'the update close refusal in Settings' | Out-Null
                Save-KitWindow $owner (Join-Path $evidence 'close-refused.png')
                [IO.File]::WriteAllText($gate,'continue')
                Wait-KitCondition { Find-KitControl $owner 'UpdateInstall' } 8 'the completed update offer' | Out-Null
            }
            'Refusal visible. The blocking action was answered or completed.' |
                Set-Content -LiteralPath (Join-Path $evidence 'result.txt')
        } catch {
            $failures += "${case}: $($_.Exception.Message)"
        } finally {
            if ($run) {
                [KitDesktop]::CloseOwnedWindow($main)
                $exit = Complete-KitProcess $run $evidence 12
                if ($exit.TimedOut -or $exit.ExitCode -ne 0) { $failures += "${case}: follow-up close failed." }
            }
            if ($feed) {
                if (!$feed.Process.HasExited) { $feed.Process.Kill() }
                [void](Complete-KitProcess $feed $entry.Evidence 6)
            }
        }
    }
    if ($failures.Count) { throw ($failures -join ' ') }
}
