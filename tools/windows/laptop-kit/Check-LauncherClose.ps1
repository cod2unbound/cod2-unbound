function Invoke-KitProblemReport {
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    Set-KitLauncherProfile 'original' 'dx9'
    $expectedVersion = (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion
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
