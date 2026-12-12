function Set-KitExpertField([IntPtr]$Window, [string]$Label, [string]$Text) {
    $edit = Wait-KitCondition {
        foreach ($control in Get-KitControls $Window $Label -Name -AllowOffscreen) {
            $pattern = $null
            if ($control.TryGetCurrentPattern([Windows.Automation.ValuePattern]::Pattern, [ref]$pattern)) {
                return $pattern
            }
            $condition = [Windows.Automation.PropertyCondition]::new(
                [Windows.Automation.AutomationElement]::ControlTypeProperty, [Windows.Automation.ControlType]::Edit)
            $child = $control.FindFirst([Windows.Automation.TreeScope]::Descendants, $condition)
            if ($child -and $child.TryGetCurrentPattern([Windows.Automation.ValuePattern]::Pattern, [ref]$pattern)) {
                return $pattern
            }
        }
    } 10 "the Expert edit field $Label"
    $edit.SetValue($Text)
}

function Select-KitExpertComparison([IntPtr]$Window, [string]$Source) {
    $choices = Wait-KitCondition {
        foreach ($control in Get-KitControls $Window 'Compare with' -Name -AllowOffscreen) {
            $pattern = $null
            if ($control.TryGetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern, [ref]$pattern)) {
                return $pattern
            }
        }
    } 10 'the Compare with list'
    $choices.Expand()
    Invoke-KitControl $Window $Source -Name
    $marker = [string][char]0x25C6 + " Compare markers show $Source" + [char]0x2019 + 's values'
    Wait-KitCondition { Find-KitControl $Window $marker -Name -AllowOffscreen } 10 'the comparison marker' | Out-Null
}

function Read-KitExpertFiles([string]$Profile) {
    $config = Join-Path $Profile 'config_mp.cfg'
    $metadata = Join-Path $Profile 'studio.json'
    $saved = if ([IO.File]::Exists($metadata)) { [IO.File]::ReadAllText($metadata) | ConvertFrom-Json }
    [ordered]@{
        ConfigLines = @([IO.File]::ReadAllLines($config) | Where-Object { $_ -match '^\s*seta?\s+(sensitivity|m_filter)\s' })
        Locks = @($saved.locks | Where-Object { $_ })
        Note = $saved.notes.sensitivity
    }
}

function Save-KitExpertNote([IntPtr]$Window, [string]$Note) {
    $owner = [KitDesktop]::WindowPid($Window)
    Focus-KitPictureWindow $Window $owner
    $button = Wait-KitCondition {
        Find-KitControl $Window 'Add the note on Mouse speed' -Name
    } 8 'the note button on Mouse speed'
    $bounds = $button.Current.BoundingRectangle
    $x = [int]($bounds.Left + $bounds.Width / 2)
    $y = [int]($bounds.Top + $bounds.Height / 2)
    if ($bounds.IsEmpty -or -not [KitDesktop]::ClickSurface($Window, $x, $y, $true)) {
        throw 'The pointer could not open the note on the owned Expert row.'
    }
    $editor = Wait-KitCondition {
        foreach ($handle in [KitDesktop]::VisibleProcessWindows($owner)) {
            foreach ($control in Get-KitControls $handle 'Note on Mouse speed' -Name) {
                $pattern = $null
                if ($control.TryGetCurrentPattern([Windows.Automation.ValuePattern]::Pattern, [ref]$pattern)) { return $pattern }
            }
        }
    } 8 'the visible note editor'
    $save = Wait-KitCondition {
        foreach ($handle in [KitDesktop]::VisibleProcessWindows($owner)) {
            foreach ($control in Get-KitControls $handle 'Save note' -Name -AllowOffscreen) {
                $pattern = $null
                if ($control.TryGetCurrentPattern([Windows.Automation.InvokePattern]::Pattern, [ref]$pattern)) { return $pattern }
            }
        }
    } 8 'the note flyout Save action'
    $editor.SetValue($Note)
    $save.Invoke()
}

