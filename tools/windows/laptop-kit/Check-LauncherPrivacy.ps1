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

function Get-KitSoftwareGraphics([string]$Name) {
    $basic = @('Microsoft Basic Render Driver','Microsoft Basic Display Adapter')
    if ($Name -notin $basic) { return }
    $probe = Join-Path $Kit 'probes\media-probe.exe'
    if (!(Test-Path -LiteralPath $probe -PathType Leaf)) { return }
    $entry = New-RunContext 'graphics-adapters'
    $run = Start-KitProcess $probe 'adapter' $entry.Folder -NoWindow
    $done = Complete-KitProcess $run $entry.Evidence 10
    if ($done.TimedOut) { return }
    $lines = @(Get-Content -LiteralPath $done.Stdout)
    if ($lines -cnotcontains 'DXGI adapter inventory complete') { return }
    $adapters = @(
        foreach ($line in $lines) {
            if ($line -cmatch '^DXGI adapter (\d+): (.*) \| dedicated video bytes=(\d+) \| shared bytes=\d+ \| software=([01])$') {
                @{ Index=[int]$Matches[1]; Name=$Matches[2]; Bytes=[uint64]$Matches[3]; Software=$Matches[4] -eq '1' }
            }
        }
    )
    if (!$adapters.Count -or @($adapters | Where-Object { -not $_.Software -and $_.Name -notin $basic }).Count) { return }
    $matching = @($adapters | Where-Object Name -eq $Name)
    if (!$matching.Count) { return }
    foreach ($adapter in $matching) {
        $adapter.Driver = 'unknown'
        foreach ($line in $lines) {
            if ($line -cmatch "^DXGI adapter $($adapter.Index) driver: (\d+\.\d+\.\d+\.\d+)$") {
                $adapter.Driver = $Matches[1]
                break
            }
        }
    }
    # Windows can expose the same Basic renderer in more than one enumeration slot.
    $reference = $matching[0]
    if (@($matching | Where-Object { $_.Bytes -ne $reference.Bytes -or $_.Driver -ne $reference.Driver }).Count) { return }
    $reference
}

function Compare-KitHardwarePreview($Facts, $Baseline, $SoftwareGraphics) {
    $gpu = $Baseline.Graphics | Where-Object Name -eq $Facts.graphics | Select-Object -First 1
    $memory = $gpu.MemoryBytes
    $driver = $gpu.Driver
    if (!$gpu -and $SoftwareGraphics) {
        $gpu = $SoftwareGraphics
        $memory = $SoftwareGraphics.Bytes
        $driver = $SoftwareGraphics.Driver
    }
    $virtual = $Baseline.Manufacturer -eq 'QEMU' -and $Baseline.Model -eq 'QEMU Virtual Machine'
    [ordered]@{
        Model = $Facts.pc_model -eq ($Baseline.Manufacturer + ' ' + $Baseline.Model) -or
            ($virtual -and $Facts.pc_model -eq 'no model given')
        Processor = $Facts.processor -in $Baseline.Processor -or
            ($virtual -and $Facts.processor -eq 'unknown' -and $Baseline.Processor.Count -gt 0 -and
                -not @($Baseline.Processor -notmatch '^virt-\d+(\.\d+)+$').Count)
        LogicalProcessors = $Facts.processor_cores -eq $Baseline.LogicalProcessors
        Memory = $Facts.memory_gb -eq $Baseline.MemoryGB
        Graphics = $null -ne $gpu -and $gpu.Name -eq $Facts.graphics
        GraphicsMemory = $null -ne $memory -and
            $Facts.graphics_memory_gb -eq [math]::Round($memory / 1GB, [MidpointRounding]::AwayFromZero)
        GraphicsDriver = $null -ne $driver -and $Facts.graphics_driver -eq $driver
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
        $software = if ($facts.graphics -notin $baseline.Graphics.Name) {
            Get-KitSoftwareGraphics $facts.graphics
        }
        $comparison = Compare-KitHardwarePreview $facts $baseline $software
        [ordered]@{
            Preview=$hardware; Match=$comparison; SoftwareGraphics=$software
            PropertyNames=@($facts.PSObject.Properties.Name)
        } |
            ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $Results 'hardware-preview.json') -Encoding UTF8
        $beforeDismiss = [IO.File]::ReadAllLines($run.LauncherTrace).Length
        Invoke-KitControl $preview.Window 'Done' -Name
        Wait-KitKeyboardSheetClose $run $beforeDismiss
        $different = @($comparison.Keys | Where-Object { -not $comparison[$_] })
        if ($different.Count) { throw "The usage preview and Windows CIM differed on $($different -join ', ')." }
        if ($software) {
            $script:KitStepDetail = 'DXGI found no hardware graphics adapter. The preview matches the software renderer, while CIM lists the display controller.'
        }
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
