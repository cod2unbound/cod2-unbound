function Get-KitLauncherWindow($Process) {
    Wait-KitCondition {
        $Process.Refresh()
        if ($Process.HasExited) { throw "The launcher closed with exit code $($Process.ExitCode)." }
        if ($Process.MainWindowHandle -ne [IntPtr]::Zero) { $Process.MainWindowHandle }
    } 55 'the launcher window'
}

function Get-KitControls($Window, [string]$Value, [switch]$Name, [switch]$AllowOffscreen, [switch]$AllowDisabled) {
    $root = if ($Window -is [Windows.Automation.AutomationElement]) { $Window }
        else { [Windows.Automation.AutomationElement]::FromHandle($Window) }
    $property = if ($Name) { [Windows.Automation.AutomationElement]::NameProperty }
        else { [Windows.Automation.AutomationElement]::AutomationIdProperty }
    $condition = [Windows.Automation.PropertyCondition]::new($property, $Value)
    $scope = [Windows.Automation.TreeScope]::Descendants
    foreach ($control in $root.FindAll($scope, $condition)) {
        if (($AllowDisabled -or $control.Current.IsEnabled) -and ($AllowOffscreen -or -not $control.Current.IsOffscreen)) {
            $control
        }
    }
}

function Find-KitControl($Window, [string]$Value, [switch]$Name, [switch]$AllowOffscreen, [switch]$AllowDisabled) {
    Get-KitControls $Window $Value -Name:$Name -AllowOffscreen:$AllowOffscreen -AllowDisabled:$AllowDisabled |
        Select-Object -First 1
}

function Get-KitAutomationText($Control) {
    $pattern = $null
    if ($Control.TryGetCurrentPattern([Windows.Automation.TextPattern]::Pattern, [ref]$pattern)) {
        $text = $pattern.DocumentRange.GetText(-1)
        if ($text) { return $text }
    }
    if ($Control.TryGetCurrentPattern([Windows.Automation.ValuePattern]::Pattern, [ref]$pattern)) {
        return $pattern.Current.Value
    }
    $Control.Current.Name
}

function Invoke-KitControl($Window, [string]$Value, [switch]$Name, [switch]$AllowOffscreen) {
    if ($Value -match '^(?:Use key from disc install|UseDiscKey|ImportInstall|Import.*(?:install|disc|retail)|From your Call of Duty 2 install)') {
        throw [ArgumentException]::new('Retail action is forbidden during kit automation.')
    }
    if ($Value -match '^(?:Set Up Again|SetUpAgain)(?:\u2026|\.\.\.)?$') {
        Assert-KitLauncherPictureData $LauncherHome
    }
    $action = Wait-KitCondition {
        foreach ($control in Get-KitControls $Window $Value -Name:$Name -AllowOffscreen:$AllowOffscreen) {
            foreach ($pattern in [Windows.Automation.InvokePattern]::Pattern, [Windows.Automation.SelectionItemPattern]::Pattern) {
                $candidate = $null
                if ($control.TryGetCurrentPattern($pattern, [ref]$candidate)) { return $candidate }
            }
        }
    } 12 "an action for launcher control $Value"
    if ($action -is [Windows.Automation.InvokePattern]) { $action.Invoke() } else { $action.Select() }
}

function Wait-KitHome([IntPtr]$Window) {
    Wait-KitCondition { Find-KitControl $Window 'FindServerButton' -AllowOffscreen } 45 'Home to open' | Out-Null
}

function Open-KitGameMenu([IntPtr]$Window, [switch]$UseJump, [switch]$UseShortcut) {
    Wait-KitHome $Window
    if ($UseJump) {
        (Open-KitJump $Window 'launch' 'Launch').Invoke()
        'Jump to > Launch' | Set-Content -LiteralPath (Join-Path $Results 'game-menu-route.txt')
    } elseif ($UseShortcut) {
        Focus-KitWindow $Window
        [KitDesktop]::Chord(17, 13)
        'Ctrl+Enter' | Set-Content -LiteralPath (Join-Path $Results 'game-menu-route.txt')
    } else {
        Invoke-KitControl $Window 'LaunchButton'
        'Home Launch button' | Set-Content -LiteralPath (Join-Path $Results 'game-menu-route.txt')
    }
}

