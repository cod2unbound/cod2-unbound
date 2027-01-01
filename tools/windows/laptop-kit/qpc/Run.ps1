# Windows PowerShell 5.1. Run from a local console on a steady power source.
$ErrorActionPreference = 'Stop'
$root = Join-Path ([IO.Path]::GetTempPath()) ('frame-wait-' + [guid]::NewGuid().ToString('N'))
$program = Join-Path $PSScriptRoot 'frame-wait.exe'
$output = Join-Path $PSScriptRoot 'Wait-Result.txt'
if (Test-Path -LiteralPath $output) { throw 'Move the previous Wait-Result.txt out of this folder first.' }
if ((Get-FileHash -LiteralPath $program -Algorithm SHA256).Hash -ne 'PROBE_SHA256') {
    throw 'The frame wait program does not match this check.'
}
$process = [Diagnostics.Process]::new()
$started = $false
try {
    [void][IO.Directory]::CreateDirectory($root)
    $info = $process.StartInfo
    $info.FileName = $program
    $info.WorkingDirectory = $root
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    foreach ($name in 'HOME','USERPROFILE','APPDATA','LOCALAPPDATA','TMP','TEMP') {
        $info.EnvironmentVariables[$name] = $root
    }
    Write-Host 'Checking frame spacing. Leave this window open for about seven minutes.'
    if (!$process.Start()) { throw 'Could not start the frame check.' }
    $started = $true
    $stdout = $process.StandardOutput.ReadToEndAsync()
    $stderr = $process.StandardError.ReadToEndAsync()
    if (!$process.WaitForExit(750000)) { throw 'The frame check took too long.' }
    $process.WaitForExit()
    if ($process.ExitCode -ne 0) { throw "Frame check stopped. $($stderr.Result)" }
    $trace = [IO.File]::ReadAllText((Join-Path $root 'intervals.csv'))
    $summary = $stdout.Result
    if ($summary -notmatch 'QPC_Hz=[1-9][0-9]*' -or
        [regex]::Matches($summary, '(?m)^CAP ').Count -ne 48 -or
        [regex]::Matches($trace, '(?m)^\d+,').Count -ne 48000) { throw 'Incomplete frame check.' }
    $result = "Windows build $([Environment]::OSVersion.Version.Build)`r`n" + $summary + $trace
    $file = [IO.File]::Open($output, [IO.FileMode]::CreateNew)
    try {
        $bytes = [Text.Encoding]::ASCII.GetBytes($result)
        $file.Write($bytes, 0, $bytes.Length)
    } finally { $file.Dispose() }
    Write-Host 'Done. Wait-Result.txt is beside this script.'
} finally {
    if ($started -and !$process.HasExited) {
        $process.Kill()
        $process.WaitForExit()
    }
    $process.Dispose()
    if (Test-Path -LiteralPath $root) { Remove-Item -Recurse -Force -LiteralPath $root }
}
