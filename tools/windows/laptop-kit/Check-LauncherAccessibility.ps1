function Find-KitSettingsTooltip([IntPtr]$Window, [uint32]$ProcessId) {
    $element = [Windows.Automation.AutomationElement]
    $condition = [Windows.Automation.PropertyCondition]::new(
        $element::NameProperty, 'Settings (Ctrl+,)')
    foreach ($handle in (@($Window) + @([KitDesktop]::VisibleProcessWindows($ProcessId)) | Select-Object -Unique)) {
        try {
            $root = $element::FromHandle($handle)
            foreach ($hint in $root.FindAll([Windows.Automation.TreeScope]::Subtree,$condition)) {
                if (!$hint.Current.IsOffscreen -and !$hint.Current.BoundingRectangle.IsEmpty -and
                    $hint.Current.ControlType -in [Windows.Automation.ControlType]::ToolTip,[Windows.Automation.ControlType]::Text) {
                    return $hint
                }
            }
        } catch [Windows.Automation.ElementNotAvailableException] { }
    }
}

function Invoke-KitSettingsTooltip {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    Set-KitLauncherProfile 'original' 'dx9'
    $run = Start-KitDesktopLauncher (Get-KitStartTarget) 'dark'
    $position = [Windows.Forms.Cursor]::Position
    $failures = @()
    try {
        $window = Get-KitLauncherWindow $run.Process
        Wait-KitHome $window
        foreach ($size in @{W=1440;H=900},@{W=1100;H=700}) {
            $folder = New-Folder (Join-Path $Results "$($size.W)x$($size.H)")
            try {
                [KitDesktop]::SizeSurfaceWindow($window,$size.W,$size.H)
                Focus-KitPictureWindow $window $run.Process.Id
                $away = (Find-KitControl $window 'HomeItem').Current.BoundingRectangle
                $box = (Find-KitControl $window 'SettingsItem').Current.BoundingRectangle
                $x = [int]($box.Left + 48)
                $y = [int]($box.Top + $box.Height / 2)
                [KitDesktop]::PointAtNavigation($window,[int]($away.Left + 48),[int]($away.Top + $away.Height / 2))
                Start-Sleep -Milliseconds 300
                # Cross the top edge with injected movement. A one-pixel nudge
                # from inside the row can round to zero at the current pointer speed.
                [KitDesktop]::PointAtNavigation($window,$x,[int]$box.Top - 10)
                Start-Sleep -Milliseconds 200
                $approach = [Windows.Forms.Cursor]::Position
                for ($attempt = 0; $attempt -lt 5; $attempt++) {
                    $positionAtHover = [Windows.Forms.Cursor]::Position
                    if ($positionAtHover.Y -ge $box.Top -and $positionAtHover.Y -lt $box.Bottom) { break }
                    [KitDesktop]::Move(0,$y - $positionAtHover.Y)
                    Start-Sleep -Milliseconds 100
                }
                $positionAtHover = [Windows.Forms.Cursor]::Position
                if ($approach.Y -ge $box.Top -or $positionAtHover.Y -lt $box.Top -or $positionAtHover.Y -ge $box.Bottom) {
                    throw 'The injected pointer did not cross into the Settings row.'
                }
                $hit = [Windows.Automation.AutomationElement]::FromPoint(
                    [Windows.Point]::new($positionAtHover.X,$positionAtHover.Y))
                $walker = [Windows.Automation.TreeWalker]::RawViewWalker
                while ($hit -and $hit.Current.ProcessId -eq $run.Process.Id -and $hit.Current.AutomationId -ne 'SettingsItem') {
                    $hit = $walker.GetParent($hit)
                }
                $onSettings = $hit -and $hit.Current.AutomationId -eq 'SettingsItem' -and $hit.Current.ProcessId -eq $run.Process.Id
                "$([KitDesktop]::WindowFacts($window)); target=$box; pointer=$positionAtHover; hitSettings=$onSettings" |
                    Set-Content -LiteralPath (Join-Path $folder 'hover.txt')
                $hint = Wait-KitCondition {
                    if ([KitDesktop]::GetForegroundWindow() -ne $window) { throw 'The Test launcher lost foreground during hover.' }
                    Find-KitSettingsTooltip $window $run.Process.Id
                } 8 'the rendered Settings shortcut tooltip' -OnTimeout {
                    if ([KitDesktop]::GetForegroundWindow() -eq $window) {
                        Save-KitWindow $window (Join-Path $folder 'tooltip-timeout.png')
                    }
                }
                "$($hint.Current.Name) $($hint.Current.BoundingRectangle)" |
                    Add-Content -LiteralPath (Join-Path $folder 'hover.txt')
                Save-KitWindow $window (Join-Path $folder 'tooltip.png')
            } catch {
                $failures += "$($size.W)x$($size.H): $($_.Exception.Message)"
            }
        }
    } finally {
        [Windows.Forms.Cursor]::Position = $position
        Stop-KitLauncher $run $Results -RequireCleanExit
    }
    if ($failures) { throw ($failures -join ' ') }
}