function Open-KitConnect([IntPtr]$Window) {
    Focus-KitWindow $Window
    [KitDesktop]::Chord(17, 76)
    Wait-KitCondition { Find-KitControl $Window 'AddressBox' } 12 'the Connect to Address sheet' | Out-Null
}

function Open-KitJump([IntPtr]$Window, [string]$Query, [string]$Result) {
    Focus-KitWindow $Window
    [KitDesktop]::Chord(17, 75)
    Set-KitEdit $Window 'JumpBox' $Query
    Get-KitJumpAction $Window $Result
}

function Get-KitJumpAction([IntPtr]$Window, [string]$Result) {
    Wait-KitCondition {
        $list = Find-KitControl $Window 'JumpList'
        if ($list) {
            $pattern = $list.GetCurrentPattern([Windows.Automation.SelectionPattern]::Pattern)
            $selected = @($pattern.Current.GetSelection() | Where-Object { $_.Current.Name -eq $Result })
            if (!$selected.Count) {
                # Results are grouped Settings before Actions, so a query can select a setting first ("launch"
                # selects Settings > Advanced > Launch options). Move the selection to the named result, as Down does.
                foreach ($row in Get-KitControls $list $Result -Name) {
                    $item = $null
                    if ($row.TryGetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern, [ref]$item)) {
                        $item.Select()
                        break
                    }
                }
                return
            }
            foreach ($row in $selected) {
                foreach ($control in Get-KitControls $row $Result -Name) {
                    $action = $null
                    if ($control.TryGetCurrentPattern([Windows.Automation.InvokePattern]::Pattern, [ref]$action)) {
                        return $action
                    }
                }
            }
        }
    } 12 "the action in the selected Jump result $Result"
}

function Open-KitSettings([IntPtr]$Window) {
    Invoke-KitControl $Window 'SettingsItem'
    $owner = [KitDesktop]::WindowPid($Window)
    Wait-KitCondition {
        foreach ($handle in [KitDesktop]::VisibleProcessWindows($owner)) {
            if ($handle -ne $Window -and (Find-KitControl $handle 'Panes')) { return $handle }
        }
    } 12 'the separate Settings window'
}

function Complete-KitLauncherSetup([IntPtr]$Window, [string]$Evidence, [uint32]$Owner, [switch]$SkipKey) {
    $complete = Join-Path $LauncherHome 'launcher\.launcher-setup-complete'
    if (Test-Path -LiteralPath $complete) { return }
    Assert-KitLauncherPictureData $LauncherHome
    foreach ($step in 'welcome','game-data','key','personalize','crash','usage','ready') {
        switch ($step) {
            'key' {
                Wait-KitCondition {
                    (Find-KitControl $Window 'CD key' -Name) -or
                    (Find-KitControl $Window ('Replace' + [char]0x2026) -Name)
                } 12 'the CD key page'
                $box = Find-KitControl $Window 'CD key' -Name
                $keyAction = 'SetupNext'
                if ($box -and $SkipKey) {
                    $keyAction = 'SetupAlternate'
                    Wait-KitCondition { Find-KitControl $Window 'SetupAlternate' } 12 'Skip for Now on the CD key step' | Out-Null
                } elseif ($box) {
                    Focus-KitPictureWindow $Window $Owner
                    $box.SetFocus()
                    [Windows.Forms.SendKeys]::SendWait('000000000000000086D3')
                }
                Focus-KitPictureWindow $Window $Owner
                Save-KitWindow $Window (Join-Path $Evidence 'setup-key.png')
                Invoke-KitControl $Window $keyAction
            }
            'personalize' {
                Wait-KitCondition {
                    (Find-KitControl $Window 'SetupConfigDefaults' -AllowOffscreen) -and
                        (Find-KitControl $Window 'SetupConfigCustom' -AllowOffscreen)
                } 12 'personalization choices' | Out-Null
                Focus-KitPictureWindow $Window $Owner
                Save-KitWindow $Window (Join-Path $Evidence 'setup-personalize-fixture.png')
                Invoke-KitControl $Window 'SetupAlternate'
            }
            { $_ -in 'usage','crash' } {
                Wait-KitCondition { Find-KitControl $Window 'DeclineReport' } 12 'the reporting choice' | Out-Null
                Focus-KitPictureWindow $Window $Owner
                Save-KitWindow $Window (Join-Path $Evidence "setup-$step.png")
                Invoke-KitControl $Window 'DeclineReport'
            }
            default {
                Wait-KitCondition { Find-KitControl $Window 'SetupNext' } 12 'Setup Continue' | Out-Null
                Focus-KitPictureWindow $Window $Owner
                Save-KitWindow $Window (Join-Path $Evidence "setup-$step.png")
                Invoke-KitControl $Window 'SetupNext'
            }
        }
        Start-Sleep -Milliseconds 550
    }
    Wait-KitCondition { Test-Path -LiteralPath $complete } 15 'setup completion' | Out-Null
}

