function Open-KitBinds([IntPtr]$Window) {
    Invoke-KitControl $Window 'ConfigsItem'
    Invoke-KitControl $Window 'ConfigsLoadout-kit'
    Invoke-KitControl $Window 'ConfigsBinds'
    Wait-KitCondition { Find-KitControl $Window 'Show binds as' -Name } 8 'the Binds view selector'
}

function Find-KitBindSearch([IntPtr]$Window) {
    $search = Find-KitControl $Window 'ConfigsFindBind'
    if ($search) {
        $edit = [Windows.Automation.PropertyCondition]::new(
            [Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::Edit)
        $search.FindFirst([Windows.Automation.TreeScope]::Descendants,$edit)
    }
}

function Select-KitBindSlot([IntPtr]$Window, [string]$Action, [string]$Slot) {
    $search = Wait-KitCondition { Find-KitBindSearch $Window } 8 'the bind filter field'
    $search.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).SetValue($Action)
    $label = "$Action, $Slot key, Add Key"
    Invoke-KitControl $Window $label -Name
    Wait-KitCondition {
        $focused = [Windows.Automation.AutomationElement]::FocusedElement
        if ($focused.Current.Name -like "$label*Press a key or mouse button*") { $focused }
    } 8 "capture for $Action, $Slot key"
}

function Find-KitMouseDpi([IntPtr]$Window) {
    $dpi = 'Your mouse' + [char]0x2019 + 's DPI'
    foreach ($node in Get-KitControls $Window $dpi -Name -AllowOffscreen) {
        $pattern = $null
        if ($node.TryGetCurrentPattern([Windows.Automation.RangeValuePattern]::Pattern,[ref]$pattern)) { return $pattern }
    }
}

function Invoke-KitBindInputs {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    Set-KitLauncherProfile 'original' 'dx9'
    $config = Join-Path $LauncherHome 'main\players\kit\config_mp.cfg'
    $mouseFailure = $null
    foreach ($phase in 'input','reopen') {
        $evidence = New-Folder (Join-Path $Results $phase)
        $appearance = if ($phase -eq 'input') { 'dark' } else { 'light' }
        $run = Start-KitDesktopLauncher $exe $appearance
        try {
            $window = Get-KitLauncherWindow $run.Process
            Wait-KitHome $window
            [KitDesktop]::SizeSurfaceWindow($window, 1440, 900)
            Focus-KitPictureWindow $window $run.Process.Id
            $modes = Open-KitBinds $window
            if ($phase -eq 'input') {
                Invoke-KitControl $modes 'List' -Name
                [void](Select-KitBindSlot $window 'Reload' 'primary')
                [KitDesktop]::Tap(118)
                Wait-KitCondition { Select-String -LiteralPath $config -Pattern '^bind\s+F7\s+"\+reload"\s*$' -Quiet } 8 'the F7 reload bind' | Out-Null
                $before = (Get-FileHash -LiteralPath $config).Hash
                [void](Select-KitBindSlot $window 'Reload' 'second')
                [KitDesktop]::Tap(27)
                Wait-KitCondition { Find-KitControl $window 'Reload, second key, Add Key' -Name } 8 'Escape to end capture' | Out-Null
                if ((Get-FileHash -LiteralPath $config).Hash -ne $before) { throw 'Escape changed the config.' }

                [void](Select-KitBindSlot $window 'Jump or stand' 'primary')
                [KitDesktop]::Tap(118)
                $replace = 'Use F7 for Jump or stand'
                Wait-KitCondition { Find-KitControl $window $replace -Name } 8 'the conflicting bind review' | Out-Null
                if ((Get-FileHash -LiteralPath $config).Hash -ne $before) { throw 'The config changed before approval.' }
                Save-KitWindow $window (Join-Path $evidence 'conflict.png')
                Invoke-KitControl $window $replace -Name
                Wait-KitCondition { Select-String -LiteralPath $config -Pattern '^bind\s+F7\s+"\+gostand"\s*$' -Quiet } 8 'the approved F7 jump bind' | Out-Null

                try {
                    [void](Select-KitBindSlot $window 'Jump or stand' 'second')
                    # Use the editor's background label so the input cannot
                    # also invoke the listening button.
                    $label = Wait-KitCondition { Find-KitControl $window 'Jump or stand' -Name } 8 'the jump action label'
                    $rect = $label.Current.BoundingRectangle
                    if ($rect.IsEmpty -or ![KitDesktop]::ClickSurface($window,
                            [int]($rect.Left + $rect.Width / 2), [int]($rect.Top + $rect.Height / 2), $true)) {
                        throw 'The Binds page could not receive the mouse press.'
                    }
                    Wait-KitCondition {
                        Select-String -LiteralPath $config -Pattern '^bind\s+MOUSE1\s+"\+gostand"\s*$' -Quiet
                    } 8 'the MOUSE1 jump bind' | Out-Null
                } catch {
                    $mouseFailure = $_.Exception.Message
                    Save-KitWindow $window (Join-Path $evidence 'mouse-capture-timeout.png')
                    if ([KitDesktop]::GetForegroundWindow() -eq $window) { [KitDesktop]::Tap(27) }
                }
            }
            Invoke-KitControl $modes 'Visual' -Name
            Wait-KitCondition { Find-KitControl $window 'PC keyboard' -Name } 8 'the keyboard drawing' | Out-Null
            if ($phase -eq 'input') {
                $dpi = Wait-KitCondition { Find-KitMouseDpi $window } 8 'the loadout DPI control'
                $dpi.SetValue(800)
            }
            Wait-KitCondition {
                $dpi = Find-KitMouseDpi $window
                $dpi -and $dpi.Current.Value -eq 800
            } 8 'the loadout DPI of 800' | Out-Null
            Save-KitWindow $window (Join-Path $evidence 'visual-binds.png')
            Select-String -LiteralPath $config -Pattern '^bind\s+(F7|MOUSE1)\s+' |
                ForEach-Object Line | Set-Content -LiteralPath (Join-Path $evidence 'saved-binds.txt')
        } finally { Stop-KitLauncher $run $evidence -RequireCleanExit }
    }
    if ($mouseFailure) { throw $mouseFailure }
}
