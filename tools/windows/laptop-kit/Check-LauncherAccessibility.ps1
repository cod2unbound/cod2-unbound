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
            [KitDesktop]::SizeSurfaceWindow($owner,$Width,$Height)
            [KitDesktop]::WindowFacts($owner) | Set-Content -LiteralPath (Join-Path $folder 'window.txt')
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

function Get-KitVisibleReadingNodes([IntPtr]$Window) {
    $walker = [Windows.Automation.TreeWalker]::ContentViewWalker
    $root = [Windows.Automation.AutomationElement]::FromHandle($Window)
    $frame = [KitDesktop]::VisibleFrame($Window)
    $nodes = [Collections.Generic.List[object]]::new()
    function Read-Children($parent, [string]$scope) {
        for ($child = $walker.GetFirstChild($parent); $child; $child = $walker.GetNextSibling($child)) {
            $state = $child.Current
            $box = $state.BoundingRectangle
            if ($state.IsOffscreen) { continue }
            $identity = $child.GetRuntimeId() -join ','
            $type = $state.ControlType.ProgrammaticName
            if ($state.Name -and $type -notin 'ControlType.ScrollBar','ControlType.Thumb','ControlType.TitleBar' -and
                !$box.IsEmpty -and $box.Left -ge $frame.Left -and $box.Top -ge $frame.Top -and
                $box.Right -le $frame.Right -and $box.Bottom -le $frame.Bottom) {
                $nodes.Add([pscustomobject]@{
                    Order=$nodes.Count; Name=$state.Name; Id=$state.AutomationId; Type=$type; Parent=$scope
                    Left=$box.Left - $frame.Left; Top=$box.Top - $frame.Top; Width=$box.Width; Height=$box.Height
                })
            }
            Read-Children $child $identity
        }
    }
    Read-Children $root 'window'
    $nodes
}

function Compare-KitReadingOrder($Nodes, [string]$Folder) {
    $Nodes | Export-Csv -LiteralPath (Join-Path $Folder 'uia-order.csv') -NoTypeInformation -Encoding UTF8
    $pairs = @(foreach ($group in $Nodes | Group-Object Parent) {
        for ($i = 0; $i -lt $group.Count; $i++) {
            $a = $group.Group[$i]
            for ($j = $i + 1; $j -lt $group.Count; $j++) {
                $b = $group.Group[$j]
                $overlapX = [Math]::Min($a.Left + $a.Width, $b.Left + $b.Width) - [Math]::Max($a.Left, $b.Left)
                $overlapY = [Math]::Min($a.Top + $a.Height, $b.Top + $b.Height) - [Math]::Max($a.Top, $b.Top)
                if ($overlapX -ge [Math]::Min($a.Width, $b.Width) / 2 -and $overlapY -le 0) {
                    $axis = 'top to bottom'
                    $ordered = $a.Top -lt $b.Top
                } elseif ($overlapY -ge [Math]::Min($a.Height, $b.Height) / 2 -and $overlapX -le 0) {
                    $axis = 'left to right'
                    $ordered = $a.Left -lt $b.Left
                } else { continue }
                [pscustomobject]@{ First=$a.Order; Second=$b.Order; FirstName=$a.Name; SecondName=$b.Name
                    Axis=$axis; Ordered=$ordered }
            }
        }
    })
    $pairs | Export-Csv -LiteralPath (Join-Path $Folder 'visual-comparison.csv') -NoTypeInformation -Encoding UTF8
    $reversed = @($pairs | Where-Object { !$_.Ordered }).Count
    "Nodes=$($Nodes.Count); comparable sibling pairs=$($pairs.Count); reversed=$reversed" |
        Set-Content -LiteralPath (Join-Path $Folder 'reading-order.txt')
    if (!$pairs.Count -or $reversed) { throw "Reading order: $reversed of $($pairs.Count) comparable pairs reversed." }
}

function Get-KitContrastLuminance([int]$Argb) {
    $channels = foreach ($shift in 16,8,0) {
        $value = (($Argb -shr $shift) -band 255) / 255.0
        if ($value -le 0.04045) { $value / 12.92 }
        else { [Math]::Pow(($value + 0.055) / 1.055, 2.4) }
    }
    0.2126 * $channels[0] + 0.7152 * $channels[1] + 0.0722 * $channels[2]
}