function Set-KitLauncherProfile([string]$Edition, [string]$Renderer, [string]$Display = 'windowed',
    [string]$Resolution = '800x600', [switch]$GameArchives, [switch]$UseGamePath) {
    $settings = New-Folder (Join-Path $LauncherHome 'launcher')
    if ($UseGamePath) {
        Stop-KitIfNoGame
        Stop-KitIfMissing (Join-Path $settings '.launcher-setup-complete') 'Finish fixture Setup before using licensed game data.'
        [IO.File]::WriteAllText((Join-Path $settings 'data-path.txt'), $GamePath)
    } else {
        [void](Initialize-KitLauncherPictureData $LauncherHome -GameArchives:$GameArchives)
    }
    [IO.File]::WriteAllText((Join-Path $KitProfile 'empty-releases.json'), '[]')
    $mode = if ($Renderer -eq 'dx7') { 'DirectX7' } else { 'Direct3D9' }
    @{
        engine=$Edition; windowsRenderer=$mode; fullscreen=$Display; resolution=$Resolution
        hideWhilePlaying=$false; rawMouse=$true
        advanced="logfile 2`nnet_ip 127.0.0.1`nnet_noipx 1`nnet_lanauthorize 0`ncl_allowDownload 0`nsv_allowDownload 0"
    } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $settings 'launcher-settings.json') -Encoding Ascii
    $activeProfile = Join-Path $LauncherHome 'main\players\active.txt'
    if (-not (Test-Path -LiteralPath $activeProfile)) {
        New-TestProfile $LauncherHome
    } elseif (Test-KitOfflineArmRehearsal) {
        # Advanced settings migrate once. A reused loadout supplies startup dvars itself.
        $profile = [IO.File]::ReadAllText($activeProfile).Trim()
        if ($profile -notmatch '\A[A-Za-z0-9][A-Za-z0-9_.-]{0,40}\z') { throw 'The private launcher profile name is invalid.' }
        $config = Join-Path (Split-Path $activeProfile -Parent) "$profile\config_mp.cfg"
        $bind = 'seta net_ip "127.0.0.1"'
        $current = Select-String -LiteralPath $config -Pattern '^\s*seta?\s+net_ip\s' | Select-Object -Last 1
        if (!$current -or $current.Line.Trim() -ine $bind) {
            [IO.File]::AppendAllText($config, "`r`n$bind`r`n", [Text.Encoding]::ASCII)
        }
    }
    $main = New-Folder (Join-Path $LauncherHome 'main')
    @('set developer 0','set logfile 2','set com_introPlayed 1',
        'set g_gametype dm','set r_aaSamples 1','set cl_punkbuster 0','set sv_punkbuster 0') |
        Set-Content -LiteralPath (Join-Path $main 'autoexec.cfg') -Encoding Ascii
}

