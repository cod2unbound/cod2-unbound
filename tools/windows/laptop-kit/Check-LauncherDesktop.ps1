function Initialize-KitLauncherDesktop {
    Initialize-KitDesktop
    Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
    [void][KitDesktop]::SetThreadDpiAwarenessContext([IntPtr](-4))
}

function Start-KitDesktopLauncher([string]$Exe, [string]$Appearance = 'system', [hashtable]$Settings) {
    $path = Join-Path $LauncherHome 'launcher\launcher-settings.json'
    $preferences = Get-Content -LiteralPath $path -Raw | ConvertFrom-Json
    $preferences | Add-Member -NotePropertyName appearance -NotePropertyValue $Appearance -Force
    $preferences | ConvertTo-Json | Set-Content -LiteralPath $path -Encoding ASCII
    if (-not $Settings) { $Settings = Get-KitLauncherSettings }
    Start-KitProcess $Exe '' $LauncherHome $Settings
}

function Invoke-KitQueuedNavigation {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    Set-KitLauncherProfile 'original' 'dx9'
    $listener = [Net.Sockets.UdpClient]::new([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
    $run = $null
    try {
        $endpoint = "127.0.0.1:$($listener.Client.LocalEndPoint.Port)"
        $cache = @{favorites=@($endpoint);cache=@(@{address=$endpoint;ping=0;players=@()
            fields=@{hostname='Offline navigation test';mapname='mp_toujane';protocol='118'}})}
        $cache | ConvertTo-Json -Depth 5 -Compress |
            Set-Content -LiteralPath (Join-Path $LauncherHome 'launcher\launcher-library.json') -Encoding ASCII
        $settings = Get-KitLauncherSettings
        $settings.COD2_UNBOUND_TEST_NAVIGATION_HOLD = '1'
        $trace = Join-Path $LauncherHome 'startup-timing.log'
        $run = Start-KitDesktopLauncher $exe 'dark' $settings
        $window = Get-KitLauncherWindow $run.Process
        Wait-KitHome $window
        Focus-KitPictureWindow $window $run.Process.Id
        $sidebar = (Find-KitControl $window 'ConfigsItem').Current.BoundingRectangle
        $x = [int]($sidebar.Left + $sidebar.Width / 2)
        $y = [int]($sidebar.Top + $sidebar.Height / 2)
        # A silent server is given up after 650 ms and a little more, so every request must come before that.
        $delays = @(0,100,300,600)
        $listItem = [Windows.Automation.PropertyCondition]::new(
            [Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ListItem)
        foreach ($trial in 0..19) {
            $pointer = $trial % 2 -eq 0
            $delay = $delays[[int][Math]::Floor($trial / 2) % $delays.Count]
            $qualified = $false
            foreach ($attempt in 1..3) {
                Focus-KitPictureWindow $window $run.Process.Id
                [KitDesktop]::Chord(17,50)
                $row = Wait-KitCondition {
                    $list = Find-KitControl $window 'ServerList'
                    if ($list) {
                        $list.FindAll([Windows.Automation.TreeScope]::Descendants,$listItem) | Where-Object {
                            $_.Current.Name -like 'Offline navigation test*' -and -not $_.Current.IsOffscreen
                        } | Select-Object -First 1
                    }
                } 8 'the offline server row'
                $row.SetFocus()
                [KitDesktop]::Chord(16,121)
                $command = Wait-KitCondition { Find-KitControl $window 'Refresh This Server' -Name } 8 'the refresh command'
                $action = $command.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern)
                if ($pointer) { [KitDesktop]::PointAtNavigation($window,$x,$y) }
                $before = @(Get-Content -LiteralPath $trace).Count
                $pending = [KitDesktop]::RequestPageOnRefresh($trace,$before,$window,$delay,$pointer)
                $action.Invoke()
                try { $sent = $pending.GetAwaiter().GetResult() }
                catch {
                    if ($_.Exception.GetBaseException().Message -notlike '*No input was issued*') { throw }
                    Start-Sleep -Milliseconds 1300
                    continue
                }
                Wait-KitCondition { Find-KitControl $window 'ConfigsCheckConfig' -AllowOffscreen } 8 'queued Configs page' | Out-Null
                $events = @(Get-Content -LiteralPath $trace | Select-Object -Skip $before)
                $start = $events | Where-Object { $_ -like '* server row refresh started' } | Select-Object -First 1
                $request = $events | Where-Object { $_ -like '* page requested Configs busy=True' } | Select-Object -First 1
                $finish = [Array]::FindIndex([string[]]$events,[Predicate[string]]{ param($line) $line -like '* server row refresh finished' })
                $open = [Array]::FindIndex([string[]]$events,[Predicate[string]]{ param($line) $line -like '* page opening Configs' })
                $from = if ($start) { [DateTimeOffset]::Parse(($start -split ' ',2)[0]) } else { $sent }
                $qualified = $start -and $sent -ge $from -and $request -and $finish -ge 0 -and $open -gt $finish
                [pscustomobject]@{Trial=$trial + 1;Pointer=$pointer;DelayMs=$delay;Attempt=$attempt
                    SentMs=[Math]::Round(($sent - $from).TotalMilliseconds,1);Queued=[bool]$qualified} |
                    Export-Csv -LiteralPath (Join-Path $Results 'navigation-trials.csv') -Append -NoTypeInformation
                if ($qualified) { break }
            }
            if (!$qualified) { throw "Trial $($trial + 1) did not prove that Configs waited for the command." }
        }
    } finally {
        $listener.Dispose()
        if ($run) { Stop-KitLauncher $run $Results -RequireCleanExit }
        Save-Text (Join-Path $LauncherHome 'startup-timing.log') (Join-Path $Results 'startup-timing.log')
    }
}

function Invoke-KitSheetDimming {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $setup = $LauncherHome
    $key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize'
    $system = (Get-ItemProperty -LiteralPath $key -Name AppsUseLightTheme -ErrorAction SilentlyContinue).AppsUseLightTheme
    $failures = foreach ($appearance in 'light','dark','system') {
        $directory = New-Folder (Join-Path $Results $appearance)
        $LauncherHome = New-KitLauncherTestHome $setup (New-Folder (Join-Path $Private $appearance))
        Set-KitLauncherProfile 'original' 'dx9'
        $run = Start-KitDesktopLauncher $exe $appearance
        try {
            $window = Get-KitLauncherWindow $run.Process
            Wait-KitHome $window
            [KitDesktop]::SizeSurfaceWindow($window, 1440, 900)
            Focus-KitPictureWindow $window $run.Process.Id
            [KitDesktop]::Chord(17,50)
            Wait-KitCondition { Find-KitControl $window 'SearchBox' } 12 'Servers' | Out-Null
            $beforePath = Join-Path $directory 'before.png'
            $afterPath = Join-Path $directory 'sheet.png'
            Save-KitWindow $window $beforePath
            Open-KitConnect $window
            Start-Sleep -Milliseconds 650
            Save-KitWindow $window $afterPath
            $before = [Drawing.Bitmap]::new($beforePath)
            $after = [Drawing.Bitmap]::new($afterPath)
            try {
                if ($before.Size -ne $after.Size) { throw 'The window resized during sampling.' }
                $y = [int]($before.Height * 0.53)
                $samples = foreach ($x in 31,($before.Width - 38)) {
                    $a = $before.GetPixel($x,$y)
                    $b = $after.GetPixel($x,$y)
                    $old = $a.R + $a.G + $a.B
                    $new = $b.R + $b.G + $b.B
                    [pscustomobject]@{ Appearance=$appearance; WindowsAppsUseLightTheme=$system; X=$x; Y=$y
                        Before=('{0},{1},{2}' -f $a.R,$a.G,$a.B); After=('{0},{1},{2}' -f $b.R,$b.G,$b.B)
                        Darkened=($new -lt $old -and $b.R -le $a.R -and $b.G -le $a.G -and $b.B -le $a.B) }
                }
                $samples | Export-Csv -LiteralPath (Join-Path $directory 'pixels.csv') -NoTypeInformation -Encoding UTF8
                if ($samples.Darkened -contains $false) { throw "The $appearance sheet did not darken both samples." }
            } finally { $before.Dispose(); $after.Dispose() }
            Invoke-KitControl $window 'Cancel' -Name
        } catch {
            "$appearance appearance. $($_.Exception.Message)"
        } finally { Stop-KitLauncher $run $directory }
    }
    if ($failures) { throw ($failures -join ' ') }
}

function Get-KitTabTrace([IntPtr]$Window, [string]$Page, [int]$Count, $Start, [int]$Owner,
        [int]$Delay = 140, [switch]$UntilWrap) {
    foreach ($attempt in 1..2) {
        Focus-KitPictureWindow $Window $Owner
        $Start.SetFocus()
        $rows = [Collections.Generic.List[object]]::new()
        foreach ($index in 0..$Count) {
            $front = [KitDesktop]::GetForegroundWindow()
            if ($front -ne $Window) {
                $ownerAtLoss = Get-KitForegroundOwner $front $Owner
                $ownedHandles = if ($ownerAtLoss -eq 'our launcher') { " Expected HWND=$Window, actual HWND=$front." }
                "$([DateTimeOffset]::UtcNow.ToString('O')) $Page attempt $attempt, Tab $index. Foreground: $ownerAtLoss.$ownedHandles" |
                    Add-Content -LiteralPath (Join-Path $Results 'tab-foreground-loss.txt') -Encoding UTF8
                break
            }
            $element = [Windows.Automation.AutomationElement]::FocusedElement
            if ($UntilWrap) {
                $identity = $element.GetRuntimeId() -join ','
                # The starting SelectorBar item is focused directly by UIA.
                # Use the first stop reached with Tab to measure the keyboard cycle.
                if ($index -eq 1) { $first = $identity }
                elseif ($index -gt 1 -and $identity -eq $first) { return $rows }
            }
            $focus = $element.Current
            $bounds = $focus.BoundingRectangle
            $rows.Add([pscustomobject]@{ Page=$Page; Tab=$index; Name=$focus.Name; Id=$focus.AutomationId
                Type=$focus.ControlType.ProgrammaticName; Focused=$focus.HasKeyboardFocus; Offscreen=$focus.IsOffscreen
                Left=$bounds.Left; Top=$bounds.Top; Width=$bounds.Width; Height=$bounds.Height })
            if ($index -lt $Count) {
                [KitDesktop]::Tap(9)
                Start-Sleep -Milliseconds $Delay
            }
        }
        if ($rows.Count -eq ($Count + 1)) {
            if ($UntilWrap) {
                $rows | Export-Csv -LiteralPath (Join-Path $Results 'tab-no-wrap.csv') -Append -NoTypeInformation -Encoding UTF8
                throw "The $Page Tab walk did not return to its first keyboard stop within $Count stops."
            }
            return $rows
        }
    }
    throw "The $Page window lost foreground in both Tab walks. See tab-foreground-loss.txt."
}

function Invoke-KitTabNames([int]$Width = 1440, [int]$Height = 900,
        [ValidateSet('system','dark','light')][string]$Appearance = 'system', [switch]$FocusPictures, [switch]$UntilWrap) {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    Set-KitLauncherProfile 'original' 'dx9'
    $run = Start-KitDesktopLauncher $exe $Appearance
    $receipt = Join-Path $Results 'tab-names.csv'
    $repeats = Join-Path $Results 'tab-settings-general.csv'
    $unnamed = $false
    try {
        $window = Get-KitLauncherWindow $run.Process
        Wait-KitHome $window
        [KitDesktop]::SizeSurfaceWindow($window, $Width, $Height)
        $pages = @(
            @{Name='Home'; Item='HomeItem'; Witness='HeroTitle'},
            @{Name='Servers'; Item='ServersItem'; Witness='SearchBox'},
            @{Name='Hosting'; Item='HostingTab'; Witness='HostingNewServer'},
            @{Name='Library'; Item='LibraryItem'; Witness='DemosSection'},
            @{Name='Configs'; Item='ConfigsItem'; Witness='ConfigsCheckConfig'}
        )
        foreach ($page in $pages) {
            Focus-KitPictureWindow $window $run.Process.Id
            $item = Wait-KitCondition { Find-KitControl $window $page.Item } 8 "the $($page.Name) navigation item"
            $area = $item.Current.BoundingRectangle
            if ($area.IsEmpty -or -not [KitDesktop]::ClickSurface($window,
                    [int]($area.Left + $area.Width / 2), [int]($area.Top + $area.Height / 2), $true)) {
                throw "The $($page.Name) navigation item could not receive a pointer click."
            }
            Wait-KitCondition { Find-KitControl $window $page.Witness -AllowOffscreen } 12 $page.Name | Out-Null
            $start = Wait-KitCondition { Find-KitControl $window 'SettingsItem' } 8 'the Settings sidebar item'
            $limit = if ($UntilWrap) { 180 } else { 12 }
            $rows = @(Get-KitTabTrace $window $page.Name $limit $start $run.Process.Id -UntilWrap:$UntilWrap)
            $rows | Export-Csv -LiteralPath $receipt -Append -NoTypeInformation -Encoding UTF8
            if ($FocusPictures) { Save-KitWindow $window (Join-Path $Results "focus-$($page.Name).png") }
            if ($rows.Where({ !$_.Name -or !$_.Focused }).Count -or $rows[0].Id -ne 'SettingsItem') { $unnamed = $true }
        }
        $settingsWindow = Open-KitSettings $window
        try {
            $selector = Find-KitControl $settingsWindow 'Panes'
            foreach ($name in 'General','Display','Game Data','Privacy','Updates','Advanced','About') {
                Invoke-KitControl $selector $name -Name
                $item = Find-KitControl $selector $name -Name
                $limit = if ($UntilWrap) { 180 } else { 10 }
                $rows = @(Get-KitTabTrace $settingsWindow "Settings / $name" $limit $item $run.Process.Id -UntilWrap:$UntilWrap)
                $rows | Export-Csv -LiteralPath $receipt -Append -NoTypeInformation -Encoding UTF8
                if ($FocusPictures) { Save-KitWindow $settingsWindow (Join-Path $Results "focus-settings-$name.png") }
                if ($rows.Where({ !$_.Name -or !$_.Focused }).Count -or $rows[0].Name -ne $name) { $unnamed = $true }
            }
        } finally { [KitDesktop]::CloseOwnedWindow($settingsWindow) }
        foreach ($delay in 70,140,300) {
            Wait-KitCondition {
                $settingsWindow -notin [KitDesktop]::VisibleProcessWindows($run.Process.Id)
            } 8 'the previous Settings window to close' | Out-Null
            Focus-KitPictureWindow $window $run.Process.Id
            # Open Settings as a shell navigation completes, then vary the Tab cadence.
            $key = if ($delay -eq 140) { 49 } else { 52 }
            [KitDesktop]::Chord(17,$key)
            $settingsWindow = Open-KitSettings $window
            try {
                $selector = Wait-KitCondition { Find-KitControl $settingsWindow 'Panes' } 8 'the Settings sections'
                Invoke-KitControl $selector 'General' -Name
                $general = Wait-KitCondition { Find-KitControl $selector 'General' -Name } 8 'General settings'
                $rows = @(Get-KitTabTrace $settingsWindow "Settings / General ($delay ms)" 5 $general $run.Process.Id $delay)
                $rows | Export-Csv -LiteralPath $repeats -Append -NoTypeInformation -Encoding UTF8
                if ($rows.Where({ !$_.Name -or !$_.Focused }).Count -or $rows[0].Name -ne 'General') { $unnamed = $true }
            } finally { [KitDesktop]::CloseOwnedWindow($settingsWindow) }
        }
    } finally {
        Stop-KitLauncher $run $Results
        Save-Text (Join-Path $LauncherHome 'startup-timing.log') (Join-Path $Results 'startup-timing.log')
    }
    if ($unnamed) { throw 'A Tab target was unnamed or the starting control did not receive focus. See tab-names.csv.' }
}

function Find-KitActivatedLauncher([string]$Exe, [DateTime]$Since, [int]$Session) {
    Get-Process -Name 'CoD2Unbound.Windows' -ErrorAction SilentlyContinue | Where-Object {
        $_.Path -ieq $Exe -and $_.StartTime -ge $Since -and $_.SessionId -eq $Session
    } | Sort-Object StartTime | Select-Object -First 1
}

function Find-KitShellControl([string[]]$Hosts, [string[]]$Names, [scriptblock]$InScope) {
    $handles = @([KitDesktop]::VisibleShellWindows($Hosts))
    $front = [KitDesktop]::GetForegroundWindow()
    if ($front -ne [IntPtr]::Zero -and $front -notin $handles) {
        $shell = Get-Process -Name $Hosts -ErrorAction SilentlyContinue
        if ([KitDesktop]::WindowPid($front) -in $shell.Id) { $handles += $front }
    }
    foreach ($handle in $handles) {
        if ($InScope -and !(& $InScope $handle)) { continue }
        try {
            foreach ($name in $Names) {
                $item = Find-KitControl $handle $name -Name
                if ($item) { return @{ Window=$handle; Item=$item } }
            }
        } catch [Windows.Automation.ElementNotAvailableException] { }
        catch [Runtime.InteropServices.COMException] { }
    }
}

function Click-KitShellControl($Target) {
    $point = [Windows.Point]::new(0,0)
    if (!$Target.Item.TryGetClickablePoint([ref]$point)) {
        $area = $Target.Item.Current.BoundingRectangle
        if ($area.IsEmpty) { throw 'The Windows shell control has no clickable area.' }
        $point = [Windows.Point]::new(($area.Left + $area.Width / 2),($area.Top + $area.Height / 2))
    }
    if ([KitDesktop]::ClickSurface($Target.Window,[int]$point.X,[int]$point.Y,$false)) { return }
    throw 'Pointer input did not reach the exact Windows shell control.'
}

function Invoke-KitShellChoice($Target, [switch]$Select) {
    $action = $null
    if ($Select -and $Target.Item.TryGetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern,[ref]$action)) {
        $action.Select()
    } elseif ($Target.Item.TryGetCurrentPattern([Windows.Automation.InvokePattern]::Pattern,[ref]$action)) {
        $action.Invoke()
    } else { Click-KitShellControl $Target }
}

function Assert-KitShellAssociation([string]$Class, [string]$Exe) {
    $command = Get-Item -LiteralPath "HKCU:\Software\Classes\$Class\shell\open\command"
    if ($command.GetValue('') -ine ('"{0}" "%1"' -f $Exe)) {
        throw 'The Test shell association points to a different program.'
    }
}

function Get-KitExplorerFolder([string]$Folder, [string]$SelectFile) {
    $shell = New-Object -ComObject Shell.Application
    $windows = $null
    try {
        $windows = $shell.Windows()
        foreach ($view in $windows) {
            try {
                $uri = $null
                if ([Uri]::TryCreate([string]$view.LocationURL,[UriKind]::Absolute,[ref]$uri) -and
                    $uri.IsFile -and $uri.LocalPath.TrimEnd('\') -ieq $Folder) {
                    if ($SelectFile) {
                        $document = $view.Document
                        $item = $document.Folder.ParseName([IO.Path]::GetFileName($SelectFile))
                        if (!$item -or $item.Path -ine $SelectFile) { return }
                        # Select, deselect others, ensure visible, and give the item focus.
                        $document.SelectItem($item, 29)
                        $selected = $document.SelectedItems()
                        if ($selected.Count -ne 1 -or $selected.Item(0).Path -ine $SelectFile -or
                            $document.FocusedItem.Path -ine $SelectFile) { return }
                    }
                    return [IntPtr][long]$view.HWND
                }
            } finally { [void][Runtime.InteropServices.Marshal]::ReleaseComObject($view) }
        }
    } finally {
        if ($windows) { [void][Runtime.InteropServices.Marshal]::ReleaseComObject($windows) }
        [void][Runtime.InteropServices.Marshal]::ReleaseComObject($shell)
    }
}

function Open-KitExplorerSelection([string]$File) {
    $folder = Split-Path $File -Parent
    $name = Split-Path $File -Leaf
    $explorer = Join-Path $env:SystemRoot 'explorer.exe'
    $null = Start-Process $explorer -ArgumentList ('/select,"{0}"' -f $File)
    $window = Wait-KitCondition { Get-KitExplorerFolder $folder } 15 'the Explorer window for the private kit folder'
    $script:KitExplorerWindow = $window
    $script:KitExplorerFolder = $folder
    Focus-KitPictureWindow $window ([KitDesktop]::WindowPid($window))
    if ([IO.Path]::GetExtension($File) -ieq '.lnk') {
        Wait-KitCondition { Get-KitExplorerFolder $folder $File } 8 'the exact shortcut selection in Explorer' | Out-Null
        if ([KitDesktop]::GetForegroundWindow() -ne $window) { throw 'The kit Explorer window lost foreground.' }
        return $window
    }
    $fileItem = Wait-KitCondition {
        foreach ($label in $name,([IO.Path]::GetFileNameWithoutExtension($name))) {
            $entry = Find-KitControl $window $label -Name
            $selected = $null
            if ($entry -and $entry.TryGetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern,[ref]$selected) -and
                $selected.Current.IsSelected) { return $entry }
        }
    } 8 'the selected kit file'
    $fileItem.SetFocus()
    if ([KitDesktop]::GetForegroundWindow() -ne $window) { throw 'The kit Explorer window lost foreground.' }
    $window
}

function Open-KitExplorerFile([string]$File, [string]$Class, [string]$Exe) {
    Assert-KitShellAssociation $Class $Exe
    $extension = [IO.Path]::GetExtension($File)
    $userChoice = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\$extension\UserChoice"
    $default = Get-ItemPropertyValue -LiteralPath $userChoice -Name ProgId -ErrorAction SilentlyContinue
    $window = Open-KitExplorerSelection $File
    [KitDesktop]::Chord(16,121)
    $hosts = @('explorer','OpenWith','ShellExperienceHost','ShellHost')
    $shellScope = {
        param($handle)
        if ($handle -eq $window -or [KitDesktop]::IsOwnedWindow($handle,$window)) { return $true }
        $front = [KitDesktop]::GetForegroundWindow()
        $chooser = Get-Process -Name 'OpenWith' -ErrorAction SilentlyContinue
        if ($handle -eq $front -and [KitDesktop]::WindowPid($handle) -in $chooser.Id) { return $true }
        [KitDesktop]::WindowClass($handle) -in '#32768','Xaml_WindowedPopupClass' -and
            [KitDesktop]::WindowPid($handle) -eq [KitDesktop]::WindowPid($window) -and $front -in $window,$handle
    }
    $openWith = @('Open with','Open with >','Open with...',('Open with' + [char]0x2026))
    $menu = Wait-KitCondition {
        $command = Find-KitShellControl $hosts $openWith $shellScope
        if ($command) { $command } else { Find-KitShellControl $hosts @('Show more options') $shellScope }
    } 8 'Open with for the selected kit file'
    'Found the Open with command for the private selection.' | Set-Content -LiteralPath (Join-Path $directory 'shell-route.txt')
    if ($menu.Item.Current.Name -eq 'Show more options') {
        $menu.Item.SetFocus()
        [KitDesktop]::Tap(13)
        $menu = Wait-KitCondition {
            Find-KitShellControl $hosts $openWith $shellScope
        } 8 'the full Explorer Open with menu'
    }
    $expand = $null
    if ($menu.Item.TryGetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern,[ref]$expand)) {
        $expand.Expand()
    } else {
        $menu.Item.SetFocus()
        [KitDesktop]::Tap(39)
    }
    $entry = Wait-KitCondition {
        Find-KitShellControl $hosts @($FixtureName,'Choose another app','Choose an app','Choose another app...') $shellScope
    } 8 'CoD2 Unbound Test or Choose another app'
    $usedChooser = $entry.Item.Current.Name -ne $FixtureName
    if ($usedChooser) {
        'Opened the one-time app chooser.' | Add-Content -LiteralPath (Join-Path $directory 'shell-route.txt')
        Invoke-KitShellChoice $entry
        $entry = Wait-KitCondition { Find-KitShellControl $hosts @($FixtureName) $shellScope } 8 'CoD2 Unbound Test in Open with'
    }
    Invoke-KitShellChoice $entry -Select:$usedChooser
    $dialog = if ($usedChooser) {
        Wait-KitCondition { Find-KitShellControl $hosts @('Just once','Only once','OK') $shellScope } 8 'the one-time Open with action'
    } else {
        Find-KitShellControl $hosts @('Just once','Only once','OK') $shellScope
    }
    if ($dialog -and (Find-KitControl $dialog.Window $FixtureName -Name)) {
        # Windows 11 offers Just once. Windows 10 uses OK with an optional default checkbox.
        $toggle = $null
        $checkbox = [Windows.Automation.PropertyCondition]::new(
            [Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::CheckBox)
        $root = [Windows.Automation.AutomationElement]::FromHandle($dialog.Window)
        $always = $root.FindAll([Windows.Automation.TreeScope]::Descendants,$checkbox) |
            Where-Object {$_.Current.Name -like 'Always use this app to open*'} | Select-Object -First 1
        if ($always -and (!$always.TryGetCurrentPattern([Windows.Automation.TogglePattern]::Pattern,[ref]$toggle) -or
            $toggle.Current.ToggleState -ne [Windows.Automation.ToggleState]::Off)) {
            throw 'Explorer did not confirm that it will keep the current default app.'
        }
        Invoke-KitShellChoice $dialog
    } elseif ($usedChooser) {
        throw 'The one-time Open with action is outside the chooser for the Test launcher.'
    }
    $after = Get-ItemPropertyValue -LiteralPath $userChoice -Name ProgId -ErrorAction SilentlyContinue
    if ($after -cne $default) { throw 'Open with unexpectedly changed the default app for the Test extension.' }
    "Explorer selected $FixtureName for the kit file." | Add-Content -LiteralPath (Join-Path $directory 'shell-route.txt')
}

function Close-KitExplorerFile {
    if ($script:KitExplorerWindow -and
        (Get-KitExplorerFolder $script:KitExplorerFolder) -eq $script:KitExplorerWindow) {
        [KitDesktop]::CloseOwnedWindow($script:KitExplorerWindow)
    }
    $script:KitExplorerWindow = $null
    $script:KitExplorerFolder = $null
}

function Get-KitShellArrival([string]$Exe, [DateTime]$Since) {
    $session = [Diagnostics.Process]::GetCurrentProcess().SessionId
    Wait-KitCondition {
        $front = [KitDesktop]::GetForegroundWindow()
        if (!$front) { return }
        $process = Get-Process -Id ([KitDesktop]::WindowPid($front)) -ErrorAction SilentlyContinue
        if ($process -and $process.Path -ieq $Exe -and $process.SessionId -eq $session -and $process.StartTime -ge $Since) {
            @{ Window=$front; Process=$process }
        }
    } 35 'the installed Test launcher in the foreground after Windows opened it'
}

function Close-KitActivationSheet([IntPtr]$Window, [int]$ProcessId) {
    $dismiss = if (Find-KitControl $Window 'Cancel' -Name) { 'Cancel' } else { 'Close' }
    $tracePath = Join-Path $LauncherHome 'startup-timing.log'
    $beforeDismiss = @(Get-Content -LiteralPath $tracePath).Count
    Invoke-KitControl $Window $dismiss -Name
    # UI Automation Invoke returns while the dialog is still animating out.
    Wait-KitCondition {
        Select-String -LiteralPath $tracePath -SimpleMatch " $ProcessId sheet finished kind=" |
            Where-Object LineNumber -gt $beforeDismiss | Select-Object -First 1
    } 8 'the activation sheet to finish closing' | Out-Null
}

function Stop-KitShellLauncher([string]$Exe, [DateTime]$Since) {
    $session = [Diagnostics.Process]::GetCurrentProcess().SessionId
    $process = Find-KitActivatedLauncher $Exe $Since $session
    if (!$process) { return }
    $front = [KitDesktop]::GetForegroundWindow()
    if ($front -and [KitDesktop]::WindowPid($front) -eq $process.Id -and
        (Find-KitControl $front 'SettingsUpdatesPane' -AllowOffscreen)) {
        [KitDesktop]::CloseOwnedWindow($front)
        Start-Sleep -Milliseconds 350
    }
    $process.Refresh()
    [void]$process.CloseMainWindow()
    if (!$process.WaitForExit(12000)) {
        $process.Kill()
        [void]$process.WaitForExit(8000)
        throw 'The shell-started Test launcher did not close cleanly.'
    }
}

function Invoke-KitStartMenu {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    if (!(Test-KitFixtureLaunchRecord)) { throw 'Install the Test launcher and its private settings first.' }
    $trace = Join-Path $LauncherHome 'startup-timing.log'
    $hosts = @('StartMenuExperienceHost','ShellExperienceHost','ShellHost','SearchHost','SearchApp','SearchUI')
    $usedShortcutFallback = $false
    foreach ($mode in 'closed','running') {
        $since = Get-Date
        $run = $null
        try {
            if ($mode -eq 'running') {
                $run = Start-KitDesktopLauncher $exe
                $window = Get-KitLauncherWindow $run.Process
                Wait-KitHome $window
                if (![KitDesktop]::RequestMinimize($window)) { throw 'The Test launcher could not be minimized.' }
                Wait-KitCondition { [KitDesktop]::IsIconic($window) } 5 'the Test launcher to minimize' | Out-Null
            }
            $route = 'Start menu'
            try {
                if ([KitDesktop]::SecurityPrompt()) { throw 'Windows has a security prompt open.' }
                [KitDesktop]::Tap(91)
                Wait-KitCondition {
                    $front = [KitDesktop]::GetForegroundWindow()
                    if ($front -ne [IntPtr]::Zero) {
                        $shell = Get-Process -Name $hosts -ErrorAction SilentlyContinue
                        [KitDesktop]::WindowPid($front) -in $shell.Id
                    }
                } 10 'the Start menu in the foreground' | Out-Null
                $allApps = Find-KitShellControl $hosts @('All apps','All')
                if ($allApps) { Invoke-KitShellChoice $allApps }
                else { [Windows.Forms.SendKeys]::SendWait($FixtureName) }
                $entry = Wait-KitCondition { Find-KitShellControl $hosts @($FixtureName) } 12 'the installed Test entry in Start'
            } catch {
                if ([KitDesktop]::SecurityPrompt()) { throw }
                "$mode Start menu: $($_.Exception.Message)" | Add-Content -LiteralPath (Join-Path $Results 'start-menu.txt')
                if ([KitDesktop]::GetForegroundWindow() -in [KitDesktop]::VisibleShellWindows($hosts)) { [KitDesktop]::Tap(27) }
                $entry = $null
                $route = 'Installed Start shortcut selected in Explorer'
                $usedShortcutFallback = $true
            }
            if ($entry) {
                $group = $null
                if ($entry.Item.TryGetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern,[ref]$group) -and
                    $group.Current.ExpandCollapseState -eq [Windows.Automation.ExpandCollapseState]::Collapsed) {
                    $group.Expand()
                    $child = Wait-KitCondition { Find-KitControl $entry.Item $FixtureName -Name } 8 'the Test shortcut inside its Start group'
                    Invoke-KitShellChoice @{Window=$entry.Window; Item=$child}
                } else { Invoke-KitShellChoice $entry }
            } else {
                [void](Open-KitExplorerSelection (Join-Path $StartGroup "$FixtureName.lnk"))
                [KitDesktop]::Tap(13)
            }
            $opened = Get-KitShellArrival $exe $since
            Wait-KitHome $opened.Window
            if ($run -and ($opened.Process.Id -ne $run.Process.Id -or $window -ne $opened.Window)) {
                throw 'Start opened a second launcher instead of restoring the kit-started instance.'
            }
            if (!(Select-String -LiteralPath $trace -SimpleMatch " $($opened.Process.Id) managed entry" -Quiet)) {
                throw 'The Start-menu launch did not use the kit profile.'
            }
            "$mode route=$route process=$($opened.Process.Id) foreground=$($opened.Window)" |
                Add-Content -LiteralPath (Join-Path $Results 'start-menu.txt')
            Save-KitWindow $opened.Window (Join-Path $Results "$mode.png")
        } finally {
            Close-KitExplorerFile
            if ([KitDesktop]::GetForegroundWindow() -in [KitDesktop]::VisibleShellWindows($hosts)) { [KitDesktop]::Tap(27) }
            if ($run) { Stop-KitLauncher $run $Results -RequireCleanExit }
            Stop-KitShellLauncher $exe $since
        }
    }
    if ($usedShortcutFallback) {
        throw 'The installed shortcut worked through Explorer. Selecting its entry in the Start menu remains unverified.'
    }
}

