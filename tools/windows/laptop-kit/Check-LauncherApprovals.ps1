function Open-KitApprovalConfigs([IntPtr]$Window) {
    Invoke-KitControl $Window 'ConfigsItem'
    Invoke-KitControl $Window 'ConfigsLoadout-kit'
    Wait-KitCondition { Find-KitControl $Window 'StudioSettings' } 8 'the fixture loadout' | Out-Null
}

function Open-KitExpertText([IntPtr]$Window) {
    Invoke-KitControl $Window 'Expert' -Name
    Invoke-KitControl $Window ('Loadout as text' + [char]0x2026) -Name
    Wait-KitCondition {
        Get-KitControls $Window 'Loadout as text' -Name -AllowOffscreen | Where-Object {
            $_.Current.ControlType -eq [Windows.Automation.ControlType]::Edit
        } | Select-Object -First 1
    } 8 'the Expert text editor'
}

function Select-KitApprovalExport([IntPtr]$Owner, [string]$Destination) {
    $root = Wait-KitCondition {
        $front = [KitDesktop]::GetForegroundWindow()
        if ([KitDesktop]::IsOwnedWindow($front,$Owner) -and ![KitDesktop]::SecurityPrompt()) {
            $candidate = [Windows.Automation.AutomationElement]::FromHandle($front)
            if ((Find-KitControl $candidate '1') -and (Find-KitControl $candidate '2')) { $candidate }
        }
    } 8 'the native file picker owned by the launcher'
    $picker = Open-KitPickerFolder $root $Destination
    $pickerProcess = [KitDesktop]::WindowPid($picker)
    Confirm-KitPicker $root @('Save')
    Wait-KitCondition { $picker -notin [KitDesktop]::VisibleProcessWindows($pickerProcess) } 8 'the file picker to close' | Out-Null
}

function Open-KitHostingRoomMenu([IntPtr]$Window, [string]$Name) {
    $row = Wait-KitCondition {
        if ((Find-KitHostedServer $Name) -and
            !(Find-KitControl $Window 'Save server' -Name -AllowOffscreen)) {
            Get-KitControls $Window $Name -Name | Where-Object {
                $_.Current.ControlType -eq [Windows.Automation.ControlType]::ListItem -and
                $_.Current.HelpText -like 'Stopped*' -and !$_.Current.BoundingRectangle.IsEmpty
            } | Select-Object -First 1
        }
    } 8 'the saved Hosting list item with its stopped status'
    $row.SetFocus()
    Wait-KitCondition {
        [KitDesktop]::GetForegroundWindow() -eq $Window -and $row.Current.HasKeyboardFocus
    } 4 'keyboard focus on the saved Hosting row' | Out-Null
    [KitDesktop]::Chord(16,121)
    Wait-KitCondition { Find-KitControl $Window 'HostingRowExport' } 8 'the focused Hosting row menu' -OnTimeout {
        $launcherId = [KitDesktop]::WindowPid($Window)
        Save-KitForegroundTimeout 'Hosting row menu' $launcherId
        try {
            $focused = [Windows.Automation.AutomationElement]::FocusedElement.Current
            if ($focused.ProcessId -eq $launcherId) {
                "Launcher focus: class=$($focused.ClassName), id=$($focused.AutomationId), target row=$($row.Current.HasKeyboardFocus)" |
                    Add-Content -LiteralPath (Join-Path $Results 'focus-timeouts.txt') -Encoding UTF8
            }
        } catch { Write-Verbose 'Focus changed during the timeout check.' }
    } | Out-Null
}