function New-KitLauncherTestHome([string]$Source, [string]$PrivateRun) {
    $complete = Join-Path $Source 'launcher\.launcher-setup-complete'
    Stop-KitIfMissing $complete 'The launcher setup did not finish.'
    $testHome = Join-Path $PrivateRun 'launcher-profile'
    $settings = New-Folder (Join-Path $testHome 'launcher')
    Copy-Item -LiteralPath $complete -Destination $settings
    $testHome
}

function Stop-KitLauncher($Run, [string]$Evidence, [switch]$RequireCleanExit) {
    if (!$Run.Process.HasExited) { [void]$Run.Process.CloseMainWindow() }
    $exit = Complete-KitProcess $Run $Evidence 12
    $logRoot = Join-Path $LauncherHome 'launcher\logs'
    if (Test-Path -LiteralPath $logRoot) {
        foreach ($file in Get-ChildItem -LiteralPath $logRoot -File -Filter '*.log') {
            Save-Text $file.FullName (Join-Path $Evidence $file.Name)
        }
    }
    if ($RequireCleanExit -and ($exit.TimedOut -or $exit.ExitCode -ne 0)) {
        throw 'The launcher did not close cleanly. See exit.json, stderr.txt and startup-timing.log.'
    }
}

function Invoke-InstalledKitClient([string]$Edition, [string]$Renderer, [switch]$CarentanOnly) {
    Initialize-KitDesktop
    Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
    $exe = Get-KitStartTarget
    Set-KitLauncherProfile $Edition $Renderer -UseGamePath
    $useJump = $Edition -eq 'original' -and $Renderer -eq 'dx7'
    $useShortcut = $Edition -eq 'cod2x' -and $Renderer -eq 'dx9'
    if ($useJump -or $useShortcut) {
        [IO.File]::WriteAllText((Join-Path $LauncherHome 'launcher\launcher-library.json'),
            '{"recent":["127.0.0.1:9"]}')
    }
    $console = Join-Path $LauncherHome 'main\console_mp.log'
    if (Test-Path -LiteralPath $console) { Remove-Item -LiteralPath $console }
    $screens = Join-Path $LauncherHome 'main\screenshots'
    if (Test-Path -LiteralPath $screens) {
        Get-ChildItem -LiteralPath $screens -Filter 'kit-*.jpg' -File | Remove-Item
    }
    $trace = New-KitFrameTrace $Results
    $settings = Get-KitLauncherSettings
    $settings.COD2_FRAME_TRACE_FILE = $trace.Path
    $run = Start-KitProcess $exe '' $LauncherHome $settings
    $game = $null
    $window = [IntPtr]::Zero
    try {
        $launcher = Get-KitLauncherWindow $run.Process
        Complete-KitLauncherSetup $launcher $Results $run.Process.Id
        $binary = Get-Binary $Edition -Root $InstallRoot
        $start = Get-Date
        Open-KitGameMenu $launcher -UseJump:$useJump -UseShortcut:$useShortcut
        $game = Wait-KitCondition {
            Get-Process -Name 'cod2_win32' -ErrorAction SilentlyContinue |
                Where-Object { $_.Path -ieq $binary -and $_.StartTime -ge $start -and $_.SessionId -eq $run.Process.SessionId } |
                Select-Object -First 1
        } 40 'the installed game process'
        $window = Get-KitGameWindow $game
        Invoke-MapPictures $LauncherHome $Results $window $Renderer $trace $game -FromLauncher -CarentanOnly:$CarentanOnly
    } finally {
        if ($game -and -not $game.HasExited) {
            if ($window -ne [IntPtr]::Zero) {
                try { Send-KitCommand $window '/quit' } catch { [void]$game.CloseMainWindow() }
            }
            if (-not $game.WaitForExit(12000)) {
                $game.Kill()
                [void]$game.WaitForExit(5000)
            }
        }
        Save-GameEvidence $LauncherHome $Results
        $adapterLog = Join-Path $Results 'boot-console.txt'
        if (-not (Test-Path -LiteralPath $adapterLog)) { $adapterLog = $console }
        Save-KitFrameTrace $trace $Results $adapterLog
        try { Stop-KitLauncher $run $Results }
        finally { [void](Initialize-KitLauncherPictureData $LauncherHome) }
        [void](Save-KitFirewall 'after-installed-client')
    }
}

