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

function Test-KitBindPointer([IntPtr]$Window, [string]$Config, [string]$Evidence) {
    $failures = @()
    foreach ($case in @(
        @{ Input='MOUSE1'; Action='Jump or stand'; Slot='second'; Command='+gostand'; Target='label' },
        @{ Input='MOUSE1'; Action='Reload'; Slot='primary'; Command='+reload'; Target='slot'; Conflict='Use Mouse 1 for Reload' },
        @{ Input='MOUSE2'; Action='Crouch'; Slot='primary'; Command='gocrouch'; Target='label' },
        @{ Input='MOUSE3'; Action='Melee attack'; Slot='primary'; Command='+melee'; Target='label' },
        @{ Input='MOUSE4'; Action='Throw frag grenade'; Slot='primary'; Command='+frag'; Target='label' },
        @{ Input='MWHEELUP'; Action='Move forward'; Slot='primary'; Command='+forward'; Target='label' }
    )) {
        $label = "$($case.Input)-$($case.Target)"
        try {
            $slot = Select-KitBindSlot $Window $case.Action $case.Slot
            $target = if ($case.Target -eq 'slot') { $slot } else {
                Wait-KitCondition { Find-KitControl $Window $case.Action -Name } 8 'the bind action label'
            }
            $rect = $target.Current.BoundingRectangle
            if ($rect.IsEmpty) { throw 'The bind target has no visible bounds.' }
            [KitDesktop]::SendBindPointer($Window,[int]($rect.Left + $rect.Width / 2),
                [int]($rect.Top + $rect.Height / 2),$case.Input)
            if ($case.Conflict -and (Select-String -LiteralPath $Config -Pattern '^bind\s+MOUSE1\s+"\+gostand"' -Quiet)) {
                Wait-KitCondition { Find-KitControl $Window $case.Conflict -Name } 5 'the mouse bind conflict' | Out-Null
                Invoke-KitControl $Window $case.Conflict -Name
            }
            $expected = '^bind\s+' + $case.Input + '\s+"' + [regex]::Escape($case.Command) + '"\s*$'
            Wait-KitCondition { Select-String -LiteralPath $Config -Pattern $expected -Quiet } 5 "the $label bind" | Out-Null
            "$label PASS" | Add-Content -LiteralPath (Join-Path $Evidence 'pointer-results.txt')
            Save-KitWindow $Window (Join-Path $Evidence "$label.png")
        } catch {
            $failures += "${label}: $($_.Exception.Message)"
            "$label FAIL $($_.Exception.Message)" | Add-Content -LiteralPath (Join-Path $Evidence 'pointer-results.txt')
            if ([KitDesktop]::GetForegroundWindow() -eq $Window) {
                Save-KitWindow $Window (Join-Path $Evidence "$label-timeout.png")
                [KitDesktop]::Tap(27)
            }
        }
    }
    $failures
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

                $mouseFailure = @(Test-KitBindPointer $window $config $evidence)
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
            Select-String -LiteralPath $config -Pattern '^bind\s+(F7|MOUSE[1-4]|MWHEELUP)\s+' |
                ForEach-Object Line | Set-Content -LiteralPath (Join-Path $evidence 'saved-binds.txt')
        } finally { Stop-KitLauncher $run $evidence -RequireCleanExit }
    }
    if ($mouseFailure) { throw ($mouseFailure -join ' ') }
}