function Invoke-KitBrowserActivation {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    if (!(Test-KitFixtureLaunchRecord)) { throw 'Install the Test launcher and its private settings first.' }
    $browser = @(
        foreach ($root in ${env:ProgramFiles(x86)},$env:ProgramFiles) {
            if (!$root) { continue }
            foreach ($name in 'Microsoft\Edge\Application\msedge.exe','Google\Chrome\Application\chrome.exe') {
                $path = Join-Path $root $name
                if (Test-Path -LiteralPath $path -PathType Leaf) { $path }
            }
        }
    ) | Select-Object -First 1
    if (!$browser) { throw [NotSupportedException]::new('No installed Edge or Chrome browser was available for the local link check.') }
    foreach ($route in @(
        @{ Id='server'; Label='Open Test server link'; Uri='cod2-test://127.0.0.1:9'; Class='cod2-test'; Witness='Connect to an address' },
        @{ Id='setup'; Label='Open Test setup link'; Uri='cod2unbound-test://setup/sample'; Class='cod2unbound-test'; Witness='Try This Setup' }
    )) {
        Assert-KitShellAssociation $route.Class $exe
        $directory = New-Folder (Join-Path $Results $route.Id)
        $page = Join-Path $Private ($route.Id + '.html')
        $profile = New-Folder (Join-Path $Private ($route.Id + '-browser'))
        [IO.File]::WriteAllText($page, ('<!doctype html><title>CoD2 Unbound Test links</title><a href="{0}">{1}</a>' -f $route.Uri,$route.Label))
        $arguments = '--user-data-dir="{0}" --new-window --no-first-run --no-default-browser-check --disable-background-networking --no-proxy-server "{1}"' -f $profile,([Uri]$page).AbsoluteUri
        $since = Get-Date
        $run = Start-Process $browser -ArgumentList $arguments -PassThru
        try {
            $link = Wait-KitCondition {
                foreach ($handle in [KitDesktop]::VisibleProcessWindows($run.Id)) {
                    $item = Find-KitControl $handle $route.Label -Name
                    if ($item) { return @{ Window=$handle; Item=$item } }
                }
            } 25 'the link in the browser private page'
            Click-KitShellControl $link
            $confirmed = Wait-KitCondition {
                foreach ($handle in [KitDesktop]::VisibleProcessWindows($run.Id)) {
                    $root = [Windows.Automation.AutomationElement]::FromHandle($handle)
                    foreach ($label in "Open $FixtureName?", "This site is trying to open $FixtureName.",
                        'This site is trying to open CoD2Unbound.Windows.', "Open $FixtureName") {
                        $title = [Windows.Automation.PropertyCondition]::new(
                            [Windows.Automation.AutomationElement]::NameProperty,$label)
                        if (!$root.FindFirst([Windows.Automation.TreeScope]::Descendants,$title)) { continue }
                        # Only the one-time launch button in this test profile's own window.
                        if ($handle -ne $link.Window) { continue }
                        foreach ($button in "Open $FixtureName",'Open') {
                            $item = Find-KitControl $handle $button -Name
                            if ($item -and $item.Current.ControlType -eq [Windows.Automation.ControlType]::Button -and
                                $item.Current.IsEnabled -and !$item.Current.IsOffscreen) {
                                return @{ Window=$handle; Item=$item }
                            }
                        }
                    }
                }
                if (Find-KitActivatedLauncher $exe $since $run.SessionId) { return 'opened' }
            } 12 'the browser confirmation or Test launcher arrival'
            if ($confirmed -is [hashtable]) {
                Assert-KitShellAssociation $route.Class $exe
                Click-KitShellControl $confirmed
            }
            $opened = Get-KitShellArrival $exe $since
            Wait-KitCondition { Find-KitControl $opened.Window $route.Witness -Name } 18 $route.Witness | Out-Null
            if ($route.Id -eq 'server') {
                $address = Find-KitControl $opened.Window 'AddressBox'
                if (!$address -or $address.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).Current.Value -ne '127.0.0.1:9') {
                    throw 'The Connect sheet did not receive the local server address.'
                }
            }
            Save-KitWindow $opened.Window (Join-Path $directory 'arrival.png')
            "$($route.Label) clicked in $([IO.Path]::GetFileName($browser)). $($route.Witness) in foreground." |
                Set-Content -LiteralPath (Join-Path $directory 'browser.txt')
            if ($route.Id -eq 'server') {
                Close-KitActivationSheet $opened.Window $opened.Process.Id
            }
        } finally {
            try { Stop-KitShellLauncher $exe $since }
            finally {
                Save-Text (Join-Path $LauncherHome 'startup-timing.log') (Join-Path $directory 'startup-timing.log')
                if (!$run.HasExited) {
                    [void]$run.CloseMainWindow()
                    if (!$run.WaitForExit(5000)) { $run.Kill(); [void]$run.WaitForExit(5000) }
                }
            }
        }
    }
}