function Assert-KitNoConfigurationPrompt($Game) {
    foreach ($handle in [KitDesktop]::VisibleProcessWindows($Game.Id)) {
        if ([KitDesktop]::WindowClass($handle) -ne '#32770') { continue }
        $dialog = [Windows.Automation.AutomationElement]::FromHandle($handle)
        if ($dialog.Current.Name -match 'WIN_CONFIGURE_UPDATED_TITLE|Recommended Settings Updated') {
            throw 'The game displayed the configuration-updated question on first start.'
        }
    }
}

function Invoke-KitFirstResolution {
    Stop-KitIfNoGame
    Initialize-KitDesktop
    Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
    $exe = Get-KitStartTarget
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    $initialResolution = '800x600'
    Set-KitLauncherProfile 'original' 'dx9' 'windowed' $initialResolution -GameArchives
    $receipt = Join-Path $Results 'first-resolution.txt'
    $run = Start-KitProcess $exe '' $LauncherHome (Get-KitLauncherSettings)
    $game = $null
    $window = [IntPtr]::Zero
    try {
        $app = Get-KitLauncherWindow $run.Process
        Wait-KitHome $app
        # Choose the general resolution before an active loadout owns the setting.
        $players = Join-Path $LauncherHome 'main\players'
        Move-Item -LiteralPath (Join-Path $players 'active.txt') -Destination (Join-Path $Private 'preselection-active.txt')
        Move-Item -LiteralPath (Join-Path $players 'kit') -Destination (Join-Path $Private 'preselection-loadout')
        $settingsWindow = Open-KitSettings $app
        try {
            Invoke-KitControl (Find-KitControl $settingsWindow 'Panes') 'Display' -Name
            $picker = Wait-KitCondition {
                Get-KitControls $settingsWindow 'Resolution' -Name -AllowOffscreen |
                    Where-Object { $_.Current.ControlType -eq [Windows.Automation.ControlType]::ComboBox } |
                    Select-Object -First 1
            } 18 'the launcher resolution selector'
            Focus-KitPictureWindow $settingsWindow $run.Process.Id
            $picker.GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern).Expand()
            # WinUI can expose the open menu outside the ComboBox's automation subtree.
            $owner = [Windows.Automation.PropertyCondition]::new(
                [Windows.Automation.AutomationElement]::ProcessIdProperty, $run.Process.Id)
            $kind = [Windows.Automation.PropertyCondition]::new(
                [Windows.Automation.AutomationElement]::ControlTypeProperty, [Windows.Automation.ControlType]::ListItem)
            $resolutionItems = [Windows.Automation.AndCondition]::new($owner, $kind)
            $choice = Wait-KitCondition {
                $options = foreach ($item in [Windows.Automation.AutomationElement]::RootElement.FindAll(
                        [Windows.Automation.TreeScope]::Descendants, $resolutionItems)) {
                    $label = [regex]::Match($item.Current.Name, '^(\d+)\s*[x\u00d7]\s*(\d+)\b')
                    if (-not $item.Current.IsEnabled -or -not $label.Success) { continue }
                    $width = [int]$label.Groups[1].Value
                    $height = [int]$label.Groups[2].Value
                    $mode = "${width}x${height}"
                    if ($mode -eq $initialResolution) { continue }
                    [pscustomobject]@{ Element=$item; Mode=$mode; Width=$width; Height=$height
                        Distance=[Math]::Abs($width - 1280) + [Math]::Abs($height - 720) }
                }
                # Prefer 1280 x 720 when present, otherwise use the closest different mode the launcher offers.
                $options | Sort-Object Distance, Mode | Select-Object -First 1
            } 12 'an available resolution different from the starting mode'
            $chosen = $choice.Mode
            $choice.Element.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
            $settingsPath = Join-Path $LauncherHome 'launcher\launcher-settings.json'
            Wait-KitCondition {
                (Get-Content -LiteralPath $settingsPath -Raw | ConvertFrom-Json).resolution -eq $chosen
            } 12 'the selected resolution to save' | Out-Null
            "Selected $chosen in Settings > Display." | Set-Content -LiteralPath $receipt -Encoding UTF8
            for ($attempt = 1; ; $attempt++) {
                Focus-KitPictureWindow $settingsWindow $run.Process.Id
                try {
                    Save-KitWindow $settingsWindow (Join-Path $Results 'launcher-resolution-selected.png')
                    break
                } catch {
                    if ($attempt -eq 3 -or $_.Exception.GetBaseException().Message -ne
                        'The foreground or window position changed during capture.') { throw }
                    Start-Sleep -Milliseconds 250
                }
            }
        } finally { [KitDesktop]::CloseOwnedWindow($settingsWindow) }
        New-TestProfile $LauncherHome
        $started = Get-Date
        Open-KitGameMenu $app
        $game = Get-KitOwnedGame 'original' $started $run.Process.SessionId
        $log = Join-Path $LauncherHome 'main\console_mp.log'
        Wait-KitCondition {
            Assert-KitNoConfigurationPrompt $game
            if ($game.HasExited) { throw 'Original exited during first start.' }
            (Test-Path -LiteralPath $log) -and (Select-String -LiteralPath $log -SimpleMatch 'Working directory:' -Quiet)
        } 65 'the first startup log' | Out-Null
        foreach ($sample in 1..12) {
            Assert-KitNoConfigurationPrompt $game
            Start-Sleep -Milliseconds 250
        }
        $window = Get-KitGameWindow $game
        Save-KitFrame $window $LauncherHome $Results 'kit-first-resolution'
        Assert-KitNoConfigurationPrompt $game
        $picture = [Drawing.Image]::FromFile((Join-Path $Results 'kit-first-resolution.jpg'))
        try {
            "First engine picture: $($picture.Width)x$($picture.Height)." | Add-Content -LiteralPath $receipt
            if ($picture.Width -ne $choice.Width -or $picture.Height -ne $choice.Height) {
                throw "Original rendered at $($picture.Width)x$($picture.Height) with $chosen requested."
            }
        } finally { $picture.Dispose() }
        'No configuration-updated question appeared during startup or the three-second menu observation.' |
            Add-Content -LiteralPath $receipt
    } finally {
        Stop-KitOwnedGame $game $window
        Save-GameEvidence $LauncherHome $Results
        Stop-KitLauncher $run $Results
    }
}