function Measure-KitContrastInk([Drawing.Bitmap]$Image, $Node, [int]$Inset = 2) {
    $counts = [Collections.Generic.Dictionary[int,int]]::new()
    $positions = [Collections.Generic.Dictionary[int,object]]::new()
    $left = [Math]::Max(0, [int][Math]::Ceiling($Node.Left) + $Inset)
    $top = [Math]::Max(0, [int][Math]::Ceiling($Node.Top) + $Inset)
    $right = [Math]::Min($Image.Width, [int][Math]::Floor($Node.Left + $Node.Width) - $Inset)
    $bottom = [Math]::Min($Image.Height, [int][Math]::Floor($Node.Top + $Node.Height) - $Inset)
    for ($y = $top; $y -lt $bottom; $y++) {
        for ($x = $left; $x -lt $right; $x++) {
            $pixel = $Image.GetPixel($x,$y).ToArgb()
            if ($counts.ContainsKey($pixel)) { $counts[$pixel]++ }
            else {
                $counts[$pixel] = 1
                $positions[$pixel] = [Drawing.Point]::new($x, $y)
            }
        }
    }
    if ($counts.Count -lt 2) { return }
    $palette = @($counts.GetEnumerator() | Sort-Object Value -Descending)
    $ground = Get-KitContrastLuminance $palette[0].Key
    $ink = $null
    $ratio = 0.0
    # Edges are antialiased. Find the most distinct ink with at least three pixels in the sampled region.
    foreach ($entry in $palette | Select-Object -Skip 1) {
        if ($entry.Value -lt 3) { break }
        $light = Get-KitContrastLuminance $entry.Key
        $sample = ([Math]::Max($light,$ground) + 0.05) / ([Math]::Min($light,$ground) + 0.05)
        if ($sample -gt $ratio) { $ratio = $sample; $ink = $entry.Key }
    }
    if ($null -ne $ink) {
        [pscustomobject]@{ Order=$Node.Order; Name=$Node.Name; Id=$Node.Id; Type=$Node.Type
            Ink=('{0:X6}' -f ($ink -band 0xffffff)); InkAt=$positions[$ink].ToString()
            Ground=('{0:X6}' -f ($palette[0].Key -band 0xffffff)); GroundAt=$positions[$palette[0].Key].ToString()
            Contrast=[Math]::Round($ratio,3); Pass=$ratio -ge 4.5 }
    }
}

function Save-KitPageAccessibility([IntPtr]$Window, $Run, [string]$Page, [string]$Folder, [switch]$Contrast) {
    Focus-KitPictureWindow $Window $Run.Process.Id
    # UI Automation exposes rows while their entrance transition still blends the ink with the background.
    if ($Contrast) { Start-Sleep -Milliseconds 800 }
    $target = New-Folder (Join-Path $Folder $Page)
    $picture = Join-Path $target 'page.png'
    Save-KitWindow $Window $picture
    [KitDesktop]::WindowFacts($Window) | Set-Content -LiteralPath (Join-Path $target 'window.txt')
    $nodes = @(Get-KitVisibleReadingNodes $Window)
    if (!$Contrast) {
        Compare-KitReadingOrder $nodes $target
        return
    }
    $bitmap = [Drawing.Bitmap]::new($picture)
    try {
        # Sample labels and in-control ink near the visible content rather than the frame or sidebar.
        $samples = @(foreach ($node in $nodes) {
            if ($node.Width * $node.Height -gt 40000 -or $node.Height -lt 10 -or $node.Width -lt 12 -or
                $node.Type -notin 'ControlType.Text','ControlType.Button','ControlType.Hyperlink','ControlType.TabItem',
                    'ControlType.CheckBox','ControlType.ListItem','ControlType.Image') { continue }
            Measure-KitContrastInk $bitmap $node
        })
    } finally { $bitmap.Dispose() }
    if (!$samples.Count) { throw 'No drawn ink was measurable.' }
    $samples | Export-Csv -LiteralPath (Join-Path $target 'contrast.csv') -NoTypeInformation -Encoding UTF8
    $failed = @($samples | Where-Object { !$_.Pass })
    if ($failed.Count) { throw "Below 4.5:1 in $($failed.Count) of $($samples.Count) samples." }
}