function Find-KitBindEdit([IntPtr]$Window, [string]$Field) {
    Get-KitControls $Window $Field -Name -AllowOffscreen | Where-Object {
        $_.Current.ControlType -eq [Windows.Automation.ControlType]::Edit
    } | Select-Object -First 1
}

function Set-KitBindText([IntPtr]$Window, [string]$Field, [string]$Text, [switch]$KeepFocus) {
    $edit = Wait-KitCondition { Find-KitBindEdit $Window $Field } 8 $Field
    $edit.SetFocus()
    $edit.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).SetValue($Text)
    if ($KeepFocus) { return }
    [KitDesktop]::Tap(9)
    Start-Sleep -Milliseconds 350
    if (Find-KitControl $Window 'Save bind' -Name -AllowOffscreen) {
        Invoke-KitControl $Window 'Save bind' -Name -AllowOffscreen
        'Answered the editor confirmation with Save bind.' |
            Add-Content -LiteralPath (Join-Path $Results 'bind-confirmation.txt')
    }
}

function Invoke-KitBindChain {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    Set-KitLauncherProfile 'original' 'dx9'
    $title = 'Kit multi-step bind'
    foreach ($phase in 'create','reopen','reopen-edited') {
        $evidence = New-Folder (Join-Path $Results $phase)
        $feed = $run = $null
        try {
            $settings = Get-KitLauncherSettings
            if ($phase -eq 'reopen') {
                $feed = Start-KitCloseFeed $Private $evidence (Get-KitUpdateTrust).Setup 'NoticeGate'
                $settings.COD2_UNBOUND_TEST_UPDATE_ORIGIN = $feed.Origin
            }
            $run = Start-KitDesktopLauncher $exe 'dark' $settings
            $window = Get-KitLauncherWindow $run.Process
            Wait-KitHome $window
            [KitDesktop]::SizeSurfaceWindow($window,1440,900)
            Focus-KitPictureWindow $window $run.Process.Id
            Invoke-KitControl $window 'ConfigsItem'
            Invoke-KitControl $window 'ConfigsLoadout-kit'
            Invoke-KitControl $window 'ConfigsBinds'
            $modes = Wait-KitCondition { Find-KitControl $window 'Show binds as' -Name } 8 'bind view choices'
            Invoke-KitControl $modes 'List' -Name
            if ($phase -eq 'create') {
                Invoke-KitControl $window 'New Bind' -Name
                Wait-KitCondition {
                    [Windows.Automation.AutomationElement]::FocusedElement.Current.Name -like '*Press a key or mouse button*'
                } 8 'the key capture prompt' -OnTimeout {
                    Save-KitForegroundTimeout 'Bind key capture' $run.Process.Id
                } | Out-Null
                [KitDesktop]::Tap(117)
                Set-KitBindText $window 'Name' $title
                Set-KitBindText $window 'Step 1 text' 'weapnext'
                Invoke-KitControl $window 'Add step' -Name -AllowOffscreen
                Set-KitBindText $window 'Step 2 text' 'weapprev'
            } else {
                $list = Wait-KitCondition {
                    Get-KitControls $window 'Advanced binds' -Name | Where-Object {
                        $_.Current.ControlType -eq [Windows.Automation.ControlType]::List
                    } | Select-Object -First 1
                } 8 'the saved advanced binds'
                $row = Wait-KitCondition {
                    $list.FindAll([Windows.Automation.TreeScope]::Children,[Windows.Automation.Condition]::TrueCondition) |
                        Where-Object { $_.Current.Name -like "*$title*" } | Select-Object -First 1
                } 8 'the saved multi-step bind'
                $row.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
            }
            $values = @(foreach ($field in 'Name','Step 1 text','Step 2 text') {
                $edit = Wait-KitCondition { Find-KitBindEdit $window $field } 8 $field
                $edit.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).Current.Value
            })
            $values | Set-Content -LiteralPath (Join-Path $evidence 'bind.txt')
            $second = if ($phase -eq 'reopen-edited') { 'centerview' } else { 'weapprev' }
            if (($values -join '|') -ne "$title|weapnext|$second") { throw "The $phase editor showed different bind actions." }
            Save-KitWindow $window (Join-Path $evidence 'bind.png')
            if ($phase -eq 'reopen') {
                $config = Join-Path $LauncherHome 'main\players\kit\config_mp.cfg'
                Set-KitBindText $window 'Step 2 text' 'weapnext' -KeepFocus
                Wait-KitCondition {
                    $edit = Find-KitBindEdit $window 'Step 2 text'
                    if (!$edit) { return }
                    $value = $edit.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).Current.Value
                    $focused = $edit.Current.HasKeyboardFocus
                    $saved = Select-String -LiteralPath $config -Pattern '^bind\s+F6\s+"weapnext\s*;\s*weapnext"\s*$' -Quiet
                    "Value=$value. FieldFocused=$focused. Saved=$saved." |
                        Set-Content -LiteralPath (Join-Path $evidence 'bind-edit.txt')
                    $value -eq 'weapnext' -and $focused -and $saved
                } 8 'the named action to save while its field still has focus' -OnTimeout {
                    Save-KitForegroundTimeout 'Bind edit focus and save' $run.Process.Id
                } | Out-Null

                # Center View is a console command in the catalog. Request its
                # explicit approval without routing a Tab through the editor.
                Set-KitBindText $window 'Step 2 text' 'centerview' -KeepFocus
                Wait-KitApprovalCheck $feed $run -Automatic
                Invoke-KitControl $window 'Save bind' -Name -AllowOffscreen
                Wait-KitCondition {
                    Select-String -LiteralPath $config -Pattern '^bind\s+F6\s+"weapnext\s*;\s*centerview"\s*$' -Quiet
                } 8 'the approved Center View command to be saved during the held check' | Out-Null
                Assert-KitApprovalCheck $feed $run
                [IO.File]::WriteAllText($feed.Gate,'continue')
                'The Center View command was approved and saved during the held check without pressing Tab.' |
                    Add-Content -LiteralPath (Join-Path $evidence 'bind-edit.txt')
            }
        } finally {
            try { if ($run) { Stop-KitLauncher $run $evidence -RequireCleanExit } }
            finally { if ($feed) { Stop-KitCloseFeed $feed } }
        }
    }
}

