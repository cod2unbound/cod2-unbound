# A live loopback server with a custom mod: menus, sound aliases and language text.
#
# The mod is written on a computer with Python by tests/hardening/custom_mod_server.py
# (its build_mod generator, from the licensed game data on that computer). The driver
# stages one folder per variant, each with mod214.iwd and plan.json, and names the
# parent folder in COD2_KIT_CUSTOM_MOD. Without it these steps are skipped.
# Each run starts a dedicated server with the mod and a client without it, both on
# 127.0.0.1; the client downloads the mod over the game's own connection, opens each
# of the mod's menus and takes an engine picture of it, the server sends its requests,
# and both consoles, the archive digests and both exits are kept.
$CustomModVariants = @('ordinary','under','at','over','far')
$CustomModName = 'mod214'
$CustomModSoundMenu = 'whizbys/whizby07.wav'
$CustomModSoundGame = 'weapons/alt_fire_switch.wav'

function Get-KitCustomModRoot {
    if ($env:COD2_KIT_CUSTOM_MOD) { return $env:COD2_KIT_CUSTOM_MOD }
    Join-Path $Kit 'custom-mod'
}

function Read-KitCustomMod([string]$Name) {
    if ($Name -cnotmatch '\A[a-z0-9-]{1,40}\z') { throw 'Invalid custom mod folder name.' }
    $folder = Join-Path (Get-KitCustomModRoot) $Name
    $archive = Join-Path $folder "$CustomModName.iwd"
    $planFile = Join-Path $folder 'plan.json'
    if (-not (Test-Path -LiteralPath $archive -PathType Leaf) -or -not (Test-Path -LiteralPath $planFile -PathType Leaf)) {
        throw [NotSupportedException]::new('No generated custom mod is staged for this run. tests/hardening/custom_mod_server.py writes it; name its folder in COD2_KIT_CUSTOM_MOD.')
    }
    $plan = [IO.File]::ReadAllText($planFile) | ConvertFrom-Json
    $digest = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($digest -cne [string]$plan.iwd_sha256) { throw 'The staged custom mod differs from its plan.' }
    [pscustomobject]@{ Name=$Name; Archive=$archive; PlanFile=$planFile; Plan=$plan; Sha256=$digest }
}

function Get-KitCustomModCases($Plan) {
    $cases = [ordered]@{}
    if ($Plan.cases) {
        foreach ($property in $Plan.cases.PSObject.Properties) { $cases[$property.Name] = $property.Value }
    }
    $cases
}

function Test-KitUdpPortFree([int]$Port) {
    $probe = [Net.Sockets.UdpClient]::new()
    try {
        $probe.Client.Bind([Net.IPEndPoint]::new([Net.IPAddress]::Loopback, $Port))
        return $true
    } catch [Net.Sockets.SocketException] { return $false }
    finally { $probe.Dispose() }
}

function Get-KitModLogText([string[]]$Paths) {
    $text = [ordered]@{}
    foreach ($path in $Paths) {
        $text[$path] = if (Test-Path -LiteralPath $path -PathType Leaf) { Read-KitText $path } else { '' }
    }
    $text
}

function Get-KitModMark([string[]]$Paths) {
    $mark = @{}
    $text = Get-KitModLogText $Paths
    foreach ($path in $Paths) { $mark[$path] = $text[$path].Length }
    $mark
}

function Test-KitModText([string[]]$Paths, [string]$Pattern, [hashtable]$Mark) {
    $text = Get-KitModLogText $Paths
    foreach ($path in $Paths) {
        $from = if ($Mark -and $Mark.ContainsKey($path)) { [math]::Min($Mark[$path], $text[$path].Length) } else { 0 }
        if ([regex]::IsMatch($text[$path].Substring($from), $Pattern)) { return $true }
    }
    $false
}

