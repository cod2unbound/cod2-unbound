#Requires -Version 5.1
# Run from the assembled kit while its Test installation is present, outside a kit run.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Preference','On12')][string]$Check,
    [Parameter(Mandatory)][string]$GamePath
)
$ErrorActionPreference = 'Stop'
if ($env:COD2_KIT_ONLINE -eq '1') { throw 'Use an offline kit session.' }
$runName = 'graphics-' + [guid]::NewGuid().ToString('N')
. (Join-Path $PSScriptRoot 'Run-Laptop.ps1') -Mode Status -GamePath $GamePath -RunId $runName | Out-Null
Assert-StandardUser
$created = $false
$lock = New-KitLock
$owned = $false
try {
    try { $owned = $lock.WaitOne(0) }
    catch [Threading.AbandonedMutexException] { $owned = $true }
    if (!$owned) { throw 'Wait for the other kit run to finish.' }
    foreach ($path in @($AppDataRoot,$KitScratchRoot,$KitProfile,(Join-Path $Kit 'results'),$RunResults)) {
        if ((Test-Path -LiteralPath $path) -and ((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw 'Use ordinary folders for the kit and its results.'
        }
    }
    if (Test-Path -LiteralPath $KitProfile) { throw 'Expected a fresh kit folder.' }
    $KitKeySlot = [guid]::NewGuid().ToString('N')
    $Private = New-Folder $KitProfile
    $created = $true
    $Results = New-Folder $RunResults
    $GamePath = Get-DataRoot $GamePath
    Stop-KitIfNoGame
    Initialize-KitLauncherDesktop
    if ($Check -eq 'Preference') {
        $exe = Join-Path $InstallRoot 'launcher\CoD2Unbound.Windows.exe'
        Stop-KitIfMissing $exe 'Install the Test launcher first.'
        Assert-KitPlainFixturePath $exe
        $assembly = [IO.Path]::ChangeExtension($exe,'dll')
        Assert-KitPlainFixturePath $assembly
        if (![Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($assembly)).Contains('CoD2Unbound.UpdateFixture')) {
            throw 'The installed launcher is missing the test profile support.'
        }
        Save-KitGraphicsPreferences $InstallRoot (New-Folder (Join-Path $Results 'before'))
        Set-KitLauncherProfile 'original' 'dx9'
        [IO.File]::WriteAllText((Join-Path $LauncherHome 'launcher\.launcher-setup-complete'), "prepared" + [char]10)
        $run = Start-KitProcess $exe '' $LauncherHome (Get-KitLauncherSettings)
        try {
            $app = Get-KitLauncherWindow $run.Process
            Wait-KitHome $app
            $settings = Open-KitSettings $app
            try {
                Invoke-KitControl (Find-KitControl $settings 'Panes') 'Display' -Name
                Wait-KitCondition { Find-KitControl $settings 'Open Graphics Settings' -Name -AllowOffscreen } 18 'the two-chip Display row' | Out-Null
                [void](Read-Host 'Compare both editions with Windows graphics settings. Return to Display, check the choices again and press Enter here')
                Save-KitGraphicsPreferences $InstallRoot (New-Folder (Join-Path $Results 'after'))
            } finally { [KitDesktop]::CloseOwnedWindow($settings) }
        } finally { Stop-KitLauncher $run (New-Folder (Join-Path $Results 'launcher')) -RequireCleanExit }
    }
    $passes = if ($Check -eq 'On12') { 'default','requested' } else { 'installed' }
    try {
        Invoke-TestKey 'seed'
        foreach ($edition in 'original','cod2x') {
            foreach ($pass in $passes) {
                $entry = New-RunContext "$edition-$pass"
                $profilePath = New-Folder (Join-Path $entry.Folder 'profile')
                New-TestProfile $profilePath
                $exe = if ($pass -eq 'installed') { Get-Binary $edition -Root $InstallRoot } else { Get-Binary $edition }
                Assert-KitPlainFixturePath $exe
                $options = (Get-EngineArgs $profilePath $GamePath) +
                    ' +set net_noudp 1 +set r_fullscreen 0 +set snd_volume 0 +set r_rendererPreference dx9 +set r_aaSamples 1 +set com_introPlayed 1'
                $request = if ($pass -eq 'requested') { '1' } else { $null }
                $game = Start-KitProcess $exe $options $entry.Folder @{COD2_D3D9ON12=$request}
                try {
                    $window = Get-KitGameWindow $game.Process
                    $log = Join-Path $profilePath 'main\console_mp.log'
                    Wait-KitCondition {
                        (Test-Path -LiteralPath $log) -and (Select-String -LiteralPath $log -SimpleMatch 'Working directory:' -Quiet)
                    } 45 'game startup' | Out-Null
                    Focus-KitWindow $window
                    [KitDesktop]::SendGameConsole($window,'wait 30; screenshot kit-graphics')
                    $picture = Join-Path $profilePath 'main\screenshots\kit-graphics.tga'
                    if (-not ('KitFrames' -as [type])) {
                        Add-Type -Path (Join-Path $Kit 'Compare-Frames.cs') -ReferencedAssemblies System.Drawing
                    }
                    Wait-KitCondition { [KitFrames]::IsComplete($picture) } 30 'the menu picture' | Out-Null
                    Copy-Item -LiteralPath $picture -Destination $entry.Evidence
                    $game.Process.Modules | Where-Object ModuleName -in 'd3d9.dll','d3d9on12.dll','d3d12.dll' |
                        Select-Object -ExpandProperty ModuleName | Set-Content (Join-Path $entry.Evidence 'modules.txt')
                } finally {
                    if (!$game.Process.HasExited) { [void]$game.Process.CloseMainWindow() }
                    $exit = Complete-KitProcess $game $entry.Evidence 20
                    Save-GameEvidence $profilePath $entry.Evidence
                }
                if ($exit.TimedOut -or $exit.ExitCode) { throw "Game did not exit cleanly for $edition $pass." }
            }
        }
    } finally { Invoke-TestKey 'clear' }
    "Compare the adapter logs, stderr and pictures in $Results. Loaded modules alone do not prove which driver drew the scene."
} finally {
    try { if ($created) { Remove-KitScratch $KitProfile } }
    finally {
        if ($owned) { $lock.ReleaseMutex() }
        $lock.Dispose()
    }
}