function Invoke-KitDesktopActivation([ValidateSet('running','closed')][string]$Opening, [switch]$Explorer) {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $profile = $LauncherHome
    $session = [Diagnostics.Process]::GetCurrentProcess().SessionId
    $config = Join-Path $Private 'kit activation.cod2-unbound-test-config'
    Copy-Item -LiteralPath (Join-Path $Kit 'Sample config.cfg') -Destination $config
    $recording = Join-Path $Kit 'frame-references\original\smoke-mp_toujane.dm_1'
    Stop-KitIfMissing $recording 'The test recording is missing.'
    $demo = Join-Path $Private 'kit activation recording.cod2-unbound-test-demo'
    Copy-Item -LiteralPath $recording -Destination $demo
    if ($Explorer) {
        if (!(Test-KitFixtureLaunchRecord)) { throw 'Install the Test launcher and its private settings first.' }
        $explorerFiles = New-Folder (Join-Path $Private ('Test Open with ' + [Guid]::NewGuid().ToString('N')))
        $config = (Move-Item -LiteralPath $config -Destination $explorerFiles -PassThru).FullName
        $demo = (Move-Item -LiteralPath $demo -Destination $explorerFiles -PassThru).FullName
    }
    if ($Opening -eq 'running') {
        '<!doctype html><title>Test launcher activation</title><a href="cod2-test://127.0.0.1:9">Open the Test Connect sheet</a>' |
            Set-Content -LiteralPath (Join-Path $Private 'Test launcher activation.html') -Encoding ASCII
    }
    $playableName = 'kit_activation_recording'
    $sourceHash = (Get-FileHash -LiteralPath $demo).Hash
    $failures = foreach ($case in @(
        @{ Type='config'; Source=$config; Class='CoD2UnboundTest.Config'; Sheet='Review this config'; Witness='Cancel' },
        @{ Type='demo'; Source=$demo; Class=$FixtureDemo },
        @{ Type='server'; Source='cod2-test://127.0.0.1:9'; Class='cod2-test'; Sheet='Connect to an address'; Witness='Server address' }
    )) {
        if ($Explorer -and $case.Type -eq 'server') { continue }
        $directory = New-Folder (Join-Path $Results $case.Type)
        $LauncherHome = if ($Explorer) { $profile } else {
            New-KitLauncherTestHome $profile (New-Folder (Join-Path $Private $case.Type))
        }
        Set-KitLauncherProfile 'original' 'dx9' -GameArchives:($case.Type -eq 'demo')
        $settings = Get-KitLauncherSettings
        $run = $process = $sheet = $game = $gameSince = $null
        $window = $expectedWindow = [IntPtr]::Zero
        $expectedMonitor = $null
        $started = Get-Date
        try {
            $run = Start-KitDesktopLauncher $exe -Settings $settings
            $preparedWindow = Get-KitLauncherWindow $run.Process
            Wait-KitHome $preparedWindow
            Focus-KitPictureWindow $preparedWindow $run.Process.Id
            # Visiting Studio once lets it create its default loadout before the no-import comparison.
            [KitDesktop]::Chord(17,52)
            Wait-KitCondition { Find-KitControl $preparedWindow 'ConfigsCheckConfig' -AllowOffscreen } 12 'the initialized Config Studio' | Out-Null
            [KitDesktop]::Chord(17,49)
            Wait-KitHome $preparedWindow
            if ($Opening -eq 'running') {
                $process = $run.Process
                $expectedWindow = $preparedWindow
                $expectedMonitor = [Windows.Forms.Screen]::FromHandle($expectedWindow).DeviceName
                [void][KitDesktop]::ShowWindow($expectedWindow, 6)
                Wait-KitCondition { [KitDesktop]::IsIconic($expectedWindow) } 5 'the launcher to minimize' | Out-Null
            } else {
                Stop-KitLauncher $run (New-Folder (Join-Path $directory 'prepared'))
                $run = $null
                $started = Get-Date
            }
            $before = @(Get-TreeHashes (Join-Path $LauncherHome 'main'))
            $before | Set-Content -LiteralPath (Join-Path $directory 'private-files-before.txt')
            $gameSince = Get-Date
            if ($case.Type -ne 'server') {
                $suffix = [IO.Path]::GetExtension($case.Source)
                $registration = Get-Item -LiteralPath "HKCU:\Software\Classes\$suffix\OpenWithProgids"
                if ($case.Class -notin $registration.GetValueNames()) {
                    throw "The installed Test file type $suffix does not list its registered handler."
                }
            }
            if ($Explorer) { Open-KitExplorerFile $case.Source $case.Class $exe }
            else { Open-KitAssociation $case.Source $case.Class $exe $settings }
            $window = Wait-KitCondition {
                $front = [KitDesktop]::GetForegroundWindow()
                if (!$front -or ($expectedWindow -ne [IntPtr]::Zero -and $front -ne $expectedWindow)) { return }
                $owner = Get-Process -Id ([KitDesktop]::WindowPid($front)) -ErrorAction SilentlyContinue
                if ($owner.Path -ieq $exe -and $owner.SessionId -eq $session -and $owner.StartTime -ge $started) { $front }
            } 25 'the Test launcher to come to the front after the association opened' -OnTimeout {
                $active = if ($process) { $process } else { Find-KitActivatedLauncher $exe $started $session }
                Save-KitForegroundTimeout 'Registered activation focus' $active.Id
            }
            if (!$process) { $process = Get-Process -Id ([KitDesktop]::WindowPid($window)) }
            $monitor = [Windows.Forms.Screen]::FromHandle($window).DeviceName
            "Foreground window=$window process=$($process.Id) monitor=$monitor expected=$expectedMonitor" |
                Set-Content -LiteralPath (Join-Path $directory 'foreground.txt')
            if ($expectedMonitor -and $monitor -ne $expectedMonitor) { throw 'The existing window moved to another screen.' }
            if ($case.Type -eq 'demo') {
                $game = Get-KitOwnedGame 'original' $gameSince $session
                $command = (Get-CimInstance Win32_Process -Filter "ProcessId=$($game.Id)").CommandLine
                if ($command -notmatch ('(?:^|\s)"?\+demo"?\s+"?' + [regex]::Escape($playableName) + '"?(?=\s|$)')) {
                    throw 'The game did not start with the expected playable demo name.'
                }
                $staged = Join-Path $LauncherHome "main\demos\$playableName.dm_1"
                $stagedHash = (Get-FileHash -LiteralPath $staged).Hash
                if ($stagedHash -ne $sourceHash) { throw 'The private demo copy does not match the source.' }
                "Started process $($game.Id) with +demo $playableName. Source and private copy SHA-256: $stagedHash" |
                    Set-Content -LiteralPath (Join-Path $directory 'playback.txt')
                Stop-KitOwnedGame $game ([IntPtr]::Zero)
                Wait-KitCondition {
                    if ([KitDesktop]::GetForegroundWindow() -ne $window) { return }
                    $demos = Find-KitControl $window 'DemosSection'
                    if ($demos) {
                        $demos.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Current.IsSelected
                    }
                } 15 'Library Demos in the foreground after playback' -OnTimeout {
                    Save-KitForegroundTimeout 'Return to Library after playback' $process.Id
                } | Out-Null
                Save-KitWindow $window (Join-Path $directory 'library.png')
                continue
            }
            $sheet = Wait-KitCondition { Find-KitControl $window $case.Sheet -Name } 14 $case.Sheet
            Wait-KitCondition { Find-KitControl $window $case.Witness -Name } 10 $case.Witness | Out-Null
            if ($case.Type -eq 'server') {
                $edit = Find-KitControl $window 'AddressBox'
                if ($edit.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).Current.Value -ne '127.0.0.1:9') {
                    throw 'Connect did not contain the supplied address.'
                }
            }
            Save-KitWindow $window (Join-Path $directory 'review.png')
            $after = @(Get-TreeHashes (Join-Path $LauncherHome 'main'))
            $after | Set-Content -LiteralPath (Join-Path $directory 'private-files-at-review.txt')
            if (($before -join [Environment]::NewLine) -cne ($after -join [Environment]::NewLine)) {
                throw 'The test player or recording files changed before confirmation.'
            }
            if (Get-Process -Name 'cod2_win32','cod2_win32_ded' -ErrorAction SilentlyContinue | Where-Object {
                $_.SessionId -eq $session -and $_.StartTime -ge $started -and
                    $_.Path -and $_.Path.StartsWith("$InstallRoot\",[StringComparison]::OrdinalIgnoreCase)
            }) { throw 'An engine started before confirmation.' }
            'The review was shown. No test data changed and no test engine started.' |
                Set-Content -LiteralPath (Join-Path $directory 'confirmation.txt')
        } catch {
            "$($case.Type). $($_.Exception.Message)"
        } finally {
            try {
                if ($case.Type -eq 'demo' -and $gameSince) {
                    if (!$game) {
                        try { $game = Get-KitOwnedGame 'original' $gameSince $session -Seconds 2 } catch { }
                    }
                    Stop-KitOwnedGame $game ([IntPtr]::Zero)
                }
                if ($sheet -and (Find-KitControl $window $case.Sheet -Name)) {
                    Close-KitActivationSheet $window $process.Id
                }
            } finally {
                if ($Explorer) { Close-KitExplorerFile }
                if ($run) { Stop-KitLauncher $run $directory }
                else {
                    try {
                        if (!$process) { $process = Find-KitActivatedLauncher $exe $started $session }
                        if ($process -and !$process.HasExited) {
                            [KitDesktop]::CloseOwnedWindow($window)
                            if (!$process.WaitForExit(12000)) {
                                $process.Kill()
                                [void]$process.WaitForExit(8000)
                                throw 'The association-opened Test launcher did not close and was stopped.'
                            }
                        }
                    } finally {
                        Save-Text (Join-Path $LauncherHome 'startup-timing.log') (Join-Path $directory 'startup-timing.log')
                    }
                }
            }
        }
    }
    if ($failures) { throw ($failures -join ' ') }
}