function Invoke-KitExpertLoadout {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    $run = $null
    try {
        Set-KitLauncherProfile 'original' 'dx9'
        $mine = Join-Path $LauncherHome 'main\players\kit'
        $theirs = New-Folder (Join-Path $LauncherHome 'main\players\comparison')
        @('seta sensitivity "2.5"', 'seta m_filter "0"') |
            Set-Content -LiteralPath (Join-Path $mine 'config_mp.cfg') -Encoding ASCII
        @('seta sensitivity "4.5"', 'seta m_filter "1"') |
            Set-Content -LiteralPath (Join-Path $theirs 'config_mp.cfg') -Encoding ASCII
        $note = 'Use this mouse speed for the private kit check.'
        $evidence = Join-Path $Results 'expert-loadout.json'
        $record = [ordered]@{ Before=(Read-KitExpertFiles $mine); Comparison=(Read-KitExpertFiles $theirs) }
        foreach ($phase in 'edit','reopen') {
            $run = Start-KitDesktopLauncher $exe
            $window = Get-KitLauncherWindow $run.Process
            Wait-KitHome $window
            Open-KitApprovalConfigs $window
            Invoke-KitControl $window 'Expert' -Name
            Set-KitExpertField $window 'Find a setting' 'm_filter'
            if ($phase -eq 'edit') {
                Select-KitExpertComparison $window 'comparison'
                $takeFilter = 'Take comparison' + [char]0x2019 + 's Smooth mouse movement, On'
                Wait-KitCondition { Find-KitControl $window $takeFilter -Name -AllowOffscreen } 10 'an enabled comparison action for filtering' | Out-Null
                Invoke-KitControl $window 'Lock Smooth mouse movement' -Name -AllowOffscreen
                $root = [Windows.Automation.AutomationElement]::FromHandle($window)
                $nameCondition = [Windows.Automation.PropertyCondition]::new(
                    [Windows.Automation.AutomationElement]::NameProperty, $takeFilter)
                $blocked = Wait-KitCondition {
                    $control = $root.FindFirst([Windows.Automation.TreeScope]::Descendants, $nameCondition)
                    if ($control -and -not $control.Current.IsEnabled) { $control }
                } 10 'the comparison action disabled by the lock'
                $record.LockedComparisonAction = $blocked.Current.Name
                $record.LockedComparisonEnabled = $blocked.Current.IsEnabled
                $record.AfterLock = Read-KitExpertFiles $mine
                Set-KitExpertField $window 'Find a setting' 'sensitivity'
                $takeSpeed = 'Take comparison' + [char]0x2019 + 's Mouse speed, 4.5'
                Invoke-KitControl $window $takeSpeed -Name -AllowOffscreen
                $record.TakenComparisonAction = $takeSpeed
                Wait-KitCondition { (Read-KitExpertFiles $mine).ConfigLines -contains 'seta sensitivity "4.5"' } 10 'the taken value on disk' | Out-Null
                $record.AfterTake = Read-KitExpertFiles $mine
                try {
                    Save-KitExpertNote $window $note
                    Wait-KitCondition { Find-KitControl $window $note -Name -AllowOffscreen } 10 'the saved note on the page' | Out-Null
                } catch { $record.NoteFailure = $_.Exception.Message }
                $record.AfterEdit = Read-KitExpertFiles $mine
            } else {
                $unlock = Wait-KitCondition { Find-KitControl $window 'Unlock Smooth mouse movement' -Name -AllowOffscreen } 10 'the lock after reopen'
                $record.ReopenedLockAction = $unlock.Current.Name
                Set-KitExpertField $window 'Find a setting' 'sensitivity'
                if (-not $record.NoteFailure) {
                    $savedNote = Wait-KitCondition { Find-KitControl $window $note -Name -AllowOffscreen } 10 'the note after reopen'
                    $record.ReopenedNote = $savedNote.Current.Name
                }
                $editor = Open-KitExpertText $window
                $shown = Get-KitAutomationText $editor
                $record.ReopenedEditorLines = @($shown -split '[\r\n]+' |
                    Where-Object { $_ -match '^\s*seta?\s+(sensitivity|m_filter)\s' })
                $record.ReopenedFiles = Read-KitExpertFiles $mine
            }
            $record | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $evidence -Encoding UTF8
            $current = $run
            $run = $null
            Stop-KitLauncher $current (New-Folder (Join-Path $Results $phase)) -RequireCleanExit
        }
        if ($record.NoteFailure) { throw "The note was not confirmed. $($record.NoteFailure)" }
        foreach ($saved in $record.AfterEdit, $record.ReopenedFiles) {
            if ($saved.ConfigLines -notcontains 'seta sensitivity "4.5"' -or $saved.ConfigLines -notcontains 'seta m_filter "0"' -or
                $saved.Locks -notcontains 'm_filter' -or $saved.Note -cne $note) {
                throw 'The private loadout did not retain the taken value, the unchanged locked setting and the note.'
            }
        }
        if ($record.ReopenedEditorLines -notcontains 'seta sensitivity "4.5"' -or
            $record.ReopenedEditorLines -notcontains 'seta m_filter "0"') {
            throw 'The reopened Expert text editor did not show both saved values.'
        }
    } finally {
        $record | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $Results 'expert-loadout.json') -Encoding UTF8
        try { if ($run) { Stop-KitLauncher $run $Results -RequireCleanExit } }
        finally { Remove-KitScratch $LauncherHome }
    }
}