function Get-KitKeyboardScope($Peer, [string]$Kind, [string]$Title) {
    $walker = [Windows.Automation.TreeWalker]::RawViewWalker
    for ($item = $Peer; $item -and $item.Current.ProcessId -eq $Peer.Current.ProcessId; $item = $walker.GetParent($item)) {
        if ($Kind -eq 'sheet' -and $Title -and $item.Current.Name -like $Title) {
            return $item
        }
        if ($Kind -eq 'menu' -and $item.Current.ControlType -eq [Windows.Automation.ControlType]::Menu) {
            return $item
        }
    }
}

function Trace-KitSurfaceKeys([IntPtr]$Window, [uint32]$ProcessId, [string]$Name, [string]$Kind,
        $Witness, [string]$Folder, [string[]]$FirstStops, [string]$Title, [int]$CycleLength) {
    if ([KitDesktop]::GetForegroundWindow() -ne $Window) { throw "The $Name owner is not in front." }
    $scope = Get-KitKeyboardScope $Witness $Kind $Title
    if (!$scope) {
        $walker = [Windows.Automation.TreeWalker]::RawViewWalker
        for ($peer = $Witness; $peer -and $peer.Current.ProcessId -eq $ProcessId; $peer = $walker.GetParent($peer)) {
            "$($peer.Current.ClassName) $($peer.Current.AutomationId) $($peer.Current.Name)" |
                Add-Content -LiteralPath (Join-Path $Folder 'witness-ancestry.txt')
        }
        throw "UI Automation did not expose the $Name container."
    }
    $scopeId = $scope.GetRuntimeId() -join ','
    $key = if ($Kind -eq 'menu') { 40 } else { 9 }
    $visited = [Collections.Generic.HashSet[string]]::new()
    $element = [Windows.Automation.AutomationElement]
    Wait-KitCondition {
        $focus = $element::FocusedElement
        $parent = Get-KitKeyboardScope $focus $Kind $Title
        $parent -and ($parent.GetRuntimeId() -join ',') -eq $scopeId
    } 3 "keyboard focus to enter $Name" -OnTimeout {
        $state = $element::FocusedElement.Current
        "Name=$($state.Name); Id=$($state.AutomationId); Class=$($state.ClassName); Focused=$($state.HasKeyboardFocus); Bounds=$($state.BoundingRectangle)" |
            Set-Content -LiteralPath (Join-Path $Folder 'entry-focus-timeout.txt')
        $walker = [Windows.Automation.TreeWalker]::RawViewWalker
        for ($item = $element::FocusedElement; $item -and $item.Current.ProcessId -eq $ProcessId; $item = $walker.GetParent($item)) {
            "$($item.Current.ClassName) $($item.Current.AutomationId) $($item.Current.Name)" |
                Add-Content -LiteralPath (Join-Path $Folder 'entry-focus-timeout.txt')
        }
        Save-KitWindow $Window (Join-Path $Folder 'focus-timeout.png')
    } | Out-Null
    # Read actual initial focus, then walk until the first repeated stop.
    for ($i = 0; $i -lt 40; $i++) {
        if ([KitDesktop]::GetForegroundWindow() -ne $Window) { throw "The $Name owner lost foreground." }
        $focus = Wait-KitCondition {
            $candidate = $element::FocusedElement
            $state = $candidate.Current
            if ($state.ProcessId -eq $ProcessId -and $state.HasKeyboardFocus -and $state.Name -and
                !$state.IsOffscreen -and !$state.BoundingRectangle.IsEmpty) {
                $candidate
            }
        } 2 "a visible, named keyboard stop $i in $Name" -OnTimeout {
            $state = $element::FocusedElement.Current
            "Name=$($state.Name); Id=$($state.AutomationId); Focused=$($state.HasKeyboardFocus); Offscreen=$($state.IsOffscreen); Bounds=$($state.BoundingRectangle)" |
                Set-Content -LiteralPath (Join-Path $Folder 'focus-timeout.txt')
            Save-KitWindow $Window (Join-Path $Folder 'focus-timeout.png')
        }
        $parent = Get-KitKeyboardScope $focus $Kind $Title
        if (!$parent -or ($parent.GetRuntimeId() -join ',') -ne $scopeId) {
            throw "Keyboard focus left $Name at stop $i."
        }
        $current = $focus.Current
        $focusId = $focus.GetRuntimeId() -join ','
        if ($FirstStops -and $i -lt $FirstStops.Count -and $current.Name -ne $FirstStops[$i]) {
            throw "$Name stop $i was $($current.Name), expected $($FirstStops[$i])."
        }
        if (!$visited.Add($focusId)) {
            if ($CycleLength) {
                if ($focusId -ne $first -or $i -ne $CycleLength) {
                    throw "$Name cycled after $i stops, expected $CycleLength stops and a return to the first."
                }
                [KitDesktop]::Chord(16,9)
                Wait-KitCondition { ($element::FocusedElement.GetRuntimeId() -join ',') -eq $last } 3 `
                    "Shift+Tab to wrap $Name to the final stop" | Out-Null
                [KitDesktop]::Tap(9)
                Wait-KitCondition { ($element::FocusedElement.GetRuntimeId() -join ',') -eq $first } 3 `
                    "Tab to wrap $Name back to the first stop" | Out-Null
            }
            return
        }
        $last = $focusId
        [pscustomobject]@{ Stop=$i; Name=$current.Name; Id=$current.AutomationId
            Type=$current.ControlType.ProgrammaticName; Bounds=$current.BoundingRectangle.ToString() } |
            Export-Csv -LiteralPath (Join-Path $Folder 'focus.csv') -Append -NoTypeInformation -Encoding UTF8
        Save-KitWindow $Window (Join-Path $Folder "focus-$i.png")
        if ($i -eq 1) {
            if ($Kind -eq 'menu') { [KitDesktop]::Tap(38) }
            else { [KitDesktop]::Chord(16,9) }
            Start-Sleep -Milliseconds 140
            if (($element::FocusedElement.GetRuntimeId() -join ',') -ne $first) {
                throw "The reverse key did not return to the first stop in $Name."
            }
            [KitDesktop]::Tap($key)
            Start-Sleep -Milliseconds 140
            if (($element::FocusedElement.GetRuntimeId() -join ',') -ne $focusId) {
                throw "The forward key did not return to the second stop in $Name."
            }
        } elseif ($i -eq 0) { $first = $focusId }
        [KitDesktop]::Tap($key)
        Start-Sleep -Milliseconds 140
    }
    throw "The $Name walk did not repeat a focus stop within 40 presses."
}