function Wait-KitModText([string[]]$Paths, [string]$Pattern, [int]$Seconds, $Process, [hashtable]$Mark) {
    $watch = [Diagnostics.Stopwatch]::StartNew()
    while ($watch.Elapsed.TotalSeconds -lt $Seconds) {
        Wait-KitSecurity
        if (Test-KitModText $Paths $Pattern $Mark) { return $true }
        if ($Process -and $Process.HasExited) { return (Test-KitModText $Paths $Pattern $Mark) }
        Start-Sleep -Milliseconds 250
    }
    $false
}

function Send-KitModConsole([IntPtr]$Window, $Process, [string]$Command) {
    if ($Process.HasExited) { return $false }
    if (-not ('KitModConsole' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class KitModConsole {
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string title);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out uint pid);
    [DllImport("user32.dll")] static extern IntPtr GetDlgItem(IntPtr dialog, int id);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessageTimeout(IntPtr window, uint msg, IntPtr w, string l, uint flags, uint timeout, out IntPtr result);
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr window, uint msg, IntPtr w, IntPtr l);
    // The game's own console input (hidden in a windowed game) takes a command without
    // the game window having the keyboard, so the check never changes the foreground.
    public static void Send(uint pid, string command) {
        IntPtr console = IntPtr.Zero;
        while ((console = FindWindowEx(IntPtr.Zero, console, "CoD2 WinConsole", null)) != IntPtr.Zero) {
            uint owner;
            GetWindowThreadProcessId(console, out owner);
            if (owner != pid) continue;
            IntPtr input = GetDlgItem(console, 101), result;
            if (input == IntPtr.Zero || SendMessageTimeout(input, 0x000C, IntPtr.Zero, command, 2, 3000, out result) == IntPtr.Zero ||
                result == IntPtr.Zero || !PostMessage(input, 0x0102, new IntPtr(13), new IntPtr(1)))
                throw new InvalidOperationException("The game did not accept a console command.");
            return;
        }
        throw new InvalidOperationException("The game's console input was not found.");
    }
}
'@
    }
    # A console that is still printing a long list answers late: retry for up to a minute.
    $watch = [Diagnostics.Stopwatch]::StartNew()
    while ($true) {
        try { [KitModConsole]::Send([uint32]$Process.Id, $Command); break }
        catch {
            if ($Process.HasExited -or $watch.Elapsed.TotalSeconds -gt 60) { throw }
            Start-Sleep -Seconds 1
        }
    }
    # The console takes one submission per frame or so; a quick second one can replace it.
    Start-Sleep -Milliseconds 400
    $true
}

function Find-KitModFile([string]$HomePath, [string]$Relative) {
    foreach ($game in $CustomModName, 'main') {
        $path = Join-Path (Join-Path $HomePath $game) $Relative
        if (Test-Path -LiteralPath $path -PathType Leaf) { return $path }
    }
}

function Wait-KitModFile([string]$HomePath, [string]$Relative, $Process, [int]$Seconds, [long]$MinimumBytes = 19) {
    $watch = [Diagnostics.Stopwatch]::StartNew()
    while ($watch.Elapsed.TotalSeconds -lt $Seconds) {
        $path = Find-KitModFile $HomePath $Relative
        if ($path) {
            $size = (Get-Item -LiteralPath $path).Length
            if ($size -ge $MinimumBytes) {
                Start-Sleep -Milliseconds 500
                if ((Get-Item -LiteralPath $path).Length -eq $size) { return $path }
            }
        }
        if ($Process.HasExited) { return }
        Start-Sleep -Milliseconds 250
    }
}

function Get-KitModRed([string]$Path) {
    if (-not ('KitModPicture' -as [type])) {
        Add-Type -TypeDefinition @'
public static class KitModPicture {
    // Pixels whose red channel exceeds green by more than 40 in an uncompressed engine TGA.
    public static int Red(string path) {
        byte[] raw = System.IO.File.ReadAllBytes(path);
        int step = raw[16] / 8, count = 0;
        for (int i = 18 + raw[0]; i + 2 < raw.Length; i += step)
            if (raw[i + 2] > raw[i + 1] + 40) count++;
        return count;
    }
}
'@
    }
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return 0 }
    [KitModPicture]::Red($Path)
}