function Invoke-KitPageAccessibility([string]$Variant, [string]$Theme = 'system') {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    Set-KitLauncherProfile 'original' 'dx9'
    $run = Start-KitDesktopLauncher (Get-KitStartTarget)
    $failures = [Collections.Generic.List[string]]::new()
    try {
        $window = Get-KitLauncherWindow $run.Process
        Wait-KitHome $window
        foreach ($width in 1440,1100) {
            $height = if ($width -eq 1440) { 900 } else { 700 }
            $variantResults = New-Folder (Join-Path $Results "$Theme-${width}x$height")
            $variantResults = New-Folder (Join-Path $variantResults $Variant)
            [KitDesktop]::SizeSurfaceWindow($window,$width,$height)
            foreach ($page in @(
                @{Name='Home'; Item='HomeItem'; Witness='HeroTitle'},
                @{Name='Servers'; Item='ServersItem'; Witness='SearchBox'},
                @{Name='Hosting'; Item='HostingTab'; Witness='HostingNewServer'},
                @{Name='Library'; Item='LibraryItem'; Witness='DemosSection'},
                @{Name='Configs'; Item='ConfigsItem'; Witness='ConfigsCheckConfig'}
            )) {
                try {
                    Focus-KitPictureWindow $window $run.Process.Id
                    Invoke-KitControl $window $page.Item
                    if ($page.Name -eq 'Servers') {
                        # The Servers sidebar item remembers Hosting across page visits.
                        $scopes = Wait-KitCondition { Find-KitControl $window 'Scopes' } 8 'the server scopes'
                        Invoke-KitControl $scopes 'All' -Name
                    }
                    Wait-KitCondition { Find-KitControl $window $page.Witness } 12 $page.Name | Out-Null
                    Save-KitPageAccessibility $window $run $page.Name $variantResults -Contrast:($Variant -eq 'contrast')
                } catch { $failures.Add("$Theme ${width}x${height} $($page.Name). $($_.Exception.Message)") }
            }
            $settings = Open-KitSettings $window
            try {
                foreach ($pane in 'General','Display','Game Data','Privacy','Updates','Advanced','About') {
                    try {
                        Invoke-KitControl (Find-KitControl $settings 'Panes') $pane -Name
                        Start-Sleep -Milliseconds 350
                        Save-KitPageAccessibility $settings $run "Settings - $pane" $variantResults -Contrast:($Variant -eq 'contrast')
                    } catch { $failures.Add("$Theme ${width}x${height} Settings $pane. $($_.Exception.Message)") }
                }
            } finally {
                [KitDesktop]::CloseOwnedWindow($settings)
                Wait-KitCondition { $settings -notin [KitDesktop]::VisibleProcessWindows($run.Process.Id) } 8 'Settings to close' | Out-Null
            }
        }
    } finally { Stop-KitLauncher $run $Results -RequireCleanExit }
    if ($failures.Count) {
        $failures | Set-Content -LiteralPath (Join-Path $Results "$Theme-$Variant-findings.txt")
        throw ($failures -join ' ')
    }
}

function Set-KitContrastTheme([string]$Theme) {
    Start-Process 'ms-settings:easeofaccess-highcontrast'
    $settings = Wait-KitCondition {
        $handle = [KitDesktop]::GetForegroundWindow()
        if ($handle -ne [IntPtr]::Zero) {
            $node = [Windows.Automation.AutomationElement]::FromHandle($handle)
            if ($node.Current.Name -eq 'Settings') { return $node }
        }
    } 20 'Windows Accessibility Settings'
    $combo = Wait-KitCondition {
        $pattern = [Windows.Automation.PropertyCondition]::new(
            [Windows.Automation.AutomationElement]::ControlTypeProperty, [Windows.Automation.ControlType]::ComboBox)
        $visible = @($settings.FindAll([Windows.Automation.TreeScope]::Descendants,$pattern) |
            Where-Object { !$_.Current.IsOffscreen })
        $named = $visible | Where-Object { $_.Current.Name -match 'Contrast themes' } | Select-Object -First 1
        if ($named) { return $named }
        if ($visible.Count -eq 1) { return $visible[0] }
    } 20 'Windows Settings contrast selector'
    $selected = $combo.GetCurrentPattern([Windows.Automation.SelectionPattern]::Pattern)
    $enabled = $Theme -ne 'None'
    if ($Theme -notin @($selected.Current.GetSelection() | ForEach-Object { $_.Current.Name }) -or
            [KitDesktop]::HighContrastEnabled() -ne $enabled) {
        $expand = $combo.GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
        $expand.Expand()
        $choice = Wait-KitCondition {
            $match = [Windows.Automation.PropertyCondition]::new(
                [Windows.Automation.AutomationElement]::NameProperty, $Theme)
            [Windows.Automation.AutomationElement]::RootElement.FindAll([Windows.Automation.TreeScope]::Descendants,$match) |
                Where-Object { !$_.Current.IsOffscreen -and $_.Current.ControlType.ProgrammaticName -in 'ControlType.ListItem','ControlType.MenuItem' } |
                Select-Object -First 1
        } 12 "$Theme on the contrast selector"
        $option = $null
        if ($choice.TryGetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern,[ref]$option)) { $option.Select() }
        if ($Theme -notin @($selected.Current.GetSelection() | ForEach-Object { $_.Current.Name })) {
            $combo.SetFocus()
            if ($expand.Current.ExpandCollapseState -ne [Windows.Automation.ExpandCollapseState]::Expanded) { $expand.Expand() }
            [KitDesktop]::Tap(36)
            $index = [array]::IndexOf(@('None','Aquatic','Desert','Dusk','Night sky'), $Theme)
            for ($i = 0; $i -lt $index; $i++) { [KitDesktop]::Tap(40) }
            [KitDesktop]::Tap(13)
        } elseif ($expand.Current.ExpandCollapseState -eq [Windows.Automation.ExpandCollapseState]::Expanded) {
            [KitDesktop]::Tap(13)
        }
        $apply = Wait-KitCondition {
            $match = [Windows.Automation.PropertyCondition]::new(
                [Windows.Automation.AutomationElement]::NameProperty, 'Apply')
            $settings.FindAll([Windows.Automation.TreeScope]::Descendants,$match) |
                Where-Object { !$_.Current.IsOffscreen -and $_.Current.IsEnabled -and $_.Current.ControlType.ProgrammaticName -eq 'ControlType.Button' } |
                Select-Object -First 1
        } 12 "Apply $Theme"
        $apply.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
        [void](Wait-KitCondition { [KitDesktop]::HighContrastEnabled() -eq $enabled } 18 "$Theme system contrast flag")
        Start-Sleep -Seconds 3
    }
    if ($Theme -notin @($selected.Current.GetSelection() | ForEach-Object { $_.Current.Name })) {
        throw "Windows Settings did not select $Theme"
    }
    $windowPattern = $null
    if ($settings.TryGetCurrentPattern([Windows.Automation.WindowPattern]::Pattern,[ref]$windowPattern)) { $windowPattern.Close() }
}