function Save-KitScreenRegion([Windows.Rect]$Bounds, [IntPtr]$Owner, [string]$Path) {
    $left = [int][Math]::Ceiling($Bounds.Left + 1)
    $top = [int][Math]::Ceiling($Bounds.Top + 1)
    $right = [int][Math]::Floor($Bounds.Right - 1)
    $bottom = [int][Math]::Floor($Bounds.Bottom - 1)
    $owned = {
        foreach ($x in $left,([int](($left + $right) / 2)),$right) {
            foreach ($y in $top,([int](($top + $bottom) / 2)),$bottom) {
                if ([KitDesktop]::RootWindowAt($x,$y) -ne $Owner) { return $false }
            }
        }
        return $true
    }
    if ($left -ge $right -or $top -ge $bottom -or -not (& $owned)) { throw 'The Test taskbar crop is covered.' }
    $bitmap = [Drawing.Bitmap]::new(($right - $left),($bottom - $top))
    $drawing = [Drawing.Graphics]::FromImage($bitmap)
    try {
        $drawing.CopyFromScreen($left,$top,0,0,$bitmap.Size)
        if (-not (& $owned)) { throw 'The Test taskbar crop changed while it was being captured.' }
        $bitmap.Save($Path,[Drawing.Imaging.ImageFormat]::Png)
    } finally { $drawing.Dispose(); $bitmap.Dispose() }
}

