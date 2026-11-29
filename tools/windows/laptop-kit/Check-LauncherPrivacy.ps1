function Get-KitHardwareBaseline {
    $computer = Get-CimInstance Win32_ComputerSystem -Property Manufacturer,Model,TotalPhysicalMemory -OperationTimeoutSec 6
    $processors = @(Get-CimInstance Win32_Processor -Property Name,NumberOfLogicalProcessors -OperationTimeoutSec 6)
    $modules = @(Get-CimInstance Win32_PhysicalMemory -Property Capacity -OperationTimeoutSec 6)
    $memory = ($modules | Measure-Object Capacity -Sum).Sum
    if (-not $memory) { $memory = $computer.TotalPhysicalMemory }
    $graphics = @(Get-CimInstance Win32_VideoController -Property Name,AdapterRAM,DriverVersion -OperationTimeoutSec 6 |
        ForEach-Object {
            [ordered]@{ Name=$_.Name.Trim(); MemoryBytes=$_.AdapterRAM; Driver=$_.DriverVersion }
        })
    [ordered]@{
        Manufacturer = $computer.Manufacturer.Trim()
        Model = $computer.Model.Trim()
        Processor = @($processors | ForEach-Object { $_.Name.Trim() })
        LogicalProcessors = ($processors | Measure-Object NumberOfLogicalProcessors -Sum).Sum
        MemoryBytes = $memory
        MemoryGB = [math]::Round($memory / 1GB, [MidpointRounding]::AwayFromZero)
        Graphics = $graphics
    }
}

function Invoke-KitPrivacyHardware {
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    $exe = Get-KitStartTarget
    $LauncherHome = New-KitLauncherTestHome $LauncherHome $Private
    Set-KitLauncherProfile 'original' 'dx9'
    $baseline = Get-KitHardwareBaseline
    $baseline | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $Results 'windows-cim.json') -Encoding UTF8

    # Compare identifiers in memory. Only record whether the values were found.
    $serials = @(
        (Get-CimInstance Win32_ComputerSystemProduct -Property IdentifyingNumber -OperationTimeoutSec 6).IdentifyingNumber
        foreach ($class in 'Win32_BIOS','Win32_BaseBoard','Win32_SystemEnclosure','Win32_PhysicalMemory','Win32_DiskDrive') {
            (Get-CimInstance $class -Property SerialNumber -OperationTimeoutSec 6).SerialNumber
        }
    ) | ForEach-Object { ([string]$_).Trim() } | Where-Object { $_ } | Select-Object -Unique
    $run = Start-KitDesktopLauncher $exe
    $settingsWindow = [IntPtr]::Zero
    try {
        $window = Get-KitLauncherWindow $run.Process
        Wait-KitHome $window
        $settingsWindow = Open-KitSettings $window
        Invoke-KitControl (Find-KitControl $settingsWindow 'Panes') 'Privacy' -Name
        Invoke-KitControl $settingsWindow ("See what" + [char]0x2019 + "s sent in usage data") -Name
        $preview = Wait-KitCondition {
            foreach ($handle in [KitDesktop]::VisibleProcessWindows($run.Process.Id)) {
                $node = Find-KitControl $handle 'The exact text of one event' -Name -AllowOffscreen
                if ($node) { return @{ Window=$handle; Element=$node } }
            }
        } 15 'the example usage event in Settings Privacy'
        $text = Get-KitAutomationText $preview.Element
        $body = $text.Trim()
        if (($start = $body.IndexOf('{')) -ge 0 -and ($end = $body.LastIndexOf('}')) -gt $start) {
            $body = $body.Substring($start, $end - $start + 1)
        }
        try { $event = ConvertFrom-Json -InputObject $body }
        catch {
            throw 'UI Automation exposed the preview label but did not return a complete JSON example.'
        }
        $facts = $event.properties
        if (-not $facts) { throw 'The preview example has no properties.' }
        $identifiers = [ordered]@{
            ComputerNamePresent = $body -match ('(?i)"[^"]*\b' + [regex]::Escape([Environment]::MachineName) + '\b[^"]*"')
            WindowsAccountPresent = $body -match ('(?i)"[^"]*\b' + [regex]::Escape([Environment]::UserName) + '\b[^"]*"')
            SerialPresent = @($serials | Where-Object { $body -match ('(?i)(?<!\w)' + [regex]::Escape($_) + '(?!\w)') }).Count -gt 0
            SerialValuesChecked = @($serials).Count
            IdentifierFieldsPresent = @($facts.PSObject.Properties.Name |
                Where-Object { $_ -match 'serial|hostname|(?:computer|machine|user|account)_?name' }).Count -gt 0
        }
        $identifiers | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Results 'identifier-check.json') -Encoding UTF8
        if ($identifiers.ComputerNamePresent -or $identifiers.WindowsAccountPresent -or $identifiers.SerialPresent -or
            $identifiers.IdentifierFieldsPresent) {
            throw 'The example contained a matched private identifier. Its values were withheld from the receipt.'
        }
        $hardware = [ordered]@{}
        foreach ($name in 'pc_model','processor','processor_cores','pc_arch','app_arch','memory_gb','graphics',
                'graphics_memory_gb','graphics_driver','display_width','display_height','display_hz','language','windows','app') {
            $hardware[$name] = $facts.$name
        }
        $gpu = $baseline.Graphics | Where-Object Name -eq $facts.graphics | Select-Object -First 1
        $comparison = [ordered]@{
            Model = $facts.pc_model -eq ($baseline.Manufacturer + ' ' + $baseline.Model)
            Processor = $facts.processor -in $baseline.Processor
            LogicalProcessors = $facts.processor_cores -eq $baseline.LogicalProcessors
            Memory = $facts.memory_gb -eq $baseline.MemoryGB
            Graphics = $null -ne $gpu
            GraphicsMemory = $null -ne $gpu -and $null -ne $gpu.MemoryBytes -and
                $facts.graphics_memory_gb -eq [math]::Round($gpu.MemoryBytes / 1GB, [MidpointRounding]::AwayFromZero)
            GraphicsDriver = $null -ne $gpu -and $facts.graphics_driver -eq $gpu.Driver
        }
        [ordered]@{ Preview=$hardware; Match=$comparison; PropertyNames=@($facts.PSObject.Properties.Name) } |
            ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $Results 'hardware-preview.json') -Encoding UTF8
        $beforeDismiss = [IO.File]::ReadAllLines($run.LauncherTrace).Length
        Invoke-KitControl $preview.Window 'Done' -Name
        Wait-KitKeyboardSheetClose $run $beforeDismiss
        $different = @($comparison.Keys | Where-Object { -not $comparison[$_] })
        if ($different.Count) { throw "The usage preview and Windows CIM differed on $($different -join ', ')." }
    } finally {
        try {
            if ($settingsWindow -ne [IntPtr]::Zero) {
                [KitDesktop]::CloseOwnedWindow($settingsWindow)
                Wait-KitCondition {
                    $settingsWindow -notin [KitDesktop]::VisibleProcessWindows($run.Process.Id)
                } 8 'the owned Settings window to close' | Out-Null
            }
        } finally { Stop-KitLauncher $run $Results -RequireCleanExit }
    }
}