function Invoke-KitContrastSamples {
    Initialize-KitLauncherDesktop
    if (!(Test-KitOfflineArmRehearsal)) {
        if (![KitDesktop]::HighContrastEnabled()) {
            throw [NotSupportedException]::new('Select a Windows contrast theme before running this step on a PC.')
        }
        Invoke-KitPageAccessibility 'contrast' 'current-contrast'
        return
    }
    if ([KitDesktop]::HighContrastEnabled()) {
        throw 'The offline scratch account must start with its ordinary theme.'
    }
    $failures = foreach ($theme in 'Night sky','Desert') {
        try {
            Set-KitContrastTheme $theme
            Invoke-KitPageAccessibility 'contrast' $theme
        } catch { $_.Exception.Message }
        finally {
            if ([KitDesktop]::HighContrastEnabled()) { Set-KitContrastTheme 'None' }
        }
    }
    if ($failures) { throw ($failures -join ' ') }
}

function Invoke-KitSteamRoomPicture {
    Initialize-KitLauncherDesktop
    $LauncherHome = New-Folder (Join-Path $Private 'steam-room-profile')
    New-Folder (Join-Path $LauncherHome 'launcher') | Out-Null
    New-Folder (Join-Path $Private 'steam-room-folders') | Out-Null
    $settings = Get-KitLauncherSettings
    $settings.COD2_UNBOUND_TEST_SETUP_STATE = 'data-steam-room'
    $settings.COD2_UNBOUND_TEST_SETUP_ROOT = Join-Path $Private 'steam-room-folders'
    $run = Start-KitProcess (Get-KitStartTarget) '' $LauncherHome $settings
    try {
        $window = Get-KitLauncherWindow $run.Process
        $message = 'There isn' + [char]0x2019 + 't enough room where Steam installs games. The download needs about 4 GB of free space. Free some space, or choose another drive in Steam.'
        Wait-KitCondition { Find-KitControl $window $message -Name -AllowOffscreen } 15 'the rounded Setup free-space warning' | Out-Null
        foreach ($width in 1440,1100) {
            $height = if ($width -eq 1440) { 900 } else { 700 }
            $dir = New-Folder (Join-Path $Results "${width}x$height")
            [KitDesktop]::SizeSurfaceWindow($window,$width,$height)
            Focus-KitPictureWindow $window $run.Process.Id
            Save-KitWindow $window (Join-Path $dir 'steam-room.png')
            Compare-KitReadingOrder @(Get-KitVisibleReadingNodes $window) $dir
        }
    } finally { Stop-KitLauncher $run $Results -RequireCleanExit }
}