function Invoke-KitHeldApprovals([string[]]$Cases) {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $source = $LauncherHome
    $setup = (Get-KitUpdateTrust).Setup
    $failures = @()
    foreach ($case in 'new','rename','delete','apply-text','discard-text','import','export','share',
            'reset','hosting-save','hosting-delete','hosting-export','servers-clear','servers-favorite') {
        if ($Cases -and $case -notin $Cases) { continue }
        $folder = New-Folder (Join-Path $Private $case)
        $evidence = New-Folder (Join-Path $Results $case)
        $LauncherHome = New-KitLauncherTestHome $source $folder
        Set-KitLauncherProfile 'original' 'dx9'
        $settingsPath = Join-Path $LauncherHome 'launcher\launcher-settings.json'
        $libraryPath = Join-Path $LauncherHome 'launcher\launcher-library.json'
        $profile = Join-Path $LauncherHome 'main\players\kit'
        $config = Join-Path $profile 'config_mp.cfg'
        $settings = [IO.File]::ReadAllText($settingsPath) | ConvertFrom-Json
        $settings | Add-Member -NotePropertyName checkUpdatesAutomatically -NotePropertyValue $false
        $settings | ConvertTo-Json | Set-Content -LiteralPath $settingsPath -Encoding ASCII
        if ($case -like 'servers-*') {
            [IO.File]::WriteAllText($libraryPath, '{"recent":["127.0.0.1:9"],"cache":[{"address":"127.0.0.1:9","ping":0,"players":[],"fields":{"hostname":"Approval Kit Server","mapname":"mp_toujane","protocol":"118"}}]}')
        }
        if ($case -eq 'delete') {
            $extra = Join-Path (Split-Path $profile) 'approval'
            Copy-Item -LiteralPath $profile -Destination $extra -Recurse
        }
        if ($case -eq 'share') {
            # Give the share cleaner enough valid, non-default lines to enable submission.
            @('unbindall', 'bind TAB "+scores"', 'bind SPACE "+gostand"', 'bind w "+forward"',
                'bind s "+back"', 'bind MOUSE1 "+attack"', 'seta cl_maxpackets "100"',
                'seta r_gamma "1.4"', 'seta r_picmip "2"', 'seta rate "25000"',
                'seta sensitivity "2.6"', 'seta snaps "30"') |
                Set-Content -LiteralPath $config -Encoding ASCII
        }
        $run = $feed = $configFeed = $null
        try {
            $feed = Start-KitCloseFeed $folder $evidence $setup 'NoticeGate'
            $environment = Get-KitLauncherSettings
            $environment.COD2_UNBOUND_TEST_UPDATE_ORIGIN = $feed.Origin
            $run = Start-KitDesktopLauncher $exe 'dark' $environment
            $window = Get-KitLauncherWindow $run.Process
            Wait-KitHome $window
            Focus-KitPictureWindow $window $run.Process.Id
            # Use the Jump to command, whose manual check also used to occupy the shell.
            [KitDesktop]::Chord(17,75)
            Set-KitEdit $window 'JumpBox' 'check for updates'
            $command = Wait-KitCondition {
                Find-KitControl $window 'JumpCommandCheckUpdates'
            } 12 'the Check for Updates Jump command'
            Invoke-KitControl $command ('Check for Updates' + [char]0x2026) -Name
            $owner = Wait-KitCondition {
                foreach ($candidate in [KitDesktop]::VisibleProcessWindows($run.Process.Id)) {
                    if ($candidate -ne $window -and (Find-KitControl $candidate 'Panes')) { return $candidate }
                }
            } 8 'the Settings window that opened for the update check'
            Wait-KitApprovalCheck $feed $run
            if ($case -ne 'reset') {
                [KitDesktop]::CloseOwnedWindow($owner)
                Wait-KitCondition { $owner -notin [KitDesktop]::VisibleProcessWindows($run.Process.Id) } 8 'Settings to close' | Out-Null
                Focus-KitPictureWindow $window $run.Process.Id
            }
            if ($case -in 'new','rename','delete','apply-text','discard-text','import','export','share') {
                Open-KitApprovalConfigs $window
            }
            if ($case -like 'hosting-*') {
                Invoke-KitControl $window 'ServersItem'
                Invoke-KitControl $window 'HostingTab'
                Invoke-KitControl $window 'HostingEmptyNewServer'
                Set-KitEdit $window 'HostingServerName' 'Approval Kit Room'
                Invoke-KitControl $window 'Save server' -Name -AllowOffscreen
                Wait-KitCondition { Find-KitHostedServer 'Approval Kit Room' } 8 'the saved Hosting room' | Out-Null
            }
            switch ($case) {
                'new' {
                    Invoke-KitControl $window 'New loadout' -Name
                    Set-KitEdit $window 'Loadout name' 'Approval Kit' -Name
                    Invoke-KitControl $window 'Create Loadout' -Name
                    $witness = { Find-KitControl $window 'Approval Kit' -Name -AllowOffscreen }
                }
                'rename' {
                    (Find-KitControl $window 'ConfigsLoadout-kit').SetFocus()
                    [KitDesktop]::Tap(113)
                    Set-KitEdit $window 'Loadout name' 'Approval Renamed' -Name
                    Invoke-KitControl $window 'Rename' -Name
                    $metadata = Join-Path $profile 'studio.json'
                    $witness = { [IO.File]::Exists($metadata) -and
                        [IO.File]::ReadAllText($metadata) -match 'Approval Renamed' }
                }
                'delete' {
                    Invoke-KitControl $window 'ConfigsLoadout-approval'
                    (Find-KitControl $window 'ConfigsLoadout-approval').SetFocus()
                    [KitDesktop]::Tap(46)
                    Invoke-KitControl $window 'Delete Loadout' -Name
                    $witness = { !(Test-Path -LiteralPath $extra) }
                }
                { $_ -in 'apply-text','discard-text' } {
                    $before = (Get-FileHash -LiteralPath $config).Hash
                    $editor = Open-KitExpertText $window
                    $editor.SetFocus()
                    [KitDesktop]::Chord(17,35)
                    [KitDesktop]::Tap(13)
                    [Windows.Forms.SendKeys]::SendWait('// approval kit marker')
                    if ($case -eq 'apply-text') {
                        Invoke-KitControl $window 'Apply text edits' -Name -AllowOffscreen
                        $witness = { Select-String -LiteralPath $config -SimpleMatch 'approval kit marker' -Quiet }
                    } else {
                        Invoke-KitControl $window 'Show controls' -Name
                        Invoke-KitControl $window 'Discard Edits' -Name
                        $witness = {
                            !(Find-KitControl $window 'Discard Edits' -Name) -and
                                !(Find-KitControl $window 'Show controls' -Name) -and
                                (Get-FileHash -LiteralPath $config).Hash -eq $before
                        }
                    }
                }
                'import' {
                    $route = 'Using loopback link import. The native Open picker did not reliably accept the selected fixture file during rehearsal.'
                    Write-Host $route
                    $route | Set-Content -LiteralPath (Join-Path $evidence 'import-route.txt')
                    # The update listener is holding a response. Serve the config from a separate loopback listener.
                    $configFeed = Start-KitCloseFeed (New-Folder (Join-Path $folder 'config-server')) (New-Folder (Join-Path $evidence 'config-server')) $setup 'NoticeGate'
                    Invoke-KitControl $window 'Add a config' -Name
                    Invoke-KitControl $window ('From a Link or GitHub' + [char]0x2026) -Name
                    Set-KitEdit $window 'Config link' ($configFeed.Origin + 'approval-config.cfg') -Name
                    Invoke-KitControl $window 'Review' -Name
                    $primary = Wait-KitCondition {
                        foreach ($item in Get-KitControls $window 'PrimaryButton') {
                            if ($item.Current.Name -like 'Apply *') { $item }
                        }
                    } 8 'the import review approval'
                    $primary.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
                    $witness = {
                        Get-ChildItem -LiteralPath (Split-Path $profile) -Filter 'config_mp.cfg' -File -Recurse |
                            Select-String -SimpleMatch '4.125' | Select-Object -First 1
                    }
                }
                'export' {
                    $exportFolder = New-Folder (Join-Path $folder 'export')
                    $destination = Join-Path $exportFolder 'config_mp.cfg'
                    [KitDesktop]::Chord(17,16,69)
                    Select-KitApprovalExport $window $exportFolder
                    $witness = { Test-Path -LiteralPath $destination -PathType Leaf }
                }
                'share' {
                    (Find-KitControl $window 'ConfigsLoadout-kit').SetFocus()
                    [KitDesktop]::Chord(16,121)
                    Invoke-KitControl $window 'ShareSetupInMore'
                    Set-KitEdit $window 'ShareCreditName' 'Approval Kit'
                    Invoke-KitControl $window 'Share Setup' -Name
                    # The Fixture's share service is loopback. The refused connection
                    # proves the approval reached the form's send path.
                    Wait-KitCondition { Find-KitControl $window 'Try Again' -Name } 8 'the offline share result' | Out-Null
                    Invoke-KitControl $window 'Cancel' -Name
                    $witness = { !(Find-KitControl $window 'ShareCreditName') }
                }
                'reset' {
                    Invoke-KitControl (Find-KitControl $owner 'Panes') 'Advanced' -Name
                    Invoke-KitControl $owner ('Reset Settings' + [char]0x2026) -Name -AllowOffscreen
                    Invoke-KitControl $owner 'Reset Settings' -Name
                    $witness = { Find-KitControl $owner 'Settings are back to how they started.' -Name -AllowOffscreen }
                }
                'hosting-save' { $witness = { Find-KitHostedServer 'Approval Kit Room' } }
                'hosting-delete' {
                    Open-KitHostingRoomMenu $window 'Approval Kit Room'
                    Invoke-KitControl $window ('Delete Server' + [char]0x2026) -Name
                    Invoke-KitControl $window 'Delete' -Name
                    $witness = { !(Find-KitHostedServer 'Approval Kit Room') }
                }
                'hosting-export' {
                    $destination = New-Folder (Join-Path $folder 'export')
                    Open-KitHostingRoomMenu $window 'Approval Kit Room'
                    Invoke-KitControl $window 'HostingRowExport'
                    $dialog = Wait-KitCondition { Find-KitHostingExportDialog $window } 8 'Hosting export options'
                    Invoke-KitControl $dialog 'PrimaryButton'
                    $picker = Wait-KitCondition { Find-KitExportPicker $window } 8 'the Hosting folder picker'
                    Select-KitExportFolder $picker $destination
                    $witness = { Find-KitPublishedServerConfig $destination }
                }
                'servers-clear' {
                    Invoke-KitControl $window 'ServersItem'
                    Invoke-KitControl $window 'Recent' -Name
                    Invoke-KitControl $window 'Clear Recent' -Name
                    $witness = { ([IO.File]::ReadAllText($libraryPath) | ConvertFrom-Json).recent.Count -eq 0 }
                }
                'servers-favorite' {
                    Invoke-KitControl $window 'ServersItem'
                    Invoke-KitControl $window 'Recent' -Name
                    $row = Wait-KitCondition {
                        $list = Find-KitControl $window 'ServerList'
                        if ($list) {
                            $list.FindAll([Windows.Automation.TreeScope]::Children,[Windows.Automation.Condition]::TrueCondition) |
                                Where-Object { $_.Current.Name -like 'Approval Kit Server*' } | Select-Object -First 1
                        }
                    } 8 'the recent server'
                    $row.SetFocus()
                    [KitDesktop]::Chord(16,121)
                    Invoke-KitControl $window 'Add to Favorites' -Name
                    $witness = { ([IO.File]::ReadAllText($libraryPath) | ConvertFrom-Json).favorites -contains '127.0.0.1:9' }
                }
            }
            Wait-KitCondition $witness 8 "the $case result" | Out-Null
            Assert-KitApprovalCheck $feed $run
            [IO.File]::WriteAllText($feed.Gate,'continue')
            if ($case -eq 'delete') {
                Invoke-KitControl $window 'Undo' -Name -AllowOffscreen
                Wait-KitCondition { Test-Path -LiteralPath $extra } 8 'the disposable loadout restored from the Recycle Bin' | Out-Null
            }
            "$case passed before the update response was released." | Set-Content -LiteralPath (Join-Path $evidence 'result.txt')
        } catch {
            $failures += "${case}: $($_.Exception.Message)"
            $_.Exception.Message | Set-Content -LiteralPath (Join-Path $evidence 'error.txt')
        } finally {
            try { if ($run) { Stop-KitLauncher $run $evidence } }
            finally {
                try { if ($configFeed) { Stop-KitCloseFeed $configFeed } }
                finally { if ($feed) { Stop-KitCloseFeed $feed } }
            }
        }
    }
    if ($failures.Count) { throw ($failures -join ' ') }
}