function Save-KitModFaults([string]$Exe, [int]$ProcessId, [DateTime]$Since, [string]$Evidence, [string]$Side) {
    # Windows' own fault record (Application Error, event 1000) for this exact program and process only.
    $since = $Since.ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ss.fffZ')
    $path = $Exe.Replace("'", '')
    $query = "*[System[(EventID=1000) and TimeCreated[@SystemTime>='$since']]] and *[EventData[Data='$path']]"
    $records = @()
    try {
        $records = @(Get-WinEvent -LogName Application -FilterXPath $query -ErrorAction Stop | ForEach-Object {
            $data = @($_.Properties | ForEach-Object { [string]$_.Value })
            [ordered]@{ Time=$_.TimeCreated.ToUniversalTime().ToString('o'); Id=$_.Id; Program=$data[0]; Version=$data[1]
                Module=$data[3]; ModuleVersion=$data[4]; ExceptionCode=$data[6]; FaultOffset=$data[7]; ProcessId=$data[8] }
        } | Where-Object { $_.ProcessId -and [Convert]::ToInt32(($_.ProcessId -replace '^0x',''), 16) -eq $ProcessId })
    } catch {
        if ($_.FullyQualifiedErrorId -notlike 'NoMatchingEventsFound*') {
            "Windows did not return the Application log: $($_.Exception.Message)" |
                Set-Content -LiteralPath (Join-Path $Evidence "$Side-fault-record-error.txt") -Encoding UTF8
        }
    }
    ConvertTo-Json -InputObject @($records) -Depth 3 | Set-Content -LiteralPath (Join-Path $Evidence "$Side-fault-record.json") -Encoding UTF8
    $records
}

function Stop-KitModEngine($Run, [scriptblock]$Quit, [string]$Evidence, [string]$Side, [string]$Exe, [DateTime]$Since) {
    $process = $Run.Process
    $id = $process.Id
    $windows = @()
    if (-not $process.HasExited) {
        try { & $Quit } catch { }
        if (-not $process.WaitForExit(20000)) {
            # Our own process only: record any window it still shows (a fault box), then end it.
            if ('KitDesktop' -as [type]) {
                $windows = @([KitDesktop]::VisibleProcessWindows([uint32]$id) | ForEach-Object { [KitDesktop]::WindowFacts($_) })
            }
        }
    }
    $done = Complete-KitProcess $Run $Evidence 5
    $end = [ordered]@{ returncode=$done.ExitCode; signal=$null; timed_out=[bool]$done.TimedOut; quit_requested=$true
        exit_hex=('0x{0:X8}' -f ([int64]$done.ExitCode -band 0xFFFFFFFF)); windows_left=$windows }
    if ($done.ExitCode -ne 0 -or $done.TimedOut) {
        $end.fault_record = @(Save-KitModFaults $Exe $id $Since $Evidence $Side)
    }
    $end
}

function Save-KitModLogs([string]$HomePath, [string]$Evidence, [string]$Side) {
    $saved = @()
    foreach ($game in 'main', $CustomModName) {
        foreach ($name in 'console_mp.log','console_mp_server.log','games_mp.log','qconsole.log','mod214_condump.txt') {
            $path = Join-Path (Join-Path $HomePath $game) $name
            if (Test-Path -LiteralPath $path -PathType Leaf) {
                $target = Join-Path $Evidence "$Side-$game-$name"
                Save-Text $path $target
                $saved += [IO.Path]::GetFileName($target)
            }
        }
    }
    # The engine's own crash report lands in its working folder; CoD2x's text report in its home.
    foreach ($file in @(Get-ChildItem -LiteralPath $HomePath -Recurse -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '(?i)crash.*\.(txt|log|json)$' })) {
        $target = Join-Path $Evidence "$Side-crash-$($file.Name)"
        Save-Text $file.FullName $target
        $saved += [IO.Path]::GetFileName($target)
    }
    $saved
}

