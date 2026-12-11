function Save-LauncherPicture($Process, [string]$Evidence, [string]$Name) {
    Assert-KitLauncherPictureData $LauncherHome
    $Process.Refresh()
    if ($Process.HasExited -or $Process.MainWindowHandle -eq [IntPtr]::Zero) {
        throw 'The launcher window is no longer open.'
    }
    $window = $Process.MainWindowHandle
    $shell = New-Object -ComObject WScript.Shell
    try { [void]$shell.AppActivate($Process.Id) }
    finally { [void][Runtime.InteropServices.Marshal]::ReleaseComObject($shell) }
    Start-Sleep -Milliseconds 500
    Save-KitWindow $window (Join-Path $Evidence "$Name.png")
    $screen = [KitDesktop]::WindowFacts($window)
    $theme = Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize' -ErrorAction SilentlyContinue
    $highContrast = [Windows.Forms.SystemInformation]::HighContrast
    "$Name $screen; app light=$($theme.AppsUseLightTheme); system light=$($theme.SystemUsesLightTheme); contrast=$highContrast" |
        Add-Content -LiteralPath (Join-Path $Evidence 'display.txt')
    Write-Host "Saved $Name.png ($screen)."
}

function Invoke-LauncherCheck([string]$Root, [string]$StartMenu, [string]$GamePath) {
    Assert-Offline
    Initialize-KitDesktop
    Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
    $entry = New-RunContext 'launcher'
    $exe = Join-Path $Root 'launcher\CoD2Unbound.Windows.exe'
    $link = Join-Path $StartMenu "$FixtureName.lnk"
    if (-not (Test-Path -LiteralPath $link -PathType Leaf)) { throw 'CoD2 Unbound is missing from Start.' }
    $shell = New-Object -ComObject WScript.Shell
    $shortcut = $null
    try {
        $shortcut = $shell.CreateShortcut($link)
        if ($shortcut.TargetPath -ine $exe -or $shortcut.Arguments -or -not (Test-Path -LiteralPath $exe -PathType Leaf)) {
            throw 'The Start shortcut does not point to the installed launcher.'
        }
    } finally {
        if ($shortcut) { [void][Runtime.InteropServices.Marshal]::ReleaseComObject($shortcut) }
        [void][Runtime.InteropServices.Marshal]::ReleaseComObject($shell)
    }
    $homePath = New-Folder (Join-Path $entry.Folder 'game')
    $LauncherHome = $homePath
    $settings = New-Folder (Join-Path $homePath 'launcher')
    $setupRoot = Initialize-KitLauncherPictureData $homePath 'yours-found'
    $setupGame = Get-KitSetupGamePath $setupRoot
    # Keep both engines on loopback, just as the kit's portable runs do.
    @{ advanced = "net_ip 127.0.0.1`nnet_noipx 1"; introFilmsPlayed = $false } | ConvertTo-Json |
        Set-Content -LiteralPath (Join-Path $settings 'launcher-settings.json') -Encoding ASCII
    $releases = Join-Path $entry.Folder 'releases.json'
    '[]' | Set-Content -LiteralPath $releases -Encoding ASCII
    $launcherSettings = @{
        COD2_UNBOUND_TEST_HOME = $homePath
        COD2_UNBOUND_TEST_MASTER_PORT = '9'
        COD2_UNBOUND_TEST_RELEASES = $releases
        COD2_UNBOUND_TEST_CONFIG_DIRECTORY = Join-Path $Kit 'launcher-fixtures\directory.json'
    }
    $run = Start-KitProcess $exe '' $homePath $launcherSettings
    $process = $run.Process
    $failure = $null
    try {
        $deadline = (Get-Date).AddSeconds(60)
        do {
            Start-Sleep -Milliseconds 400
            $process.Refresh()
        } until ($process.HasExited -or $process.MainWindowHandle -ne [IntPtr]::Zero -or (Get-Date) -ge $deadline)
        if ($process.HasExited -or $process.MainWindowHandle -eq [IntPtr]::Zero) {
            throw 'The installed launcher did not open a window.'
        }
        Start-Sleep -Seconds 2
        Save-LauncherPicture $process $entry.Evidence '01-setup'
        Write-Host "Keep the made-up game folder selected in Setup: $setupGame"
        Write-Host 'Use only the made-up fixture files and profiles during the picture check.'
        Write-Host 'On the CD key page enter the sample key 000000000000000086D3. Finish Setup and open Home.'
        [void](Read-Host 'When Home is open, maximize it, then switch back to PowerShell and press Enter')
        Assert-KitLauncherPictureData $homePath $setupRoot
        if (-not (Test-Path -LiteralPath (Join-Path $settings '.launcher-setup-complete') -PathType Leaf)) {
            throw 'The launcher did not finish Setup with the made-up game folder.'
        }
        Save-LauncherPicture $process $entry.Evidence '02-home-native'
        Open-KitAssociation (Join-Path $Kit 'Sample config.cfg') 'CoD2UnboundTest.Config' $exe $launcherSettings
        $window = [Windows.Automation.AutomationElement]::FromHandle($process.MainWindowHandle)
        $review = New-Object Windows.Automation.PropertyCondition ([Windows.Automation.AutomationElement]::NameProperty), 'Review import'
        if (-not $window.FindFirst([Windows.Automation.TreeScope]::Descendants, $review)) {
            throw 'The sample config did not open Review import in the launcher window already running.'
        }
        Save-LauncherPicture $process $entry.Evidence '02b-sample-config'
        [void](Read-Host 'Cancel the import review in the launcher and press Enter here')
        $loadouts = Join-Path $homePath 'main\players'
        $beforeSetupLink = (Get-TreeHashes $loadouts) -join "`n"
        Open-KitAssociation 'cod2unbound-test://setup/sample' 'cod2unbound-test' $exe $launcherSettings
        $deadline = (Get-Date).AddSeconds(20)
        $detail = New-Object Windows.Automation.PropertyCondition ([Windows.Automation.AutomationElement]::NameProperty), 'Try this setup'
        do {
            Start-Sleep -Milliseconds 250
            $setupPage = $window.FindFirst([Windows.Automation.TreeScope]::Descendants, $detail)
        } until ($setupPage -or (Get-Date) -ge $deadline)
        if (-not $setupPage -or $beforeSetupLink -ne ((Get-TreeHashes $loadouts) -join "`n")) {
            throw 'The setup link did not open the setup in the existing window without changing a loadout.'
        }
        Save-LauncherPicture $process $entry.Evidence '02c-setup-link'
        [void](Read-Host 'Return to Home in the launcher and then press Enter here')
        if (Confirm-Step 'If 1440 x 900 is offered, select it in Windows Display settings, then come back here') {
            Save-LauncherPicture $process $entry.Evidence '03-home-1440x900'
        } else {
            '1440x900 skipped or unavailable.' | Add-Content -LiteralPath (Join-Path $entry.Evidence 'display.txt')
        }
        foreach ($mode in 'light', 'dark', 'high contrast') {
            [void](Read-Host "Restore your usual resolution and select $mode in Windows Settings. Press Enter to picture Home")
            Save-LauncherPicture $process $entry.Evidence "home-$($mode.Replace(' ', '-'))"
        }
        Write-Host 'Restore your usual Windows appearance. In the launcher go to Settings to choose each game version, then return to Home and select Launch.'
        if (-not $process.CloseMainWindow() -or -not $process.WaitForExit(12000) -or $process.ExitCode -ne 0) {
            throw 'Close the fixture launcher before testing the game menu.'
        }
        [IO.File]::WriteAllText((Join-Path $settings 'data-path.txt'), $GamePath)
        $run = Start-KitProcess $exe '' $homePath $launcherSettings
        $process = $run.Process
        $notes = Join-Path $entry.Evidence 'what-you-saw.txt'
        foreach ($edition in 'Original 1.3', 'CoD2x') {
            $observed = Read-Host "Open $edition from Home, wait for its game menu, then quit the game. Did it open?"
            "$edition opened? $observed" | Add-Content -LiteralPath $notes
        }
        $windowStyle = if ((Get-KitWindowsVersion).Family -eq 'Windows 10') {
            'Did you see a solid background and Jump to in the tall title bar or just below the standard title bar?'
        } else {
            'Could you see the Mica background?'
        }
        foreach ($question in $windowStyle, 'Did the Home title look like stencil lettering?', 'Does anything look wrong or unlike Windows?') {
            $observed = Read-Host $question
            "$question $observed" | Add-Content -LiteralPath $notes
        }
    } catch {
        $failure = $_
    } finally {
        if (-not $process.HasExited) { [void]$process.CloseMainWindow() }
        $closed = Complete-KitProcess $run $entry.Evidence 20
        $logs = Join-Path $homePath 'launcher\logs'
        if (Test-Path -LiteralPath $logs) {
            foreach ($log in Get-ChildItem -LiteralPath $logs -Filter '*.log' -File) {
                Save-Text $log.FullName (Join-Path $entry.Evidence $log.Name)
            }
        }
    }
    if ($failure) { throw $failure }
    if ($closed.TimedOut -or $closed.ExitCode -ne 0) { throw 'The launcher did not close cleanly.' }
}
