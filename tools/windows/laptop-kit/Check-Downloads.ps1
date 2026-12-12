function Invoke-KitDownload([string]$Edition, [switch]$Zpam) {
    Stop-KitIfNoGame
    Stop-KitIfMissing $KeyMarker 'The sample key check was skipped.'
    Invoke-TestKey 'verify'
    Initialize-KitDesktop
    Add-Type -AssemblyName System.IO.Compression,System.IO.Compression.FileSystem
    $serverHome = New-RunContext 'server'
    $clientHome = New-RunContext 'client'
    $game = if ($Zpam) { 'main' } else { 'kit_download' }
    $name = if ($Zpam) { 'zpam3000.iwd' } else { 'kit_download.iwd' }
    $serverFiles = New-Folder (Join-Path $serverHome.Folder $game)
    $source = Join-Path $serverFiles $name
    $destination = Join-Path (Join-Path $clientHome.Folder $game) $name
    $archive = [IO.Compression.ZipFile]::Open($source, [IO.Compression.ZipArchiveMode]::Create)
    try {
        # The server lists all archives in a mod directory. A main archive must be
        # opened by the map, so the zPAM fixture calls the licensed base map loader.
        $entryName = if ($Zpam) { 'maps/mp/mp_toujane.gsc' } else { 'kit-download.txt' }
        $contents = if ($Zpam) { 'main() { maps\mp\_load::main(); level.kit_download_witness = 1; }' }
            else { 'CoD2 Unbound offline download check.' }
        $entry = $archive.CreateEntry($entryName)
        $script = [IO.StreamWriter]::new($entry.Open(), [Text.Encoding]::ASCII)
        try { $script.WriteLine($contents) }
        finally { $script.Dispose() }
    } finally { $archive.Dispose() }
    if (Test-Path -LiteralPath $destination) { throw 'The client already has the test archive.' }
    $expected = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
    $server = $client = $web = $null
    $window = [IntPtr]::Zero
    $port = 29783
    try {
        $serverArgs = (Get-EngineArgs $serverHome.Folder $GamePath -Port $port) +
            ' +set dedicated 1 +set sv_pure 1 +set sv_allowDownload 1 +set sv_wwwDownload 0 +set g_gametype dm'
        if (!$Zpam) { $serverArgs += " +set fs_game $game" }
        Wait-KitCooling
        $server = Start-KitProcess (Get-Binary $Edition -Server) "$serverArgs +map mp_toujane" $serverHome.Folder -NoWindow
        Wait-KitCondition {
            if ($server.Process.HasExited) { throw 'The download server exited during startup.' }
            (Request-KitServer $port 'getstatus kit-download') -match '\\mapname\\mp_toujane(?:\\|\s)'
        } 60 'the local download server on Toujane' | Out-Null

        New-TestProfile $clientHome.Folder
        $clientArgs = (Get-EngineArgs $clientHome.Folder $GamePath -Port ($port + 1)) +
            ' +set r_rendererPreference dx9 +set r_fullscreen 0 +set r_mode 800x600 +set r_aaSamples 1' +
            ' +set com_introPlayed 1 +set com_maxfps 60 +set cl_allowDownload 1 +set cl_punkbuster 0 +set name "Kit Player"'
        Wait-KitCooling
        $www = 0
        if ($Zpam) {
            $www = 1
            $ready = Join-Path $clientHome.Folder 'download-listener.ready'
            $web = Start-Job -ArgumentList $source,$ready -ScriptBlock {
                param($Archive,$Ready)
                $ErrorActionPreference = 'Stop'
                # The existing CoD2x test-service override targets this loopback port.
                $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback,9)
                $listener.Start()
                try {
                    [IO.File]::WriteAllText($Ready, 'ready')
                    while ($true) {
                        if (!$listener.Pending()) { Start-Sleep -Milliseconds 75; continue }
                        $connection = $listener.AcceptTcpClient()
                        try {
                            $connection.ReceiveTimeout = 4000
                            $connection.SendTimeout = 4000
                            $stream = $connection.GetStream()
                            $reader = [IO.StreamReader]::new($stream, [Text.Encoding]::ASCII)
                            $request = $reader.ReadLine()
                            for ($header = 0; $header -lt 80 -and $reader.ReadLine(); $header++) { }
                            $matching = $request -match '^GET /zpam/main/zpam3000\.iwd HTTP/1\.[01]$'
                            $body = if ($matching) { [IO.File]::ReadAllBytes($Archive) } else { [byte[]]@() }
                            $status = if ($matching) { '200 OK' } else { '404 Not Found' }
                            $reply = [Text.Encoding]::ASCII.GetBytes("HTTP/1.1 $status`r`nContent-Length: $($body.Length)`r`nConnection: close`r`n`r`n")
                            $stream.Write($reply, 0, $reply.Length)
                            if ($matching) {
                                $stream.Write([byte[]]$body, 0, $body.Length)
                                Write-Output '/zpam/main/zpam3000.iwd'
                                break
                            }
                        } finally { $connection.Dispose() }
                    }
                } finally { $listener.Stop() }
            }
            Wait-KitCondition {
                if ($web.State -eq 'Failed') { Receive-Job $web }
                Test-Path -LiteralPath $ready
            } 12 'the CoD2x download fixture' | Out-Null
        }
        $client = Start-KitProcess (Get-Binary $Edition) "$clientArgs +set cl_wwwDownload $www +connect 127.0.0.1:$port" $clientHome.Folder
        $window = Get-KitGameWindow $client.Process
        $consolePaths = @('main',$game) | Select-Object -Unique | ForEach-Object {
            Join-Path $clientHome.Folder "$_\console_mp.log"
        }
        Wait-KitCondition {
            if ($client.Process.HasExited) { throw 'The client exited before entering the match.' }
            if (!(Test-Path -LiteralPath $destination -PathType Leaf)) { return }
            $consoles = @($consolePaths | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf })
            if ($consoles -and (Select-String -LiteralPath $consoles -SimpleMatch 'CL_InitCGame:' -Quiet)) {
                (Request-KitServer $port 'getstatus kit-joined') -match '(?m)^-?\d+ \d+ "Kit Player"'
            }
        } 120 'the archive and the player on the server' | Out-Null
        $received = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash
        if ($received -cne $expected) { throw 'The downloaded archive differs from the server copy.' }
        if ($Zpam -and '/zpam/main/zpam3000.iwd' -cnotin @(Receive-Job $web -Keep)) {
            throw 'The CoD2x match did not fetch the archive from its local web service.'
        }
        @(
            "Archive: $game/$name"
            "Server SHA-256: $expected"
            "Client SHA-256: $received"
            'The client loaded Toujane and the dedicated server listed the player.'
        ) | Set-Content -LiteralPath (Join-Path $Results 'download.txt') -Encoding Ascii
    } finally {
        if ($client) {
            Stop-KitOwnedGame $client.Process $window
            Complete-KitProcess $client $clientHome.Evidence 8 | Out-Null
        }
        if ($server) { Complete-KitProcess $server $serverHome.Evidence 5 | Out-Null }
        if ($web) {
            Stop-Job $web
            Receive-Job $web -ErrorAction Continue | Set-Content -LiteralPath (Join-Path $Results 'download-web.txt')
            Remove-Job $web
        }
        Save-GameEvidence $clientHome.Folder $clientHome.Evidence
        Save-GameEvidence $serverHome.Folder $serverHome.Evidence
    }
}
