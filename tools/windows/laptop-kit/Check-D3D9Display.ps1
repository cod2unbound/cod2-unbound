function New-KitD3D9DecalFixture([string]$GameHome, [string]$GameData) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $name = 'fx/explosions/grenadeExp_concrete.efx'
    $archive = [IO.Compression.ZipFile]::OpenRead((Join-Path $GameData 'main\iw_07.iwd'))
    try {
        $entry = $archive.GetEntry($name)
        if (!$entry) { throw 'The concrete grenade effect is absent from the game data.' }
        $reader = [IO.StreamReader]::new($entry.Open())
        try { $source = $reader.ReadToEnd() } finally { $reader.Dispose() }
    } finally { $archive.Dispose() }
    $tint = [regex]'(?ms)(^Decal\s*\{[^}]*?\brgb\s*\{\s*curve\s*\[\s*0)[^\r\n]+'
    if ($tint.Matches($source).Count -ne 1) { throw 'The grenade decal tint fixture did not match exactly once.' }
    $path = Join-Path $GameHome ('main\' + $name.Replace('/', '\'))
    [void](New-Folder (Split-Path $path -Parent))
    [IO.File]::WriteAllText($path, $tint.Replace($source, '${1} 1 0.125 0.25', 1), [Text.Encoding]::ASCII)
}

function New-KitD3D9JpegFixture([string]$GameHome) {
    Add-Type -AssemblyName System.Drawing
    $image = [Drawing.Bitmap]::new(256, 128)
    $brush = [Drawing.Graphics]::FromImage($image)
    try {
        $brush.FillRectangle([Drawing.Brushes]::Red, 0, 0, 128, 128)
        $brush.FillRectangle([Drawing.Brushes]::Blue, 128, 0, 128, 128)
        $image.Save((Join-Path $GameHome 'main\kit-red-blue.jpg'), [Drawing.Imaging.ImageFormat]::Jpeg)
    } finally { $brush.Dispose(); $image.Dispose() }
}

