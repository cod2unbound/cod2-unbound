#Requires -Version 5.1
param([string]$Ready, [string]$EnvelopeFields)
$ErrorActionPreference = 'Stop'
$listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
$listener.Start()
[IO.File]::WriteAllText($Ready, [string]$listener.LocalEndpoint.Port)
$deadline = [DateTime]::UtcNow.AddMinutes(4)
try {
    while ([DateTime]::UtcNow -lt $deadline) {
        if (-not $listener.Pending()) { Start-Sleep -Milliseconds 125; continue }
        $client = $listener.AcceptTcpClient()
        try {
            $client.ReceiveTimeout = 5000
            $client.SendTimeout = 5000
            $stream = $client.GetStream()
            $reader = [IO.StreamReader]::new($stream, [Text.Encoding]::ASCII)
            try {
                $method = $reader.ReadLine()
                $length = 0
                for ($n = 0; $n -lt 64; $n++) {
                    $header = $reader.ReadLine()
                    if (-not $header) { break }
                    if ($header -match '^Content-Length: (\d{1,7})$') { $length = [int]$Matches[1] }
                }
                if ($method -match '^(POST|GET) ') {
                    "$($Matches[1]) loopback, declared body size $length bytes"
                    if ($Matches[1] -eq 'POST' -and $EnvelopeFields -and $length -gt 0 -and $length -le 2097152) {
                        # ASCII replacement preserves the byte count. Only record the envelope shape and fixed classifications.
                        $buffer = [char[]]::new($length)
                        if ($reader.ReadBlock($buffer, 0, $length) -ne $length) { throw [IO.IOException]::new('Short report request.') }
                        $lines = (-join $buffer) -split "`n", 5
                        $header = ConvertFrom-Json -InputObject $lines[0]
                        $item = ConvertFrom-Json -InputObject $lines[1]
                        $event = ConvertFrom-Json -InputObject $lines[2]
                        $attachment = ConvertFrom-Json -InputObject $lines[3]
                        [ordered]@{
                            HeaderFields = @($header.PSObject.Properties.Name)
                            EventItemFields = @($item.PSObject.Properties.Name)
                            EventFields = @($event.PSObject.Properties.Name)
                            TagFields = @($event.tags.PSObject.Properties.Name)
                            AttachmentFields = @($attachment.PSObject.Properties.Name)
                            Engine = $(if ($event.tags.engine -cin 'cod2x','original') { $event.tags.engine })
                            Level = $(if ($event.level -ceq 'fatal') { $event.level })
                            AttachmentType = $(if ($attachment.type -ceq 'attachment') { $attachment.type })
                            AttachmentBytes = [int]$attachment.length
                        } | ConvertTo-Json | Set-Content -LiteralPath $EnvelopeFields -Encoding UTF8
                    }
                }
                $response = [Text.Encoding]::ASCII.GetBytes("HTTP/1.1 200 OK`r`nContent-Length: 2`r`nConnection: close`r`n`r`n{}")
                $stream.Write($response, 0, $response.Length)
            } finally { $reader.Dispose() }
        } catch [IO.IOException] { 'The local report connection closed early.' }
        finally { $client.Dispose() }
    }
} finally { $listener.Stop() }