function Get-KitTaskbar {
    $handle = [KitDesktop]::PrimaryTaskbar()
    if ($handle -ne [IntPtr]::Zero) { [Windows.Automation.AutomationElement]::FromHandle($handle) }
}

function Get-KitFixtureTaskbarButtons($Taskbar, [switch]$IncludeOffscreen, [string]$WindowCaption) {
    if (!$Taskbar) { return }
    $element = [Windows.Automation.AutomationElement]
    $button = [Windows.Automation.OrCondition]::new(
        [Windows.Automation.PropertyCondition]::new($element::ControlTypeProperty, [Windows.Automation.ControlType]::Button),
        [Windows.Automation.PropertyCondition]::new($element::ControlTypeProperty, [Windows.Automation.ControlType]::ListItem))
    foreach ($candidate in $Taskbar.FindAll([Windows.Automation.TreeScope]::Descendants, $button)) {
        $item = $candidate.Current
        if (($IncludeOffscreen -or !$item.IsOffscreen) -and
            ($item.AutomationId -eq 'Appid:CoD2Unbound.Launcher.Fixture' -or
                $item.Name -eq $FixtureName -or $item.Name -like "$FixtureName - *" -or
                ($WindowCaption -and $item.Name -eq $WindowCaption))) { $candidate }
    }
}

function Invoke-KitTaskbarCaption {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    Set-KitLauncherProfile 'original' 'dx9'
    $taskbarBefore = Get-KitTaskbar
    $beforeIds = @(Get-KitFixtureTaskbarButtons $taskbarBefore -IncludeOffscreen -WindowCaption 'CoD2 Unbound' | ForEach-Object {
        $_.GetRuntimeId() -join ','
    })
    $run = Start-KitDesktopLauncher $exe
    $cursor = [Windows.Forms.Cursor]::Position
    $buttonId = $null
    try {
        $window = Get-KitLauncherWindow $run.Process
        Wait-KitHome $window
        Focus-KitPictureWindow $window $run.Process.Id
        $caption = [Windows.Automation.AutomationElement]::FromHandle($window).Current.Name
        if (!$caption) { throw 'Windows returned an empty window caption.' }
        $caption | Set-Content -LiteralPath (Join-Path $Results 'caption.txt')
        Save-KitWindow $window (Join-Path $Results 'caption-window.png')
        $taskbar = Get-KitTaskbar
        if (!$taskbarBefore -or !$taskbar -or $taskbar.Current.BoundingRectangle.IsEmpty) {
            throw [NotSupportedException]::new('Show the Windows taskbar to check the Test icon in person.')
        }
        $bar = $taskbar.Current.BoundingRectangle
        $matches = @(Get-KitFixtureTaskbarButtons $taskbar -WindowCaption $caption | Where-Object {
            ($_.GetRuntimeId() -join ',') -notin $beforeIds
        } | ForEach-Object {
            $bounds = [Windows.Rect]::Intersect($_.Current.BoundingRectangle,$bar)
            if ($bounds.Width -ge 16 -and $bounds.Width -le 430 -and $bounds.Height -ge 15) {
                [pscustomobject]@{Node=$_; Bounds=$bounds}
            }
        } | Group-Object { $_.Bounds.ToString() })
        if ($matches.Count -ne 1) { throw 'Windows did not expose one newly appearing Test taskbar button.' }
        $button = $matches[0].Group[0]
        $buttonId = $button.Node.GetRuntimeId() -join ','
        $taskbarHandle = [KitDesktop]::PrimaryTaskbar()
        $bounds = $button.Bounds
        Save-KitScreenRegion $bounds $taskbarHandle (Join-Path $Results 'taskbar-button.png')
        "$caption, bounds=$bounds" | Set-Content -LiteralPath (Join-Path $Results 'taskbar.txt')
        $x = [int]($bounds.Left + $bounds.Width / 2)
        $y = [int]($bounds.Top + $bounds.Height / 2)
        if ([KitDesktop]::RootWindowAt($x,$y) -ne $taskbarHandle) { throw 'The Test taskbar button is covered.' }
        $shellHosts = @('explorer','ShellExperienceHost','ShellHost')
        $beforeHover = [KitDesktop]::VisibleShellWindows($shellHosts)
        [Windows.Forms.Cursor]::Position = [Drawing.Point]::new(($x - 20),($y - 40))
        [KitDesktop]::Move(1,0)
        Start-Sleep -Milliseconds 150
        [Windows.Forms.Cursor]::Position = [Drawing.Point]::new($x,$y)
        [KitDesktop]::Move(1,0)
        $tooltip = Wait-KitCondition {
            $available = [Windows.Automation.AutomationElement]
            foreach ($label in $FixtureName,$caption) {
                $isTooltip = [Windows.Automation.AndCondition]::new(
                    [Windows.Automation.PropertyCondition]::new($available::ControlTypeProperty,[Windows.Automation.ControlType]::ToolTip),
                    [Windows.Automation.PropertyCondition]::new($available::NameProperty,$label))
                $node = $taskbar.FindFirst([Windows.Automation.TreeScope]::Descendants,$isTooltip)
                if ($node -and !$node.Current.IsOffscreen) { return $label }
            }
            # Some taskbar previews have a UI Automation root without a
            # corresponding top-level window handle in the shell inventory.
            $shellPids = @(Get-Process -Name $shellHosts -ErrorAction SilentlyContinue | ForEach-Object Id)
            foreach ($owner in $shellPids) {
                $processMatch = [Windows.Automation.PropertyCondition]::new($available::ProcessIdProperty,[int]$owner)
                foreach ($root in $available::RootElement.FindAll([Windows.Automation.TreeScope]::Children,$processMatch)) {
                    $area = $root.Current.BoundingRectangle
                    if ($root.Current.IsOffscreen -or $area.IsEmpty -or $area.Height -gt 300 -or
                        $area.Bottom -gt $bounds.Top -or $bounds.Top - $area.Bottom -gt 80 -or
                        $x -lt $area.Left - 24 -or $x -gt $area.Right + 24) { continue }
                    foreach ($label in $FixtureName,$caption) {
                        $exact = [Windows.Automation.PropertyCondition]::new($available::NameProperty,$label)
                        if ($root.Current.Name -ceq $label -or $root.FindFirst([Windows.Automation.TreeScope]::Descendants,$exact)) {
                            return $label
                        }
                    }
                }
            }
            foreach ($handle in [KitDesktop]::VisibleShellWindows($shellHosts)) {
                if ($handle -in $beforeHover) { continue }
                $root = [Windows.Automation.AutomationElement]::FromHandle($handle)
                try {
                    $area = $root.Current.BoundingRectangle
                    if ($root.Current.IsOffscreen -or $area.IsEmpty -or $x -lt $area.Left - 24 -or
                        $x -gt $area.Right + 24 -or [Math]::Min([Math]::Abs($area.Top-$y),[Math]::Abs($area.Bottom-$y)) -gt 100) { continue }
                    foreach ($label in $FixtureName,$caption) {
                        if ($root.Current.Name -ceq $label -or (Find-KitControl $root $label -Name)) { return $label }
                    }
                } catch [Windows.Automation.ElementNotAvailableException] { }
                catch [Runtime.InteropServices.COMException] { }
            }
        } 10 'the Test taskbar hover title'
        "Hover title=$tooltip" | Add-Content -LiteralPath (Join-Path $Results 'taskbar.txt')
    } finally {
        [Windows.Forms.Cursor]::Position = $cursor
        Stop-KitLauncher $run $Results -RequireCleanExit
        if ($buttonId) {
            Wait-KitCondition {
                $ids = @(Get-KitFixtureTaskbarButtons (Get-KitTaskbar) -IncludeOffscreen -WindowCaption $caption | ForEach-Object {
                    $_.GetRuntimeId() -join ','
                })
                $buttonId -notin $ids
            } 8 'the Test taskbar button to disappear' | Out-Null
            'The selected button disappeared after the Test launcher closed.' |
                Add-Content -LiteralPath (Join-Path $Results 'taskbar.txt')
        }
    }
}