function Invoke-KitD3D9Display {
    param(
        [Parameter(Mandatory)][ValidateSet('original','cod2x')][string]$Edition,
        [Parameter(Mandatory)][ValidateSet('dx9','dx7')][string]$Renderer,
        [Parameter(Mandatory)][ValidateSet('Scene','Jpeg','Gamma')][string]$Scenario
    )
    Stop-KitIfNoGame
    Assert-Offline
    $binaryRoot = if ($Scenario -eq 'Jpeg') { Join-Path $KitProfile 'jpeg-probe' } else { Join-Path $Kit 'portable' }
    $binary = Get-Binary $Edition -Root $binaryRoot
    Stop-KitIfMissing $binary 'The display client for this step is missing. For JPEG, stage the local probe described in windows-kit-display.md.'
    Assert-KitPlainFixturePath $binary
    Wait-KitCooling
    Initialize-KitDesktop
    $homePath = New-Folder (Join-Path $Private 'game')
    $fixture = Initialize-KitLauncherPictureData $homePath -GameArchives
    $gameData = Get-KitSetupGamePath $fixture
    New-TestProfile $homePath
    $arguments = (Get-EngineArgs $homePath $gameData) +
        " +set r_rendererPreference $Renderer +set r_mode 800x600 +set r_aaSamples 1" +
        ' +set net_noudp 1 +set sv_pure 0 +set cg_marks 1 +set com_introPlayed 1 +set g_gametype dm'
    $shots = @()
    $binds = @()
    if ($Scenario -eq 'Scene') {
        New-KitD3D9DecalFixture $homePath $gameData
        $shots = @('before-blast','saved-screen','coloured-mark')
        $arguments += ' +set r_fullscreen 0 +set r_ignorehwgamma 1'
        Write-Host 'Play Carentan. Capture the steady view with F8, blur with F9, and the mark after the blur with F10.'
    } elseif ($Scenario -eq 'Jpeg') {
        New-KitD3D9JpegFixture $homePath
        $shots = @('raw-jpeg')
        $arguments += ' +set r_fullscreen 0 +set r_ignorehwgamma 1 +set r05_jpeg_check 1'
        Copy-Item -LiteralPath (Join-Path $homePath 'main\kit-red-blue.jpg') -Destination $Results
    } else {
        $arguments += " +set r_fullscreen 1 +set r_borderless 0 +set r_mode $([KitDesktop]::CurrentMode()) +set r_ignorehwgamma 0 +set r_gamma 1"
        $photos = New-Folder (Join-Path $Results 'physical-display')
        Write-Host "Follow the gamma recipe in windows-kit-display.md. Save display photos or independent ramp readings to $photos."
    }
    for ($i = 0; $i -lt $shots.Count; $i++) {
        $binds += ('bind F{0} "screenshot kit-{1}"' -f ($i + 8), $shots[$i])
    }
    if ($binds.Count) {
        $binds | Set-Content -LiteralPath (Join-Path $homePath 'main\display-check.cfg') -Encoding Ascii
        $arguments += ' +exec display-check.cfg'
    }
    $arguments += ' +devmap mp_carentan'
    $log = Join-Path $homePath 'main\console_mp.log'
    if ($Scenario -ne 'Jpeg') {
        $attention = Join-Path $Results 'display-instructions.txt'
        "Follow the $Scenario recipe in windows-kit-display.md. Use /quit to finish. Evidence: $Results" |
            Set-Content -LiteralPath $attention
        Write-Host (Get-Content -LiteralPath $attention -Raw)
    }
    $game = Start-KitProcess $binary $arguments $Private @{COD2_CRASH_NOPOPUP='1'}
    if ($Scenario -eq 'Jpeg') {
        try {
            $window = Get-KitGameWindow $game.Process
            Wait-KitCondition {
                (Test-Path -LiteralPath $log) -and (Select-String -LiteralPath $log -SimpleMatch 'CL_InitCGame:' -Quiet)
            } 45 'Carentan for the raw JPEG picture' | Out-Null
            Enter-KitPlay $window
            Focus-KitWindow $window
            [KitDesktop]::SendGameConsole($window, 'screenshot kit-raw-jpeg')
            Wait-KitCondition {
                Test-Path -LiteralPath (Join-Path $homePath 'main\screenshots\kit-raw-jpeg.tga') -PathType Leaf
            } 12 'the raw JPEG picture' | Out-Null
        } finally {
            if (!$game.Process.HasExited) { [void]$game.Process.CloseMainWindow() }
            try { $result = Complete-KitProcess $game $Results 8 }
            finally { Save-GameEvidence $homePath $Results }
        }
    } else {
        try { $result = Complete-KitProcess $game $Results 900 }
        finally { Save-GameEvidence $homePath $Results }
    }
    if ($result.TimedOut -or $result.ExitCode -ne 0) { throw 'The display check did not exit cleanly.' }
    if (!(Select-String -LiteralPath (Join-Path $Results 'console_mp.log') -SimpleMatch "Using Direct3D $($Renderer.Substring(2)) code path" -Quiet)) {
        throw 'The requested renderer was not confirmed in the client log.'
    }
    foreach ($shot in $shots) {
        $path = Join-Path $homePath "main\screenshots\kit-$shot.tga"
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing capture: $shot." }
        Copy-Item -LiteralPath $path -Destination $Results
    }
    $script:KitStepDetail = if ($Scenario -eq 'Gamma') {
        'The renderer log is saved. Use the independent display photos or ramp readings for the brightness verdict.'
    } else {
        'The renderer and capture files are present. Visual review is required. See windows-kit-display.md.'
    }
    if ($Scenario -eq 'Gamma' -and -not (Get-ChildItem -LiteralPath $photos -File)) {
        throw [NotSupportedException]::new('The game log was saved. No physical display photo or independent ramp reading was recorded.')
    }
    $script:KitStepDetail | Set-Content -LiteralPath (Join-Path $Results 'visual-review.txt')
    $script:KitVisualReview = $true
}