function Get-KitModObservation([string]$Text) {
    $lists = $Text -split [regex]::Escape('currently loaded in-game sounds:')
    $seen = [ordered]@{}
    $seen.menu_sound_loaded = $Text.Contains($CustomModSoundMenu)
    $seen.game_sound_loaded = ($lists.Count -gt 1) -and $lists[-1].Contains($CustomModSoundGame)
    $seen.greeting = -not [regex]::IsMatch($Text, 'Could not translate[^\n]*GREETING')
    $seen.menus_loaded = @([regex]::Matches($Text, "Loading '(ui_mp/scriptmenus/[^']*mod214[^']*)'") | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
    $seen.not_found = @([regex]::Matches($Text, 'file (\S*mod214\S*) not found') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
    $seen.duplicate_alias = @([regex]::Matches($Text, "sound alias file (\S+): duplicate alias '(mod214[^']*)'") | ForEach-Object { ,@($_.Groups[1].Value, $_.Groups[2].Value) })
    $seen.menu_errors = @([regex]::Matches($Text, '(?:Error|Warning|Menu load error): file (?:ui_mp/scriptmenus/)?(?:\S*mod214\S*)[^\n]*|Menu load error: \S*mod214[^\n]*') | ForEach-Object { $_.Value.TrimEnd("`r") } | Sort-Object -Unique)
    $seen.translation_warnings = @([regex]::Matches($Text, 'Could not translate[^\n]*MOD214[^\n]*') | ForEach-Object { $_.Value.TrimEnd("`r") } | Sort-Object -Unique)
    $seen.too_long = [regex]::Matches($Text, 'too long when translated').Count
    $seen.after_long_line = -not [regex]::IsMatch($Text, 'Could not translate[^\n]*E_AFTER')
    $seen.download = [regex]::IsMatch($Text, 'mod214\.iwd')
    $seen
}

function Test-KitModExpectations($Record, $Plan, $Seen, [string]$Pictures) {
    # The same expectations as custom_mod_server.py check: what the intended-differences rows say.
    $failures = @()
    if ($Record.client_end.returncode -ne 0) { $failures += "client ended $($Record.client_end.exit_hex)" }
    if ($Record.server_end.returncode -ne 0) { $failures += "server ended $($Record.server_end.exit_hex)" }
    $missed = @($Record.steps | Where-Object { -not $_.ok } | ForEach-Object { $_.step })
    if ($missed.Count) { $failures += 'a step did not complete: ' + ($missed -join ', ') }
    if ($Record.client_iwd_sha256 -cne $Record.server_iwd_sha256 -or $Record.server_iwd_sha256 -cne [string]$Plan.iwd_sha256) {
        $failures += 'the downloaded mod differs from the server copy'
    }
    if (-not $Seen.greeting) { $failures += 'the localized greeting with its server argument was not translated' }
    $errors = @($Seen.menu_errors | Where-Object { $_ -notmatch 'mod214_e_include\.menu, line \d+: file ui_mp/mod214/i+(\.i?n?c?)? not found' })
    if ($errors.Count) { $failures += 'menu errors: ' + ($errors -join ' | ') }
    if ($Seen.translation_warnings.Count) { $failures += 'untranslated mod references: ' + ($Seen.translation_warnings -join ' | ') }
    if (-not $Seen.game_sound_loaded) { $failures += 'the mod sound alias did not load its sound' }
    if (-not $Record.pictures.Contains('mod214_main')) { $failures += 'no picture of the custom menu' }
    $cases = Get-KitCustomModCases $Plan
    foreach ($case in $cases.Keys) {
        $info = $cases[$case]
        $n = if ($null -ne $info.length) { [int]$info.length } else { 0 }
        switch ($case) {
            'alias' {
                $names = @($Seen.duplicate_alias | Where-Object { $_[1] -eq 'mod214_e_dup' } | ForEach-Object { $_[0] })
                if (-not $names.Count) { $failures += 'alias: no duplicate-alias message for the long alias file' }
                $want = [math]::Min($n, 63)
                if (@($names | Where-Object { $_.Length -ne $want }).Count) {
                    $failures += "alias: the file name in the message is $(($names | ForEach-Object Length) -join ',') characters, expected $want"
                }
            }
            'include' {
                if ($n -ge 64 -and (@($Seen.not_found) -join '|') -cne ([string]$info.name).Substring(0, 63)) {
                    $failures += "include: expected the cut name refused as not found, saw $(@($Seen.not_found) -join ', ')"
                }
            }
            'strline' {
                if (-not ($Seen.after_long_line -and $Record.pictures.Contains('mod214_e_strline'))) {
                    $failures += 'strline: the reference after the long line was not read'
                }
            }
            'locmsg' {
                if (($Seen.too_long -gt 0) -ne ($n -ge 1024)) {
                    $failures += "locmsg: a translation of $n characters gave $($Seen.too_long) 'too long when translated' lines"
                }
            }
            'gametype' {
                if ((Get-KitModRed (Join-Path $Pictures 'mod214_e_gametype.tga')) -le 10000) {
                    $failures += 'gametype: the menu named with a directive was not opened by its literal name'
                }
            }
            default {
                $menuName = if ($case -eq 'menuname') { 'mod214_e_name' } else { "mod214_e_$case" }
                if (-not $Record.pictures.Contains($menuName)) { $failures += "${case}: no picture of its menu" }
            }
        }
    }
    $failures
}

function Invoke-KitCustomMod {
    param([string]$Edition, [string]$Mod, [string]$EngineRoot = (Join-Path $Kit 'portable'), [switch]$RecordOnly, [switch]$Http)
    Stop-KitIfNoGame
    Stop-KitIfMissing $KeyMarker 'The sample key check was skipped.'
    $staged = Read-KitCustomMod $Mod
    Invoke-TestKey 'verify'
    Initialize-KitDesktop
    $plan = $staged.Plan
    $serverExe = Get-Binary $Edition -Server -Root $EngineRoot
    $clientExe = Get-Binary $Edition -Root $EngineRoot
    $serverHome = New-RunContext 'server'
    $clientHome = New-RunContext 'client'
    $pictures = New-Folder (Join-Path $Results 'pictures')
    $serverMod = New-Folder (Join-Path $serverHome.Folder $CustomModName)
    $serverArchive = Join-Path $serverMod "$CustomModName.iwd"
    $clientArchive = Join-Path (Join-Path $clientHome.Folder $CustomModName) "$CustomModName.iwd"
    Copy-Item -LiteralPath $staged.Archive -Destination $serverArchive
    Copy-Item -LiteralPath $staged.PlanFile -Destination (Join-Path $Results 'plan.json')
    $port = 29814
    if (-not (Test-KitUdpPortFree $port) -or -not (Test-KitUdpPortFree ($port + 7))) { throw 'The loopback ports for the custom mod check are in use.' }
    $password = 'kit' + [guid]::NewGuid().ToString('N').Substring(0, 16)
    $httpPort = 29880
    $www = if ($Http) { 1 } else { 0 }
    $record = [ordered]@{ variant=[string]$plan.variant; mod=$Mod; cases=@((Get-KitCustomModCases $plan).Keys); label="$Edition $Mod"
        edition=$Edition; engine_root=(Split-Path $EngineRoot -Leaf)
        server_sha256=(Get-FileHash -LiteralPath $serverExe -Algorithm SHA256).Hash.ToLowerInvariant()
        client_sha256=(Get-FileHash -LiteralPath $clientExe -Algorithm SHA256).Hash.ToLowerInvariant()
        port=$port; client_port=($port + 7); route=$(if ($Http) { 'http' } else { 'game' }); steps=@(); pictures=[ordered]@{} }
    $steps = [Collections.ArrayList]::new()
    function Add-ModStep([string]$Name, $Ok, [string]$Detail = '') {
        [void]$steps.Add([ordered]@{ step=$Name; ok=[bool]$Ok; detail=$Detail })
        [bool]$Ok
    }
    $engineSettings = @{ COD2_CRASH_NOPOPUP='1'; COD2_CRASH_URL='http://127.0.0.1:9'; COD2_USAGE_URL='http://127.0.0.1:9' }
    $serverLogs = @((Join-Path $serverMod 'games_mp.log'))
    $clientLogs = @((Join-Path $clientHome.Folder 'main\console_mp.log'), (Join-Path $clientHome.Folder "$CustomModName\console_mp.log"))
    $server = $client = $web = $null
    $webLog = Join-Path $clientHome.Folder 'web-requests.txt'
    $window = [IntPtr]::Zero
    $serverStart = $clientStart = [DateTime]::Now
    try {
        # One pass; a step that cannot go on leaves the loop and the record is still judged.
        :run while ($true) {
        $serverArgs = (Get-EngineArgs $serverHome.Folder $GamePath -Port $port) +
            " +set fs_game $CustomModName +set dedicated 1 +set sv_pure 1 +set sv_allowDownload 1 +set sv_wwwDownload $www" +
            " +set sv_maxclients 4 +set g_logSync 1 +set g_gametype dm +set rcon_password $password +map mp_toujane"
        if ($Http) { $serverArgs += " +set sv_wwwBaseURL `"http://127.0.0.1:$httpPort`"" }
        Wait-KitCooling
        $serverStart = [DateTime]::Now
        $server = Start-KitProcess $serverExe $serverArgs $serverHome.Folder $engineSettings -NoWindow
        $rcon = { param([string]$Command) Request-KitServer $port "rcon $password $Command" 1500 | Out-Null }
        $request = {
            param([string]$Name)
            $mark = Get-KitModMark $serverLogs
            & $rcon "set mod214_request $Name"
            Wait-KitModText $serverLogs "MOD214_DONE $([regex]::Escape($Name)) 1" 20 $server.Process $mark
        }
        if (-not (Add-ModStep 'server ready' (Wait-KitModText $serverLogs 'MOD214_READY' 90 $server.Process))) { break run }

        if ($Http) {
            # A file server on this PC only; it answers the one archive path and records every request line.
            $ready = Join-Path $clientHome.Folder 'web.ready'
            $web = Start-Job -ArgumentList $staged.Archive,$ready,$webLog,$httpPort -ScriptBlock {
                param($Archive, $Ready, $Log, $Port)
                $ErrorActionPreference = 'Stop'
                $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, $Port)
                $listener.Start()
                try {
                    [IO.File]::WriteAllText($Ready, 'ready')
                    $deadline = [DateTime]::UtcNow.AddMinutes(6)
                    while ([DateTime]::UtcNow -lt $deadline) {
                        if (!$listener.Pending()) { Start-Sleep -Milliseconds 75; continue }
                        $connection = $listener.AcceptTcpClient()
                        try {
                            $connection.ReceiveTimeout = 4000
                            $connection.SendTimeout = 8000
                            $stream = $connection.GetStream()
                            $reader = [IO.StreamReader]::new($stream, [Text.Encoding]::ASCII)
                            $request = [string]$reader.ReadLine()
                            for ($header = 0; $header -lt 80 -and $reader.ReadLine(); $header++) { }
                            [IO.File]::AppendAllText($Log, $request + [Environment]::NewLine)
                            $matching = $request -match '^GET /mod214/mod214\.iwd HTTP/1\.[01]$'
                            $body = if ($matching) { [IO.File]::ReadAllBytes($Archive) } else { [byte[]]@() }
                            $status = if ($matching) { '200 OK' } else { '404 Not Found' }
                            $reply = [Text.Encoding]::ASCII.GetBytes("HTTP/1.1 $status`r`nContent-Length: $($body.Length)`r`nContent-Type: application/octet-stream`r`nConnection: close`r`n`r`n")
                            $stream.Write($reply, 0, $reply.Length)
                            if ($matching) { $stream.Write([byte[]]$body, 0, $body.Length) }
                        } finally { $connection.Dispose() }
                    }
                } finally { $listener.Stop() }
            }
            Wait-KitCondition {
                if ($web.State -eq 'Failed') { Receive-Job $web }
                Test-Path -LiteralPath $ready
            } 12 'the local file server for the mod' | Out-Null
        }
        New-TestProfile $clientHome.Folder
        $clientArgs = (Get-EngineArgs $clientHome.Folder $GamePath -Port ($port + 7)) +
            ' +set r_rendererPreference dx9 +set r_fullscreen 0 +set r_mode 640x480 +set r_aaSamples 1 +set com_introPlayed 1' +
            " +set com_maxfps 60 +set snd_volume 0 +set cl_allowDownload 1 +set cl_wwwDownload $www +set cl_punkbuster 0" +
            " +set loc_warnings 1 +set name mod214client +connect 127.0.0.1:$port"
        $clientStart = [DateTime]::Now
        $client = Start-KitProcess $clientExe $clientArgs $clientHome.Folder $engineSettings
        $window = Get-KitGameWindow $client.Process
        if (-not (Add-ModStep 'client menu' (Wait-KitModText $clientLogs '--- Common Initialization Complete ---' 180 $client.Process))) { break run }
        [void](Add-ModStep 'client connect sent' $true "127.0.0.1:PORT")
        if (-not (Add-ModStep 'client active' (Wait-KitModText $clientLogs 'CL_InitCGame:' 240 $client.Process))) { break run }
        if ($Http) {
            $fetched = (Test-Path -LiteralPath $webLog) -and (Select-String -LiteralPath $webLog -Pattern '^GET /mod214/mod214\.iwd HTTP/1\.[01]$' -Quiet)
            [void](Add-ModStep 'client fetched the mod over HTTP' $fetched)
        }
        Start-Sleep -Seconds 3
        [void](Add-ModStep 'server set the menu dvars' (& $request 'cvars'))
        Start-Sleep -Seconds 1
        foreach ($name in @($plan.open)) {
            if (-not (Send-KitModConsole $window $client.Process "openmenu $name")) {
                [void](Add-ModStep "open $name" $false 'client exited')
                break
            }
            Start-Sleep -Milliseconds 2500
            if ($client.Process.HasExited) {
                [void](Add-ModStep "open $name" $false 'client exited')
                break
            }
            $relative = "screenshots\$name.tga"
            $old = Find-KitModFile $clientHome.Folder $relative
            if ($old) { Remove-Item -LiteralPath $old }
            [void](Send-KitModConsole $window $client.Process "screenshot $name")
            $shot = Wait-KitModFile $clientHome.Folder $relative $client.Process 20
            [void](Add-ModStep "open $name" ([bool]$shot))
            if ($shot) {
                Copy-Item -LiteralPath $shot -Destination (Join-Path $pictures "$name.tga")
                $record.pictures[$name] = [ordered]@{ file="pictures/$name.tga"; bytes=(Get-Item -LiteralPath $shot).Length }
            }
            [void](Send-KitModConsole $window $client.Process "closemenu $name; closemenu mod214_gt_dm; closemenu mod214_gt_%d")
            Start-Sleep -Milliseconds 500
        }
        if ($client.Process.HasExited) { break run }
        # The stock game-type briefing the server opened would hide game messages.
        [void](Send-KitModConsole $window $client.Process 'closemenu serverinfo_dm; closemenu team_britishgerman; closemenu team_americangerman; closemenu team_russiangerman')
        Start-Sleep -Seconds 1
        $requests = @('greet','sound') + @((Get-KitCustomModCases $plan).Values | Where-Object { $_.request } | ForEach-Object { [string]$_.request })
        foreach ($name in $requests) {
            [void](Add-ModStep "server request $name" (& $request $name))
            Start-Sleep -Milliseconds 1500
            if ($client.Process.HasExited) {
                [void](Add-ModStep "client after $name" $false 'client exited')
                break run
            }
        }
        $mark = Get-KitModMark $clientLogs
        [void](Send-KitModConsole $window $client.Process 'snd_list')
        # The Windows console window prints the whole sound list line by line: give it time.
        [void](Add-ModStep 'client sound list' (Wait-KitModText $clientLogs 'total usage' 240 $client.Process $mark))
        $mark = Get-KitModMark $clientLogs
        [void](Send-KitModConsole $window $client.Process 'fs_referencedList')
        [void](Add-ModStep 'client file list' (Wait-KitModText $clientLogs 'Referenced IWD Names' 60 $client.Process $mark))
        [void](Send-KitModConsole $window $client.Process 'condump mod214_condump.txt')
        [void](Add-ModStep 'client console dump' ([bool](Wait-KitModFile $clientHome.Folder 'mod214_condump.txt' $client.Process 20)))
        [void](Send-KitModConsole $window $client.Process 'disconnect')
        [void](Add-ModStep 'client disconnect' $true)
        Start-Sleep -Seconds 2
        break run
        }
    } catch {
        # An engine that stops mid-step is a result here: keep it with the record.
        $record.error = Protect-KitText $_.Exception.Message
        [void](Add-ModStep 'run' $false $record.error)
    } finally {
        $record.steps = @($steps)
        if ($client) {
            $quit = { if (Send-KitModConsole $window $client.Process 'quit') { } else { [void]$client.Process.CloseMainWindow() } }
            $record.client_end = Stop-KitModEngine $client $quit (New-Folder (Join-Path $Results 'client-exit')) 'client' $clientExe $clientStart
        }
        if ($web) {
            Stop-Job $web
            Receive-Job $web -ErrorAction Continue | Out-Null
            Remove-Job $web -Force
        }
        if (Test-Path -LiteralPath $webLog) {
            $record.web_requests = @([IO.File]::ReadAllLines($webLog) | ForEach-Object { [string]$_ })
        }
        if ($server) {
            $quit = { Request-KitServer $port "rcon $password quit" 1500 | Out-Null }
            $record.server_end = Stop-KitModEngine $server $quit (New-Folder (Join-Path $Results 'server-exit')) 'server' $serverExe $serverStart
        }
        foreach ($pair in @(@($serverArchive, 'server_iwd_sha256'), @($clientArchive, 'client_iwd_sha256'))) {
            $record[$pair[1]] = if (Test-Path -LiteralPath $pair[0] -PathType Leaf) {
                (Get-FileHash -LiteralPath $pair[0] -Algorithm SHA256).Hash.ToLowerInvariant()
            }
        }
        $record.server_logs = @(Save-KitModLogs $serverHome.Folder $Results 'server')
        $record.client_logs = @(Save-KitModLogs $clientHome.Folder $Results 'client')
        $text = (@($clientLogs) + @((Find-KitModFile $clientHome.Folder 'mod214_condump.txt')) | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) } |
            ForEach-Object { Read-KitText $_ }) -join "`n"
        $record.observed = Get-KitModObservation $text
        $record.sounds = @(($text -split '\r?\n') | Where-Object { $_ -match [regex]::Escape($CustomModSoundMenu) -or $_ -match [regex]::Escape($CustomModSoundGame) } | Select-Object -Unique)
        $record | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $Results 'custom-mod.json') -Encoding UTF8
    }
    $failures = @(Test-KitModExpectations $record $plan $record.observed $pictures)
    $failures | Set-Content -LiteralPath (Join-Path $Results 'custom-mod-check.txt') -Encoding UTF8
    if ($failures.Count -and -not $RecordOnly) { throw ('The custom mod check failed: ' + ($failures -join '; ')) }
}