function Find-KitToastBanner($TitleCondition, [ref]$SawBannerWindow) {
    foreach ($handle in [KitDesktop]::NotificationBannerCandidates()) {
        try {
            $root = [Windows.Automation.AutomationElement]::FromHandle($handle)
            $window = $root.Current
            if ($window.IsOffscreen -or $window.BoundingRectangle.IsEmpty) { continue }
            $known = $window.AutomationId -like '*ToastView*'
            $area = $window.BoundingRectangle
            $screen = [Windows.Forms.Screen]::FromHandle($handle).Bounds
            # Windows 10 can leave the root ID empty. Only look in a compact shell
            # surface near the screen edge, away from the full-height history pane.
            if (!$known -and ($area.Height -ge $screen.Height / 2 -or $area.Width -ge $screen.Width / 2 -or
                $area.Bottom -lt $screen.Top + ($screen.Height * 0.8))) { continue }
            if ($known) { $SawBannerWindow.Value = $true }
            $title = $root.FindFirst([Windows.Automation.TreeScope]::Descendants, $TitleCondition)
            if ($title -and !$title.Current.IsOffscreen -and !$title.Current.BoundingRectangle.IsEmpty) {
                $SawBannerWindow.Value = $true
                return @{ Window = $handle; Title = $title }
            }
        } catch [Windows.Automation.ElementNotAvailableException] { }
        catch [Runtime.InteropServices.COMException] { }
    }
}

function Save-KitNotificationState([string]$Receipt, [string]$Phase) {
    $state = 0
    $result = [KitDesktop]::SHQueryUserNotificationState([ref]$state)
    "$([DateTimeOffset]::UtcNow.ToString('o')) ShellQuery=$Phase. HRESULT=$result. NotificationState=$state." |
        Add-Content -LiteralPath $Receipt
}

function Invoke-KitNoticeControl {
    Initialize-KitLauncherDesktop
    $identity = 'CoD2Unbound.WindowsKit.NoticeControl'
    $sender = "HKCU:\Software\Classes\AppUserModelId\$identity"
    if (Test-Path -LiteralPath $sender) { throw 'The kit notice sender is already registered.' }

    $title = 'CoD2 Unbound test notice'
    $receipt = Join-Path $Results 'notice.txt'
    $condition = [Windows.Automation.PropertyCondition]::new(
        [Windows.Automation.AutomationElement]::NameProperty, $title)
    $toastManager = [Windows.UI.Notifications.ToastNotificationManager,Windows.UI.Notifications,ContentType=WindowsRuntime]
    $xml = [Windows.Data.Xml.Dom.XmlDocument,Windows.Data.Xml.Dom.XmlDocument,ContentType=WindowsRuntime]::new()
    $xml.LoadXml("<toast><visual><binding template='ToastGeneric'><text>$title</text></binding></visual></toast>")
    $toast = [Windows.UI.Notifications.ToastNotification,Windows.UI.Notifications,ContentType=WindowsRuntime]::new($xml)
    $toast.Tag = 'notice-control'

    $null = New-Item -Path $sender -Force
    try {
        $null = New-ItemProperty -LiteralPath $sender -Name DisplayName -Value $title -PropertyType String
        $history = $toastManager::History
        $notifier = $toastManager::CreateToastNotifier($identity)
        Save-KitNotificationState $receipt 'before-send'
        $notifier.Show($toast)
        'Submission=returned.' | Add-Content -LiteralPath $receipt

        $sawBannerWindow = $false
        $banner = $null
        $clock = [Diagnostics.Stopwatch]::StartNew()
        do {
            $banner = Find-KitToastBanner $condition ([ref]$sawBannerWindow)
            if ($banner) { break }
            Start-Sleep -Milliseconds 100
        } while ($clock.ElapsedMilliseconds -lt 5000)
        Save-KitNotificationState $receipt 'banner-sample-end'
        "BannerWindowVisible=$sawBannerWindow. TestBannerIdentified=$([bool]$banner)." |
            Add-Content -LiteralPath $receipt
        $present = @($history.GetHistory($identity) | Where-Object Tag -eq $toast.Tag).Count -gt 0
        "HistoryPresent=$present." | Add-Content -LiteralPath $receipt
        if (!$present) { throw 'Windows did not retain the kit test notice in history.' }
    } finally {
        try {
            if ($notifier) { $notifier.Hide($toast) }
        } finally {
            try {
                if ($history) {
                    $history.Clear($identity)
                    $empty = @($history.GetHistory($identity) | Where-Object Tag -eq $toast.Tag).Count -eq 0
                    "HistoryCleared=$empty." | Add-Content -LiteralPath $receipt
                    if (!$empty) { throw 'The kit test notice is still in history.' }
                }
            } finally {
                Remove-Item -LiteralPath $sender
                $removed = !(Test-Path -LiteralPath $sender)
                "SenderRemoved=$removed." | Add-Content -LiteralPath $receipt
                if (!$removed) { throw 'The kit notice sender is still registered.' }
            }
        }
    }
}

function Invoke-KitNoticeHistoryClick([string]$Version, [string]$Exe, [string]$Receipt) {
    $manager = [Windows.UI.Notifications.ToastNotificationManager,Windows.UI.Notifications,ContentType=WindowsRuntime]
    $app = 'CoD2Unbound.Launcher.Fixture'
    $tag = "update-$Version"
    if ($tag -notin @($manager::History.GetHistory($app) | ForEach-Object Tag)) {
        throw 'The exact Test notice is missing from Windows notification history.'
    }
    $hosts = @('ShellExperienceHost','ShellHost','explorer')
    $key = if ((Get-KitWindowsVersion).BuildNumber -ge 22000) { 78 } else { 65 }
    $since = Get-Date
    $title = "CoD2 Unbound $Version is ready"
    $panel = [IntPtr]::Zero
    $taskbar = Get-KitTaskbar
    $historyButton = $null
    if ($taskbar) {
        $type = [Windows.Automation.PropertyCondition]::new(
            [Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::Button)
        $buttons = @($taskbar.FindAll([Windows.Automation.TreeScope]::Descendants,$type) | Where-Object {
            !$_.Current.IsOffscreen -and ($_.Current.AutomationId -match '^(?:SystemTray\.)?(?:DateAndTime|Clock|NotificationCenter|ActionCenter)(?:Button)?$' -or
                $_.Current.Name -match '^(?:Action center|Notification center|Date and time|System tray clock)(?:$|[ ,:(])')
        } | Group-Object { $_.Current.BoundingRectangle.ToString() })
        if ($buttons.Count -eq 1) { $historyButton = $buttons[0].Group[0] }
    }
    if ($historyButton) {
        Click-KitShellControl @{Window=[KitDesktop]::PrimaryTaskbar(); Item=$historyButton}
        'Opened notification history through its taskbar control.' | Add-Content -LiteralPath $Receipt
    } else {
        [KitDesktop]::Chord(91,$key)
        'Requested notification history through its Windows keyboard shortcut.' | Add-Content -LiteralPath $Receipt
    }
    try {
        $entry = Wait-KitCondition {
            $front = [KitDesktop]::GetForegroundWindow()
            $shell = Get-Process -Name $hosts -ErrorAction SilentlyContinue
            $handles = @([KitDesktop]::VisibleShellWindows($hosts))
            if ($front -and [KitDesktop]::WindowPid($front) -in $shell.Id -and $front -notin $handles) { $handles += $front }
            foreach ($handle in $handles) {
                try {
                    $ui = [Windows.Automation.AutomationElement]::FromHandle($handle)
                    $area = $ui.Current.BoundingRectangle
                    $monitor = [Windows.Forms.Screen]::FromHandle($handle)
                    if ($ui.Current.IsOffscreen -or $area.Height -lt ($monitor.Bounds.Height / 3)) { continue }
                    $caption = Find-KitControl $ui $title -Name
                    if ($caption) { return @{ Window=$handle; Item=$caption } }
                } catch [Windows.Automation.ElementNotAvailableException] { }
                catch [Runtime.InteropServices.COMException] { }
            }
        } 14 'the exact Test notification title in history'
        $panel = $entry.Window
        'The exact Test notice was found in the history panel.' | Add-Content -LiteralPath $Receipt
        Click-KitShellControl $entry
        'Pointer input reached the exact Test notice.' | Add-Content -LiteralPath $Receipt
        $opened = Get-KitShellArrival $exe $since
        $updates = Wait-KitCondition {
            $front = [KitDesktop]::GetForegroundWindow()
            if ([KitDesktop]::WindowPid($front) -ne $opened.Process.Id) { return }
            $pane = Find-KitControl $front 'SettingsUpdatesPane'
            $selection = $null
            if ($pane -and $pane.TryGetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern,[ref]$selection) -and
                $selection.Current.IsSelected) { $front }
        } 20 'Settings Updates selected in front after the history click'
        Save-KitWindow $updates (Join-Path $Results 'history-updates.png')
        'Clicked the exact Windows history entry with the Test launcher closed. Settings Updates opened in the foreground.' |
            Add-Content -LiteralPath $Receipt
    } finally {
        try { Stop-KitShellLauncher $exe $since }
        finally {
            if ($panel -and [KitDesktop]::GetForegroundWindow() -eq $panel) { [KitDesktop]::Tap(27) }
            $known = @(Get-ChildItem -LiteralPath $RunResults -Directory -Filter 'launcher-update-notice-*' | ForEach-Object {
                $path = Join-Path $_.FullName 'notice.txt'
                if ((Test-Path -LiteralPath $path) -and [IO.File]::ReadAllText($path) -match 'Loopback offer=(0\.5\.\d+)\.') {
                    'update-' + $Matches[1]
                }
            })
            try {
                $remaining = @($manager::History.GetHistory($app))
                if ($remaining.Count -and !($remaining | Where-Object Tag -notin $known)) {
                    $manager::History.Clear($app)
                    'Cleared the Test notices from this run.' | Add-Content -LiteralPath $Receipt
                }
            } catch {
                'Windows declined to clear the Test history. Setup removes the Test sender at cleanup.' |
                    Add-Content -LiteralPath $Receipt
            }
        }
    }
}

