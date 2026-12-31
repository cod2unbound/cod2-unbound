#Requires -Version 5.1
$ErrorActionPreference = 'Stop'
$Mode = 'Status'
. (Join-Path $PSScriptRoot 'Common.ps1')
. (Join-Path $PSScriptRoot 'Check-Installed.ps1')
. (Join-Path $PSScriptRoot 'Check-Machine.ps1')
. (Join-Path $PSScriptRoot 'Check-PublicPlay.ps1')
. (Join-Path $PSScriptRoot 'Check-Desktop.ps1')
. (Join-Path $PSScriptRoot 'Check-Surfaces.ps1')
. (Join-Path $PSScriptRoot 'Check-CustomMod.ps1')

# The shared action entry point must reject these before it even queries UI Automation.
foreach ($name in @('Use key from disc install' + [char]0x2026; 'Import from the installed game';
    'Import from this install'; 'From your Call of Duty 2 install' + [char]0x2026; 'ImportInstall'; 'UseDiscKey')) {
    try {
        Invoke-KitControl ([IntPtr]::Zero) $name -Name
        throw 'Unsafe action was accepted.'
    } catch {
        if ($_.Exception -isnot [ArgumentException] -or $_.Exception.Message -notlike 'Retail action is forbidden*') {
            throw
        }
    }
}
foreach ($line in @('localhost resolved to 127.0.0.2:20710', 'AutoUpdate resolved to [::1]:28960',
    '127.0.0.1:50768 resolved to 127.0.0.1:-14768',
    'Resolving master server localhost', 'Unlisted server started')) {
    if (Find-KitExternalLookup $line) { throw "Rejected a local line: $line" }
}
foreach ($line in @('cod2master.example resolved to 192.0.2.5:20710',
    'Resolving authorization server cod2master.example',
    'AutoUpdate resolved to [2001:db8::1]:28960',
    'public.example resolved to 127.0.0.1:20710',
    '127.0.0.1:50768 resolved to 192.0.2.5:-14768')) {
    if ((Find-KitExternalLookup $line) -cne $line) { throw "Missed an external lookup: $line" }
}
foreach ($pair in @(@($false,$false), @($true,$true))) {
    try { Assert-KitPublicPlay $pair[0] $pair[1]; throw 'Unsafe internet route passed.' }
    catch {
        if ($_.Exception.Message -ne 'Internet play requires an online physical laptop run.') { throw }
    }
}
Assert-KitPublicPlay $true $false
$originalTrace = $env:COD2_FRAME_TRACE_FILE
try {
    $env:COD2_FRAME_TRACE_FILE = 'must-not-leak.bin'
    if ((New-KitPublicStartInfo 'cod2_win32.exe').EnvironmentVariables.ContainsKey('COD2_FRAME_TRACE_FILE')) {
        throw 'The public menu-only engine start inherited a frame trace.'
    }
} finally { $env:COD2_FRAME_TRACE_FILE = $originalTrace }
if ((Get-KitPublicAnsweredCount '1 server answered.') -ne 1 -or
    (Get-KitPublicAnsweredCount '2 servers answered. Updated just now.') -ne 2 -or
    (Get-KitPublicAnsweredCount ("246 servers " + [char]0x00b7 + ' just now')) -ne 246 -or
    $null -ne (Get-KitPublicAnsweredCount '83 of 252 answered') -or
    $null -ne (Get-KitPublicAnsweredCount 'Refresh stopped. 2 servers answered.')) {
    throw 'The public refresh must use the launcher completion text.'
}
$rows = @(
    [pscustomobject]@{Players=0; Slots=10; Title='Empty, Toujane, Original 1.3'}
    [pscustomobject]@{Players=12; Slots=12; Title='Full, Toujane, Original 1.3'}
    [pscustomobject]@{Players=4; Slots=16; Title='Locked, Toujane, Original 1.3, needs a password'}
    [pscustomobject]@{Players=4; Slots=16; Title='Other, Toujane, CoD2x'}
    [pscustomobject]@{Players=4; Slots=16; Title='Stock, Toujane, Original 1.3'}
)
$candidates = @(Get-KitJoinCandidates $rows 'original')
if ($candidates.Count -ne 1 -or $candidates[0].Title -notlike 'Stock,*') { throw 'Public candidate restrictions failed.' }
$refusal = 'Server disconnected: You were kicked for a version mismatch.'
if ((Find-KitPublicStop ("Server joined.`n$refusal")) -cne $refusal) { throw 'Public refusal message was not preserved.' }
foreach ($refusal in 'Server uses a different version.', 'Unpure client detected.', 'Anti-cheat required.', 'Checksum mismatch.') {
    if ((Find-KitPublicStop $refusal) -cne $refusal) { throw "Missed a public refusal: $refusal" }
}
$root = Join-Path ([IO.Path]::GetTempPath()) ('kit-tests-' + [guid]::NewGuid().ToString('N'))
try {
    $KitProfile = $root
    $KitScratchRoot = $root
    . (Join-Path $PSScriptRoot 'Laptop-Steps.ps1')
    foreach ($edition in 'original','cod2x') {
        foreach ($renderer in 'dx9','dx7') {
            foreach ($variant in 'scene','jpeg','gamma') {
                $id = "display-$edition-$renderer-$variant"
                $display = @($Steps | Where-Object Id -eq $id)
                if ($display.Count -ne 1 -or $display[0].Edition -ne $edition -or $display[0].Renderer -ne $renderer -or
                    $display[0].Consent -ne ($variant -ne 'jpeg')) {
                    throw "The display capture step is missing or misconfigured: $id."
                }
            }
        }
    }
    $pictureHome = New-Folder (Join-Path $root 'picture-home')
    $pictureSettings = New-Folder (Join-Path $pictureHome 'launcher')
    $dataPathFile = Join-Path $pictureSettings 'data-path.txt'
    $outsideFixture = New-Folder (Join-Path $root 'other-install')
    [IO.File]::WriteAllText($dataPathFile, $outsideFixture)
    try {
        Assert-KitLauncherPictureData $pictureHome
        throw 'Setup or picture accepted a game folder the kit did not make.'
    } catch {
        if ($_.Exception.Message -notlike 'Kit Setup and launcher pictures require a made-up game folder*') { throw }
    }
    & {
        $LauncherHome = $pictureHome
        try {
            Invoke-KitControl ([IntPtr]::Zero) 'Set Up Again' -Name
            throw 'Set Up Again accepted a game folder the kit did not make.'
        } catch {
            if ($_.Exception.Message -notlike 'Kit Setup and launcher pictures require a made-up game folder*') { throw }
        }
    }
    $setupRoot = Initialize-KitLauncherPictureData $pictureHome 'yours-found'
    Assert-KitLauncherPictureData $pictureHome $setupRoot
    try {
        Assert-KitLauncherPictureData $pictureHome $outsideFixture
        throw 'Setup accepted a preview root the kit did not make.'
    } catch {
        if ($_.Exception.Message -notlike 'Kit Setup and launcher pictures require a made-up game folder*') { throw }
    }
    if (@($Steps.Id | Sort-Object -Unique).Count -ne $Steps.Count) { throw 'Laptop step IDs must be unique.' }
    foreach ($edition in 'original','cod2x') {
        foreach ($renderer in 'dx9','dx7') {
            $repeats = @($Steps | Where-Object {
                $_.Id -like 'match-*-fullscreen*' -and $_.Edition -eq $edition -and $_.Renderer -eq $renderer
            })
            if ($repeats.Count -ne 3) { throw "Expected three $edition $renderer exclusive matches." }
        }
    }
    foreach ($id in 'frame-wait','launcher-jump-pointer','launcher-jump-pointer-repeat','launcher-queued-navigation','launcher-sheet-dimming',
        'launcher-problem-report','launcher-close-dialogs','launcher-close-busy','launcher-setup-config',
        'launcher-servers-launch-row','launcher-servers-launch-tab','launcher-servers-launch-search',
        'launcher-settings-launch-after-close','match-cod2x-join-anyway',
        'launcher-tab-names','launcher-sheet-menu-keys','launcher-settings-tooltip',
        'launcher-bind-inputs','launcher-bind-chain','launcher-held-approvals','launcher-activation-running','launcher-activation-closed',
        'launcher-activation-start','launcher-activation-explorer','launcher-activation-browser','launcher-taskbar-caption',
        'notice-control','launcher-update-notice-foreground','launcher-update-notice-minimized','launcher-update-notice-minimized-foreground','launcher-update-notice-closed',
        'launcher-update-notice-history','harbor-water-original-dx9','harbor-water-original-dx7','harbor-water-cod2x-dx9','harbor-water-cod2x-dx7',
        'resolution-original','carentan-direct-2','carentan-direct-3','download-original','download-cod2x','download-cod2x-zpam',
        'custom-mod-original-ordinary','custom-mod-original-far','custom-mod-cod2x-ordinary','custom-mod-cod2x-far',
        'carentan-installed-2','carentan-installed-3','collect-dumps') {
        if ($id -notin $Steps.Id) { throw "Laptop check is missing $id." }
    }
    foreach ($id in 'launcher-activation-start','launcher-activation-explorer','launcher-activation-browser','launcher-update-notice-history') {
        if (($Steps | Where-Object Id -eq $id).Prompt) { throw "The installed shell route $id must run directly." }
    }
    $main = New-Folder (Join-Path $root 'main')
    $KitKeySlot = 'fixture-test'
    Write-KitFixtureLaunchRecord
    $saved = [IO.File]::ReadAllText($FixtureLaunchRecord) | ConvertFrom-Json
    if (!(Test-KitFixtureLaunchRecord) -or $saved.HOME -ne $LauncherHome -or
        $saved.COD2X_TEST_SERVICE_URL -cne 'http://127.0.0.1:9') {
        throw 'The shell record did not inherit the kit process settings.'
    }
    [IO.File]::WriteAllText($KeyMarker,'sample')
    Write-KitFixtureLaunchRecord
    $saved = [IO.File]::ReadAllText($FixtureLaunchRecord) | ConvertFrom-Json
    if ($saved.COD2_UNBOUND_TEST_WINDOWS_CREDENTIALS -cne '1') { throw 'The shell record was not updated.' }
    Remove-KitFixtureLaunchRecord
    if ([IO.File]::Exists($FixtureLaunchRecord)) { throw 'The shell record was not removed.' }
    [IO.File]::WriteAllText((Join-Path $main 'iw_00.iwd'), 'fixture archive')
    [IO.File]::WriteAllText((Join-Path $main 'config_mp.cfg'), 'synthetic retail profile marker')
    $inventory = @(Get-KitArchiveInventory $root)
    if ($inventory.Count -ne 1 -or $inventory[0] -notmatch 'main[/\\]iw_00\.iwd$') {
        throw 'The inventory must contain only archive names and sizes.'
    }
    if ($env:OS -eq 'Windows_NT' -and $root -match '^[a-zA-Z]:\\') {
        foreach ($index in 1..15) {
            [IO.File]::WriteAllText((Join-Path $main ('iw_{0:00}.iwd' -f $index)), 'fixture archive')
        }
        if ((Get-DataRoot ('\\?\' + $root)) -ne (Get-DataRoot $root)) {
            throw 'Engine discovery must return an ordinary Windows game path.'
        }
    }
    $timing = @(
        '{"serverAddress":"127.0.0.1:28960","endedAt":"2026-11-23T14:00:00Z","frameCount":120}',
        '{"serverAddress":"127.0.0.1:28961","endedAt":"2026-11-23T14:05:00Z","frameCount":120}',
        '{"serverAddress":"127.0.0.1:28960","endedAt":"2026-11-23T14:05:00Z","frameCount":120,"capFPS":250,"frameTimeP50MS":24,"unrelated":"do not retain"}'
    )
    $stats = New-Folder (Join-Path $main 'stats')
    $timing | Set-Content -LiteralPath (Join-Path $stats 'matches.jsonl') -Encoding ASCII
    $record = @(Get-KitPublicMatchTiming $root ([DateTimeOffset]'2026-11-23T14:01:00Z') @('127.0.0.1:28960'))
    if ($record.Count -ne 1 -or $record[0].frameTimeP50MS -ne 24 -or $record[0].capFPS -ne 250 -or
        $record[0].PSObject.Properties['unrelated']) {
        throw 'Public match timing included an unrelated field or record.'
    }
} finally { Remove-KitScratch $root }

Add-Type -AssemblyName System.Drawing
# The primary button can appear in UI Automation before the dialog body is on screen.
& {
    function Find-KitControl($Window, $Value, [switch]$Name, [switch]$AllowOffscreen) {
        if (!$Name -or !$Window.ContainsKey($Value)) { return }
        $area = $Window[$Value]
        if ($AllowOffscreen -or !$area.IsEmpty) { [pscustomobject]@{ Current = @{ BoundingRectangle=$area } } }
    }
    $button = [Drawing.Rectangle]::new(700,600,140,32)
    $details = [Drawing.Rectangle]::new(800,220,90,32)
    $dialog = @{ 'Use This Config' = $button }
    $last = @{ Layout=$null }
    if (Test-KitReviewLayout $dialog $last) { throw 'Review captured while only the action was ready.' }
    $dialog['Show details'] = [Drawing.Rectangle]::Empty
    if (Test-KitReviewLayout $dialog $last) { throw 'Review captured with an offscreen body.' }
    $dialog['Show details'] = $details
    if (Test-KitReviewLayout $dialog $last) { throw 'Review captured before a second layout sample.' }
    $dialog['Use This Config'] = [Drawing.Rectangle]::new(700,620,140,32)
    if (Test-KitReviewLayout $dialog $last) { throw 'Review captured while the dialog was moving.' }
    if (!(Test-KitReviewLayout $dialog $last)) { throw 'The ready review was never captured.' }
    $dialog.Remove('Show details')
    if (Test-KitReviewLayout $dialog $last) { throw 'Review stayed ready after losing its body.' }
    $dialog['Show details'] = $details
    if (Test-KitReviewLayout $dialog $last) { throw 'A stale layout sample was reused.' }
}

'Laptop kit safety checks passed.'