function Wait-KitKeyboardSheetClose($Run, [int]$BeforeDismiss) {
    # UI Automation stops exposing the buttons before the close transition finishes.
    Wait-KitCondition {
        Select-String -LiteralPath $Run.LauncherTrace -SimpleMatch " $($Run.Process.Id) sheet finished kind=" |
            Where-Object LineNumber -gt $BeforeDismiss | Select-Object -First 1
    } 8 'the keyboard sheet to finish closing' | Out-Null
}

function Invoke-KitSheetMenuKeys([int]$Width = 1440, [int]$Height = 900,
        [ValidateSet('system','dark','light')][string]$Appearance = 'dark', [string[]]$Surfaces) {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $source = $LauncherHome
    $exe = Get-KitStartTarget
    $failures = @()
    $ellipsis = [char]0x2026
    $cases = @(
        @{Id='help-menu'; Kind='menu'; Peer='Open Help'; Open={ [KitDesktop]::Tap(112) }},
        @{Id='shortcuts'; Title='Keyboard shortcuts'; Peer='Done'; Enter=$true; Open={ [KitDesktop]::Chord(17,191) }},
        @{Id='connect'; Title='Connect to an address'; Peer='AddressBox'; ById=$true; First=@('Server address','Server password','Add to favorites'); Open={
            Invoke-KitControl $window 'ServersItem'
            Wait-KitCondition { Find-KitControl $window 'SearchBox' } 8 'the Servers page' | Out-Null
            Open-KitConnect $window
        }},
        @{Id='help-report'; Title='Report a problem'; Peer='ProblemReportCopyDetails'; ById=$true; Open={
            [KitDesktop]::Tap(112)
            Wait-KitCondition { Find-KitControl $window "Report a Problem$ellipsis" -Name } 8 'the problem report menu item' | Out-Null
            Wait-KitCondition {
                if ([KitDesktop]::GetForegroundWindow() -ne $window) { throw 'The Help menu lost foreground.' }
                if ([Windows.Automation.AutomationElement]::FocusedElement.Current.Name -eq "Report a Problem$ellipsis") {
                    return $true
                }
                [KitDesktop]::Tap(40)
            } 5 'arrow focus on the problem report menu item' | Out-Null
            [KitDesktop]::Tap(13)
        }},
        @{Id='settings-report'; Title='Report a problem'; Peer='ProblemReportCopyDetails'; ById=$true; Open={
            $owner = Open-KitSettings $window
            Invoke-KitControl (Find-KitControl $owner 'Panes') 'About' -Name
            Invoke-KitControl $owner 'SettingsReportProblem'
        }},
        @{Id='acknowledgements'; Title='Acknowledgements'; Peer='Done'; CycleLength=15; Enter=$true;
          ReturnFocus='SettingsAcknowledgements'; Open={
            $owner = Open-KitSettings $window
            Invoke-KitControl (Find-KitControl $owner 'Panes') 'About' -Name
            $button = Wait-KitCondition { Find-KitControl $owner 'SettingsAcknowledgements' } 8 'the Acknowledgements button'
            $button.SetFocus()
            Wait-KitCondition {
                [KitDesktop]::GetForegroundWindow() -eq $owner -and $button.Current.HasKeyboardFocus
            } 4 'keyboard focus on Acknowledgements' | Out-Null
            [KitDesktop]::Tap(13)
        }},
        @{Id='settings-reset'; Title='Reset launcher settings?'; Peer='Reset Settings'; Open={
            $owner = Open-KitSettings $window
            Invoke-KitControl (Find-KitControl $owner 'Panes') 'Advanced' -Name
            Invoke-KitControl $owner "Reset Settings$ellipsis" -Name -AllowOffscreen
        }},
        @{Id='release-notes'; Title='What*s new in *'; Peer='Done'; Open={
            $news = Wait-KitCondition {
                foreach ($id in 'SeeAllNews','NewsChip') { if (Find-KitControl $window $id) { return $id } }
            } 8 'the Home news action'
            Invoke-KitControl $window $news
            Invoke-KitControl $window 'Release Notes' -Name
        }},
        @{Id='server-menu'; Kind='menu'; Peer='Refresh This Server'; Open={
            Invoke-KitControl $window 'ServersItem'
            Invoke-KitControl $window 'Recent' -Name
            $listItem = [Windows.Automation.PropertyCondition]::new(
                [Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ListItem)
            $row = Wait-KitCondition {
                $list = Find-KitControl $window 'ServerList'
                if ($list) {
                    $list.FindAll([Windows.Automation.TreeScope]::Descendants,$listItem) | Where-Object {
                        $_.Current.Name -like 'Keyboard Kit Server*' -and !$_.Current.IsOffscreen
                    } | Select-Object -First 1
                }
            } 8 'the loopback server row'
            $row.SetFocus()
            [KitDesktop]::Chord(16,121)
        }},
        @{Id='import-menu'; Kind='menu'; Peer="From a File$ellipsis"; Open={
            Open-KitApprovalConfigs $window
            Invoke-KitControl $window 'Add a config' -Name
        }},
        @{Id='import-link'; Title='Add a config from a link'; Peer='Config link'; Open={
            Open-KitApprovalConfigs $window
            Invoke-KitControl $window 'Add a config' -Name
            Invoke-KitControl $window "From a Link or GitHub$ellipsis" -Name
        }},
        @{Id='loadout-new'; Title='New loadout'; Peer='Loadout name'; Open={
            Open-KitApprovalConfigs $window
            Invoke-KitControl $window 'New loadout' -Name
        }},
        @{Id='loadout-rename'; Title='Rename *'; Peer='Loadout name'; Open={
            Open-KitApprovalConfigs $window
            (Find-KitControl $window 'ConfigsLoadout-kit').SetFocus()
            [KitDesktop]::Tap(113)
        }},
        @{Id='loadout-menu'; Kind='menu'; Peer="Rename$ellipsis"; Open={
            Open-KitApprovalConfigs $window
            (Find-KitControl $window 'ConfigsLoadout-kit').SetFocus()
            [KitDesktop]::Chord(16,121)
        }},
        @{Id='share'; Title='Share * with other players'; Peer='ShareCreditName'; ById=$true; Open={
            Open-KitApprovalConfigs $window
            (Find-KitControl $window 'ConfigsLoadout-kit').SetFocus()
            [KitDesktop]::Chord(16,121)
            Invoke-KitControl $window 'ShareSetupInMore'
        }},
        @{Id='expert-discard'; Title='Apply your text edits?'; Peer='Discard Edits'; Open={
            Open-KitApprovalConfigs $window
            $edit = Open-KitExpertText $window
            $edit.SetFocus()
            [KitDesktop]::Chord(17,35)
            [KitDesktop]::Tap(13)
            [Windows.Forms.SendKeys]::SendWait('// keyboard walk marker')
            Invoke-KitControl $window 'Show controls' -Name
        }},
        @{Id='hosting-menu'; Kind='menu'; Peer='HostingRowExport'; ById=$true; Open={
            Invoke-KitControl $window 'ServersItem'
            Invoke-KitControl $window 'HostingTab'
            Invoke-KitControl $window 'HostingEmptyNewServer'
            Set-KitEdit $window 'HostingServerName' 'Keyboard Kit Room'
            Invoke-KitControl $window 'Save server' -Name -AllowOffscreen
            Open-KitHostingRoomMenu $window 'Keyboard Kit Room'
        }},
        @{Id='hosting-export'; Title='Export * for another PC'; Peer='HostingExportPasswords'; ById=$true; Open={
            Invoke-KitControl $window 'ServersItem'
            Invoke-KitControl $window 'HostingTab'
            Invoke-KitControl $window 'HostingEmptyNewServer'
            Set-KitEdit $window 'HostingServerName' 'Keyboard Kit Room'
            Invoke-KitControl $window 'Save server' -Name -AllowOffscreen
            Open-KitHostingRoomMenu $window 'Keyboard Kit Room'
            Invoke-KitControl $window 'HostingRowExport'
        }}
    )
    foreach ($case in $cases) {
        if ($Surfaces -and $case.Id -notin $Surfaces) { continue }
        $folder = New-Folder (Join-Path $Results $case.Id)
        $LauncherHome = New-KitLauncherTestHome $source (New-Folder (Join-Path $Private $case.Id))
        Set-KitLauncherProfile 'original' 'dx9'
        if ($case.Id -eq 'server-menu') {
            [IO.File]::WriteAllText((Join-Path $LauncherHome 'launcher\launcher-library.json'),
                '{"recent":["127.0.0.1:9"],"cache":[{"address":"127.0.0.1:9","ping":0,"players":[],"fields":{"hostname":"Keyboard Kit Server","mapname":"mp_toujane","protocol":"118"}}]}')
        }
        $run = Start-KitDesktopLauncher $exe $Appearance
        try {
            $window = $owner = Get-KitLauncherWindow $run.Process
            Wait-KitHome $window
            [KitDesktop]::SizeSurfaceWindow($window,$Width,$Height)
            Focus-KitPictureWindow $window $run.Process.Id
            . $case.Open
            $peer = Wait-KitCondition {
                Find-KitControl $owner $case.Peer -Name:(!$case.ById) -AllowOffscreen
            } 8 "the $($case.Id) witness"
            $kind = if ($case.Kind) { $case.Kind } else { 'sheet' }
            Trace-KitSurfaceKeys $owner $run.Process.Id $case.Id $kind $peer $folder $case.First $case.Title $case.CycleLength
            if ($case.Id -eq 'acknowledgements') {
                $stops = @(Import-Csv -LiteralPath (Join-Path $folder 'focus.csv'))
                if ($stops[0].Name -notlike 'opencod2,*' -or $stops[-2].Name -ne 'Copy all' -or $stops[-1].Name -ne 'Done') {
                    throw 'Acknowledgements did not start on the first notice and finish with Copy all and Done.'
                }
            }
            $beforeDismiss = if ($kind -eq 'sheet') { @(Get-Content -LiteralPath $run.LauncherTrace).Count }
            [KitDesktop]::Tap(27)
            Wait-KitCondition { !(Find-KitControl $owner $case.Peer -Name:(!$case.ById)) } 8 "Escape to dismiss $($case.Id)" | Out-Null
            if ($kind -eq 'sheet') { Wait-KitKeyboardSheetClose $run $beforeDismiss }
            'Escape dismissed the surface.' | Set-Content -LiteralPath (Join-Path $folder 'keys.txt')
            if ($case.ReturnFocus) {
                Wait-KitCondition { (Find-KitControl $owner $case.ReturnFocus).Current.HasKeyboardFocus } `
                    3 'keyboard focus to return to the opener after Escape' | Out-Null
                'Escape restored focus.' | Add-Content -LiteralPath (Join-Path $folder 'keys.txt')
            }
            if ($case.Enter) {
                . $case.Open
                $done = Wait-KitCondition { Find-KitControl $owner $case.Peer -Name } 8 'the reopened Done action'
                $done.SetFocus()
                $beforeDismiss = @(Get-Content -LiteralPath $run.LauncherTrace).Count
                [KitDesktop]::Tap(13)
                Wait-KitCondition { !(Find-KitControl $owner $case.Peer -Name) } 8 'Enter to choose Done' | Out-Null
                Wait-KitKeyboardSheetClose $run $beforeDismiss
                'Enter chose Done.' | Add-Content -LiteralPath (Join-Path $folder 'keys.txt')
                if ($case.ReturnFocus) {
                    Wait-KitCondition { (Find-KitControl $owner $case.ReturnFocus).Current.HasKeyboardFocus } `
                        3 'keyboard focus to return to the opener after Done' | Out-Null
                    'Done restored focus.' | Add-Content -LiteralPath (Join-Path $folder 'keys.txt')
                }
            }
        } catch {
            $failures += "$($case.Id): $($_.Exception.Message)"
            $_.Exception.Message | Set-Content -LiteralPath (Join-Path $folder 'error.txt')
        } finally { Stop-KitLauncher $run $folder }
    }
    if ($failures) { throw ($failures -join ' ') }
}