function Invoke-KitUpdateNotice([ValidateSet('foreground','minimized','minimized-foreground','closed','history')][string]$State) {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $close = $State -in 'closed','history'
    if ($State -eq 'history') {
        if (!(Test-KitFixtureLaunchRecord)) { throw 'Install the Test launcher and its private settings first.' }
    } else { $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private }
    Set-KitLauncherProfile 'original' 'dx9'
    $preferencesPath = Join-Path $LauncherHome 'launcher\launcher-settings.json'
    $preferences = Get-Content -LiteralPath $preferencesPath -Raw | ConvertFrom-Json
    $preferences | Add-Member -NotePropertyName checkUpdatesAutomatically -NotePropertyValue $true -Force
    $preferences | ConvertTo-Json | Set-Content -LiteralPath $preferencesPath -Encoding ASCII

    $setup = (Get-KitUpdateTrust).Setup
    $entry = New-RunContext 'notice-feed'
    $ready = Join-Path $entry.Folder 'port'
    # Windows release assets accept only an unsigned 16-bit build number.
    $version = '0.5.' + (Get-Random -Minimum 10000 -Maximum ([uint16]::MaxValue + 1))
    $presented = Join-Path $entry.Folder "presentation-ready-$version"
    $server = Join-Path $Kit 'Local-Update-Feed.ps1'
    $powershell = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
    $arguments = '-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "{0}" -Setup "{1}" -Ready "{2}" -NoticeVersion {3} -NoticeGate "{4}"' -f $server,$setup.FullName,$ready,$version,$presented
    $feed = Start-KitProcess $powershell $arguments $entry.Folder -NoWindow
    $run = $null
    $receipt = Join-Path $Results 'notice.txt'
    $timing = Join-Path $LauncherHome 'startup-timing.log'
    "State=$State. Loopback offer=$version." | Set-Content -LiteralPath $receipt
    try {
        $port = Wait-KitCondition {
            if ($feed.Process.HasExited) { throw 'The local update feed exited.' }
            if (Test-Path -LiteralPath $ready) {
                $number = Get-Content -LiteralPath $ready -Raw
                if ($number -match '^\d+$') { $number }
            }
        } 12 'the local update feed'
        $settings = Get-KitLauncherSettings
        $settings.COD2_UNBOUND_TEST_UPDATE_ORIGIN = "http://127.0.0.1:$port/"
        $run = Start-KitDesktopLauncher $exe -Settings $settings
        $window = Get-KitLauncherWindow $run.Process
        Wait-KitHome $window
        Focus-KitPictureWindow $window $run.Process.Id
        $offerLine = 'update notice offer version=' + [regex]::Escape($version) + ' '
        $showResult = 'update notice show version=' + [regex]::Escape($version) + ' id=[1-9][0-9]*$'
        $noticeTitle = "CoD2 Unbound $version is ready"
        $titleCondition = [Windows.Automation.PropertyCondition]::new(
            [Windows.Automation.AutomationElement]::NameProperty, $noticeTitle)
        if ($State -eq 'foreground') {
            Save-KitNotificationState $receipt 'feed-release'
            [IO.File]::WriteAllText($presented, 'foreground')
            try {
                Wait-KitCondition {
                    if ([KitDesktop]::GetForegroundWindow() -ne $window) { throw 'Foreground changed during the update check.' }
                    (Find-KitControl $window 'Install Update' -Name) -and
                        (Select-String -LiteralPath $timing -Pattern ($offerLine + 'foregroundMatch=True minimized=False visible=True foreground=True eligible=False$') -Quiet)
                } 40 'the in-app Install Update action' | Out-Null
            } catch {
                if ([KitDesktop]::GetForegroundWindow() -eq $window) {
                    Save-KitWindow $window (Join-Path $Results 'in-app-timeout.png')
                }
                throw
            }
            Save-KitNotificationState $receipt 'foreground-offer'
            $sawBannerWindow = $false
            $banner = Find-KitToastBanner $titleCondition ([ref]$sawBannerWindow)
            "BannerWindowVisible=$sawBannerWindow. TestBannerIdentified=$([bool]$banner)." | Add-Content -LiteralPath $receipt
            if ($banner -or (Select-String -LiteralPath $timing -Pattern $showResult -Quiet)) {
                'Submission=sent.' | Add-Content -LiteralPath $receipt
                throw 'A Test notice appeared with the launcher in front.'
            }
            'Submission=not sent.' | Add-Content -LiteralPath $receipt
            Save-KitWindow $window (Join-Path $Results 'in-app-offer.png')
            'Home showed the offer. The launcher reserves Windows notifications for background offers.' |
                Add-Content -LiteralPath $receipt
            return
        }

        if ($State -eq 'minimized-foreground') {
            [KitDesktop]::MinimizeAndActivate($window)
            Wait-KitCondition {
                [KitDesktop]::IsIconic($window) -and [KitDesktop]::GetForegroundWindow() -eq $window
            } 5 'the minimized launcher to hold foreground' -OnTimeout {
                Save-KitForegroundTimeout 'Minimized launcher foreground check' $run.Process.Id
            } | Out-Null
        } else {
            if (![KitDesktop]::RequestMinimize($window)) { throw 'Windows did not queue the system minimize command.' }
            Wait-KitCondition { [KitDesktop]::IsIconic($window) } 5 'the launcher to minimize' | Out-Null
        }
        $foregroundAtRelease = [KitDesktop]::GetForegroundWindow() -eq $window
        "Iconic=$([KitDesktop]::IsIconic($window)). Foreground match at feed release=$foregroundAtRelease." |
            Add-Content -LiteralPath $receipt
        Save-KitNotificationState $receipt 'feed-release'
        [IO.File]::WriteAllText($presented, $State)
        $library = Join-Path $LauncherHome 'launcher\launcher-library.json'
        $banner = $null
        $sawBannerWindow = $false
        $accepted = $false
        $closedAfterSubmission = $false
        $historyLine = "update notice history version=$version present=True"
        $deadline = (Get-Date).AddSeconds(40)
        do {
            if (!$accepted -and (Test-Path -LiteralPath $timing)) {
                $accepted = Select-String -LiteralPath $timing -Pattern $showResult -Quiet
                if ($accepted) {
                    Save-KitNotificationState $receipt 'submission'
                    $deadline = (Get-Date).AddSeconds(4)
                }
            }
            if ($close -and $run -and $accepted -and
                ((Select-String -LiteralPath $timing -SimpleMatch $historyLine -Quiet) -or (Get-Date) -ge $deadline)) {
                Stop-KitLauncher $run $Results
                $run = $null
                $closedAfterSubmission = $true
                $deadline = (Get-Date).AddSeconds(4)
            }
            if (!$banner) { $banner = Find-KitToastBanner $titleCondition ([ref]$sawBannerWindow) }
            if ($accepted -and $banner -and (!$close -or !$run)) { break }
            [Windows.Forms.Application]::DoEvents()
            Start-Sleep -Milliseconds 100
        } while ((Get-Date) -lt $deadline -or ($close -and $run -and $accepted))

        Save-KitNotificationState $receipt 'banner-sample-end'
        "BannerWindowVisible=$sawBannerWindow. TestBannerIdentified=$([bool]$banner)." | Add-Content -LiteralPath $receipt
        if (!$accepted) {
            'Submission=not acknowledged. See startup-timing.log.' | Add-Content -LiteralPath $receipt
            throw 'The Test notice was not acknowledged by Windows.'
        }
        $match = if ($State -eq 'minimized-foreground') { 'True' } else { '(True|False)' }
        if (!(Select-String -LiteralPath $timing -Pattern ($offerLine + "foregroundMatch=$match minimized=True visible=(True|False) foreground=False eligible=True$") -Quiet)) {
            throw 'The launcher did not decide on the offer in the required minimized state. See startup-timing.log.'
        }
        if ($close) {
            if (!$closedAfterSubmission) { throw 'The launcher did not close after the notice was submitted.' }
            'Closed after Windows acknowledged the notice.' | Add-Content -LiteralPath $receipt
        }
        'Submission=accepted.' | Add-Content -LiteralPath $receipt
        if (Test-Path -LiteralPath $library) {
            $remembered = $version -in (Get-Content -LiteralPath $library -Raw | ConvertFrom-Json).notifiedUpdates
            "Remembered=$remembered." | Add-Content -LiteralPath $receipt
        }
        $history = Select-String -LiteralPath $timing -SimpleMatch $historyLine -Quiet
        "HistoryPresent=$([bool]$history)." | Add-Content -LiteralPath $receipt
        if ($State -eq 'history') {
            Invoke-KitNoticeHistoryClick $version $exe $receipt
            return
        }
        if (!$banner -or $close) { return }
        $area = $banner.Title.Current.BoundingRectangle
        if ($area.IsEmpty) { throw 'The Test banner disappeared before pointer input.' }
        $x = [int]($area.Left + $area.Width / 2)
        $y = [int]($area.Top + $area.Height / 2)
        # Windows can hit the banner container instead of the text under the pointer.
        # ClickSurface checks the native window. Recheck the exact notice after moving.
        $verify = [Func[bool]]{
            $title = $banner.Title.Current
            $cursor = [Windows.Forms.Cursor]::Position
            !$title.IsOffscreen -and $title.Name -ceq $noticeTitle -and
                $title.BoundingRectangle.Contains([Windows.Point]::new($cursor.X,$cursor.Y))
        }
        if (![KitDesktop]::ClickSurface($banner.Window,$x,$y,$false,$null,$verify)) {
            throw 'The Test banner did not receive pointer input.'
        }
        'Pointer input reached the exact Test banner.' | Add-Content -LiteralPath $receipt
        $updates = Wait-KitCondition {
            foreach ($candidate in [KitDesktop]::VisibleProcessWindows($run.Process.Id)) {
                if ($candidate -eq $window -or $candidate -ne [KitDesktop]::GetForegroundWindow()) { continue }
                $pane = Find-KitControl $candidate 'SettingsUpdatesPane'
                $selection = $null
                if ($pane -and $pane.TryGetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern,[ref]$selection) -and
                    $selection.Current.IsSelected) { $candidate }
            }
        } 20 'notification activation to bring Updates forward' -OnTimeout {
            Save-KitForegroundTimeout 'Notification activation' $run.Process.Id
        }
        Save-KitWindow $updates (Join-Path $Results 'updates.png')
        'Clicked the Windows notification with pointer input and saw the Updates section selected.' | Add-Content -LiteralPath $receipt
        [KitDesktop]::CloseOwnedWindow($updates)
    } finally {
        try {
            if ($run) { Stop-KitLauncher $run $Results }
            Save-Text $timing (Join-Path $Results 'startup-timing.log')
        } finally {
            if (!$feed.Process.HasExited) { $feed.Process.Kill() }
            Complete-KitProcess $feed $entry.Evidence 8 | Out-Null
        }
    }
}
