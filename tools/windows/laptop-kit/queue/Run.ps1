[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$GameData)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = [IO.Path]::GetFullPath($PSScriptRoot)
$base = [IO.Path]::GetFullPath((Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'Temp\cod2-lead-queue'))
$data = (Get-Item -LiteralPath $GameData).FullName.TrimEnd('\')
if (($root -ne $base -and !$root.StartsWith("$base\",[StringComparison]::OrdinalIgnoreCase)) -or
    $data -notmatch '^[A-Za-z]:\\' -or ($root + $data) -match '[+";\r\n]' -or
    "$root\".StartsWith("$data\",[StringComparison]::OrdinalIgnoreCase) -or
    "$data\".StartsWith("$root\",[StringComparison]::OrdinalIgnoreCase)) { throw 'Check the kit and game folders.' }
foreach ($path in @($root,$data)) {
    $part = [IO.DirectoryInfo]::new($path)
    while ($null -ne $part) {
        if ($part.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Choose a direct path.' }
        $part = $part.Parent
    }
}
foreach ($n in 0..15) {
    $archive = Get-Item -LiteralPath (Join-Path $data ('main\iw_{0:D2}.iwd' -f $n))
    if ($archive.Length -le 0) { throw 'Expected original game files.' }
}
$exe = Join-Path $root 'cod2_win32.exe'
if ((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ne (Get-Content -LiteralPath "$root\client.sha256" -Raw).Trim()) { throw 'Wrong test build.' }
$out = Join-Path $root ('results-' + [Guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $out | Out-Null
$deadline = [DateTime]::UtcNow.AddMinutes(11)
function Run-Queue([string]$Mode, [int]$Cap) {
    if ([DateTime]::UtcNow.AddSeconds(90) -gt $deadline) { throw 'Kit deadline' }
    $name = "$Mode-$Cap"
    $folder = Join-Path $out $name
    $player = Join-Path $folder 'main\players\Queue'
    [void][IO.Directory]::CreateDirectory($player)
    [IO.File]::WriteAllText("$folder\main\players\active.txt",'Queue')
    $full = [int]($Mode -eq 'full')
    $settings = @('seta name "Queue"','seta com_introPlayed "1"','seta r_mode "1920x1080"',
                  ('seta r_fullscreen "{0}"' -f $full),'seta r_swapInterval "0"','seta r_aaSamples "1"',
                  'seta m_filter "0"','seta sensitivity "3"','seta snd_volume "0"')
    [IO.File]::WriteAllLines("$player\config_mp.cfg",[string[]]$settings)
    $socket = [Net.Sockets.UdpClient]::new([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
    try { $port = $socket.Client.LocalEndPoint.Port } finally { $socket.Close() }
    $line = ('+set fs_homepath "{0}" +set fs_basepath "{1}" ' -f $folder.Replace('\','/'),$data.Replace('\','/')) +
        "+set net_ip 127.0.0.1 +set net_port $port +set net_noipx 1 +set net_lanauthorize 0 " +
        '+set sv_master1 "" +set sv_master2 "" +set sv_master3 "" +set sv_master4 "" +set sv_master5 "" ' +
        '+set cl_punkbuster 0 +set sv_punkbuster 0 +set cl_allowDownload 0 +set sv_allowDownload 0 ' +
        '+set developer 1 +set com_introPlayed 1 +set snd_volume 0 +set r_mode 1920x1080 +set r_aaSamples 1 ' +
        "+set r_fullscreen $full +set r_borderless 0 +set r_swapInterval 0 +set m_filter 0 +set com_maxfps $Cap " +
        '+set sv_pure 0 +set g_gametype dm +set sv_maxclients 1 +devmap mp_toujane'
    $info = [Diagnostics.ProcessStartInfo]::new($exe,$line)
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.WorkingDirectory = $folder
    $info.RedirectStandardOutput = $info.RedirectStandardError = $true
    $vars = $info.EnvironmentVariables
    foreach ($v in 'HOME','CFFIXED_USER_HOME','TEMP','TMP','COD2_UNBOUND_TEST_HOME') { $vars[$v] = $folder }
    foreach ($v in 'COD2_CRASH_URL','COD2_USAGE_URL','COD2_REPORT_URL','COD2X_TEST_SERVICE_URL') { $vars[$v] = 'http://127.0.0.1:9' }
    $vars['COD2X_TEST_UPDATER_ADDRESS'] = '127.0.0.1:9'
    $vars['COD2X_TEST_UPDATER_URL'] = 'http://127.0.0.1:9/api/updater/check'
    $vars['COD2_UNBOUND_TEST_KEY_SLOT'] = 'frame-queue'
    $vars['COD2_UNBOUND_TEST_MASTER_PORT'] = '9'
    $vars['SDL_AUDIODRIVER'] = 'dummy'
    foreach ($v in 'COD2_QUEUE_LOCAL','COD2_PROFILE_CHOSEN','COD2_SETUP_NONINTERACTIVE','COD2_CRASH_NOPOPUP','COD2X_TEST_ISOLATE_REGISTRY') { $vars[$v] = '1' }
    foreach ($v in 'COD2_D3D9ON12','COD2_FRAME_TRACE_FILE','COD2_UNBOUND_CAMPAIGN','COD2_UNBOUND_TEST_GRAPHICS_FAILURE') { $vars.Remove($v) }
    $process = [Diagnostics.Process]::Start($info)
    try {
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        if (!$process.WaitForExit(85000)) { throw "$name took too long" }
        $text = $stdout.Result + [Environment]::NewLine + $stderr.Result
        $events = @('Game data (command line)', 'Could not open a writable game folder', 'Invalid path option',
                    'must contain readable', 'Going from CS_PRIMED to CS_ACTIVE', 'Direct3DCreate9On12 returned',
                    'Direct3D 9 on 12 unavailable', 'Device lost', 'Error during initialization')
        $seen = @($events | Where-Object { $text.Contains($_) })
        [IO.File]::WriteAllLines("$folder\status.txt",[string[]](@("Exit $($process.ExitCode)") + $seen))
        if ($process.ExitCode -ne 0) { throw "$name client exit $($process.ExitCode)" }
        $header = Get-Content -LiteralPath "$folder\queue.csv" -TotalCount 1
        if (!$header.StartsWith('OK,') -or $seen -contains 'Direct3DCreate9On12 returned') { throw "$name invalid measurement ($header)" }
        $rows = @(Get-Content -LiteralPath "$folder\queue.csv" | Select-Object -Skip 1)
        if ($rows.Count -eq 0 -or @($rows -notmatch ',1920,1080,1$').Count) { throw "$name lost focus or changed size" }
        Write-Output "$name $header"
    } finally {
        if (!$process.HasExited) {
            [void]$process.CloseMainWindow()
            if (!$process.WaitForExit(2500)) { $process.Kill(); [void]$process.WaitForExit(1500) }
        }
        $process.Dispose()
    }
}
Write-Output $out
Run-Queue window 250
Run-Queue full 40
Run-Queue full 250
Run-Queue window 40