function Get-KitCrashNotice([IntPtr]$Window) {
    $notice = Find-KitControl $Window 'The game closed unexpectedly. Your settings and loadouts are safe.' -Name
    $button = Find-KitControl $Window 'Show Crash Report' -Name
    if (-not $button) { $button = Find-KitControl $Window 'Show Game Log' -Name }
    [pscustomobject]@{
        Notice = $(if ($notice) { $notice.Current.Name })
        ReportAction = $(if ($button) { $button.Current.Name })
    }
}

function Invoke-KitFaults([ValidateSet('original','cod2x')][string]$Edition = 'original') {
    Stop-KitIfNoGame
    $exe = Get-KitStartTarget
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    Initialize-KitDesktop
    Wait-KitCondition { [KitDesktop]::QuietDesktop(2500) } 30 'a quiet desktop for the freeze check' | Out-Null
    Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
    Set-KitLauncherProfile $Edition 'dx9' -GameArchives
    $settingsPath = Join-Path $LauncherHome 'launcher\launcher-settings.json'
    $settings = Get-Content -LiteralPath $settingsPath -Raw | ConvertFrom-Json
    $settings | Add-Member -NotePropertyName sendCrashReports -NotePropertyValue $true -Force
    $settings | Add-Member -NotePropertyName crashReportsAsked -NotePropertyValue $true -Force
    # The engine registers its developer commands only at startup.
    $settings.advanced += "`ndeveloper 1"
    if ($Edition -eq 'cod2x') {
        $settings.advanced += "`ncom_maxfps 30`nnet_noudp 1"
        $settings | Add-Member -NotePropertyName sendCoD2xReports -NotePropertyValue $false -Force
    }
    $settings | ConvertTo-Json | Set-Content -LiteralPath $settingsPath -Encoding Ascii
    $log = Join-Path $LauncherHome 'main\console_mp.log'
    if (Test-Path -LiteralPath $log) { Remove-Item -LiteralPath $log }
    $entry = New-RunContext 'report-sink'
    $portFile = Join-Path $entry.Folder 'port.txt'
    $ps = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
    $argsText = '-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "{0}" -Ready "{1}"' -f (Join-Path $Kit 'Local-Report.ps1'),$portFile
    $envelope = Join-Path $entry.Evidence 'envelope-fields.json'
    if ($Edition -eq 'cod2x') { $argsText += ' -EnvelopeFields "{0}"' -f $envelope }
    $sink = Start-KitProcess $ps $argsText $entry.Folder -NoWindow
    $launcher = $game = $null
    $window = [IntPtr]::Zero
    try {
        $port = Wait-KitCondition {
            if (Test-Path -LiteralPath $portFile) { Get-Content -LiteralPath $portFile -Raw }
        } 12 'the local report receiver'
        $overrides = Get-KitLauncherSettings
        $overrides.COD2_CRASH_URL = "http://127.0.0.1:$port/"
        $overrides.COD2_USAGE_URL = $overrides.COD2_CRASH_URL
        $overrides.COD2_CRASH_NOPOPUP = '1'
        $launcher = Start-KitProcess $exe '' $LauncherHome $overrides
        $app = Get-KitLauncherWindow $launcher.Process
        $since = Get-Date
        Open-KitGameMenu $app
        $game = Get-KitOwnedGame $Edition $since $launcher.Process.SessionId
        $window = Get-KitGameWindow $game
        Start-Sleep -Seconds 4
        try { Focus-KitWindow $window }
        catch {
            Wait-KitCondition { [KitDesktop]::QuietDesktop(2500) } 20 'a quiet desktop before retrying focus' | Out-Null
            try { Focus-KitWindow $window }
            catch {
                $front = [KitDesktop]::GetForegroundWindow()
                if ($front -eq $app) { Save-KitWindow $app (Join-Path $Results 'fault-foreground-launcher.png') }
                "Foreground window class: $([KitDesktop]::WindowClass($front)). A picture is kept only for the kit launcher." |
                    Set-Content -LiteralPath (Join-Path $Results 'fault-foreground.txt') -Encoding UTF8
                throw
            }
        }
        Enable-KitGameConsole $window $LauncherHome $Results | Out-Null
        if ($Edition -eq 'original') {
            Send-KitCommand $window '/toggleconsole; devmap mp_toujane'
            Wait-KitCondition {
                (Test-Path -LiteralPath $log) -and (Select-String -LiteralPath $log -SimpleMatch 'CL_InitCGame:' -Quiet)
            } 50 'Toujane for the fault check' | Out-Null
            $shot = Join-Path $LauncherHome 'main\screenshots\kit-freeze.jpg'
            if (Test-Path -LiteralPath $shot) { Remove-Item -LiteralPath $shot }
            $clock = [Diagnostics.Stopwatch]::StartNew()
            Send-KitCommand $window '/toggleconsole; freeze 3; screenshotJpeg kit-freeze'
            Wait-KitCondition { Test-Path -LiteralPath $shot } 16 'a picture after the freeze' | Out-Null
            "Freeze recovered and wrote a picture in $($clock.ElapsedMilliseconds) ms." |
                Set-Content -LiteralPath (Join-Path $Results 'fault.txt')
        } else {
            "Installed CoD2x PID $($game.Id), controlled crash from its game menu." |
                Set-Content -LiteralPath (Join-Path $Results 'fault.txt')
        }
        # Keep the handle open so ExitCode is available after the game exits.
        $null = $game.Handle
        Send-KitCommand $window '/crash'
        if (-not $game.WaitForExit(18000)) { throw 'The crash command did not end the game within 18 seconds.' }
        "Game exit $($game.ExitCode)" | Add-Content -LiteralPath (Join-Path $Results 'fault.txt')
        if ($Edition -eq 'cod2x' -and $game.ExitCode -eq 0) { throw 'The CoD2x process exited normally.' }
        Start-Sleep -Seconds 5
        foreach ($file in Get-ChildItem -LiteralPath $LauncherHome -File -Filter '*crash*.txt') {
            if ($file.LastWriteTime -ge $since) { Save-Text $file.FullName (Join-Path $Results $file.Name) }
        }
        if ($Edition -eq 'cod2x') {
            $noticeFile = Join-Path $Results 'launcher-crash-notice.json'
            $noticed = Get-KitCrashNotice $app
            $noticed | ConvertTo-Json | Set-Content -LiteralPath $noticeFile -Encoding UTF8
            $first = $launcher
            $launcher = $null
            Stop-KitLauncher $first (New-Folder (Join-Path $Results 'first-launch')) -RequireCleanExit
            $launcher = Start-KitProcess $exe '' $LauncherHome $overrides
            $app = Get-KitLauncherWindow $launcher.Process
            Wait-KitHome $app
            Start-Sleep -Seconds 5
            $reopened = Get-KitCrashNotice $app
            [ordered]@{ AfterCrash=$noticed; AfterReopen=$reopened } | ConvertTo-Json |
                Set-Content -LiteralPath $noticeFile -Encoding UTF8
        }
    } finally {
        try {
            try { Stop-KitOwnedGame $game $window }
            finally { if ($game) { $game.Dispose() } }
        } finally {
            try {
                if ($launcher) { Stop-KitLauncher $launcher $Results -RequireCleanExit:($Edition -eq 'cod2x') }
            } finally {
                if (-not $sink.Process.HasExited) { $sink.Process.Kill() }
                Complete-KitProcess $sink $entry.Evidence 8 | Out-Null
                Save-GameEvidence $LauncherHome $Results
            }
        }
    }
    if (-not (Select-String -LiteralPath (Join-Path $entry.Evidence 'stdout.txt') -Pattern '^POST loopback' -Quiet)) {
        throw 'The test game exited, but the local receiver recorded no report.'
    }
    if ($Edition -eq 'cod2x') {
        $posted = Get-Content -LiteralPath $envelope -Raw | ConvertFrom-Json
        if ($posted.Engine -cne 'cod2x' -or $posted.Level -cne 'fatal' -or $posted.AttachmentType -cne 'attachment') {
            throw 'The loopback receiver did not identify a fatal CoD2x event with an attachment.'
        }
        if (-not $noticed.Notice -or -not $noticed.ReportAction) { throw 'The launcher did not show a crash notice with a report action.' }
        # The notice belongs to the launcher run that saw the exit, as on the Mac: a fresh start shows none.
        if ($reopened.Notice -or $reopened.ReportAction) {
            throw 'A fresh launcher start still showed the earlier crash notice or its report action.'
        }
    }
}
