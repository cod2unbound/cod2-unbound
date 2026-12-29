# Windows PowerShell 5.1. No game files, display mode change or interactive desktop needed.
$ErrorActionPreference = 'Stop'
$kit = Join-Path $PSScriptRoot '..\..\tools\windows\laptop-kit'
Add-Type -AssemblyName System.Drawing
Add-Type -Path (Join-Path $kit 'Compare-Frames.cs') -ReferencedAssemblies System.Drawing
$work = [IO.Directory]::CreateDirectory((Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString('N'))))
try {
    $shot = Join-Path $work.FullName 'capture.tga'
    $reference = Join-Path $work.FullName 'reference.png'
    $pair = Join-Path $work.FullName 'pair.png'
    $bitmap = [Drawing.Bitmap]::new(640, 480)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    try {
        $graphics.Clear([Drawing.Color]::Black)
        $graphics.FillRectangle([Drawing.Brushes]::White,25,335,120,35)
        $bitmap.Save($reference,[Drawing.Imaging.ImageFormat]::Png)
    } finally { $graphics.Dispose(); $bitmap.Dispose() }
    foreach ($case in @(@(1024,768,40,536,192,56,0), @(640,480,25,335,120,35,32))) {
        $width,$height,$left,$top,$span,$rows,$origin = $case
        $data = [byte[]]::new(18 + 3*$width*$height)
        $data[2] = 2
        [BitConverter]::GetBytes([uint16]$width).CopyTo($data,12)
        [BitConverter]::GetBytes([uint16]$height).CopyTo($data,14)
        $data[16] = 24
        $data[17] = $origin
        $white = [byte[]](@(255) * (3*$span))
        for ($y=$top; $y -lt $top+$rows; $y++) {
            $line = if ($origin) { $y } else { $height-1-$y }
            $white.CopyTo($data,18+3*($line*$width+$left))
        }
        [IO.File]::WriteAllBytes($shot,$data)
        $means = [KitFrames]::MeasureHarbor($shot)
        if ($means[0] -ne 255 -or [math]::Abs($means[1] - 3.486328125) -gt 0.000001) {
            throw "Wrong Harbor region at $width x $height ($means)"
        }
        $metrics = [KitFrames]::Compare($shot,$reference,$pair)
        if ($metrics -notmatch 'maximum=0\b') { throw "Wrong reference alignment: $metrics" }
        $image = [Drawing.Bitmap]::new($pair)
        try {
            if ($image.Width -ne 1280 -or $image.Height -ne 480 -or
                $image.GetPixel(25,335).R -ne 255 -or $image.GetPixel(665,335).R -ne 255) {
                throw 'Expected two aligned pictures at the reference size.'
            }
        } finally { $image.Dispose() }
        if (![KitFrames]::IsComplete($shot)) { throw 'Complete capture rejected.' }
        $file = [IO.File]::OpenWrite($shot)
        try { $file.SetLength($data.Length-1) } finally { $file.Dispose() }
        if ([KitFrames]::IsComplete($shot)) { throw 'Truncated capture accepted.' }
        "PASS $width x $height wall, comparison and incomplete capture"
    }
    # A 32-bit capture with an image ID and one changed color channel.
    $data = [byte[]]::new(18 + 5 + 4*640*480)
    $data[0] = 5
    $data[2] = 2
    [BitConverter]::GetBytes([uint16]640).CopyTo($data,12)
    [BitConverter]::GetBytes([uint16]480).CopyTo($data,14)
    $data[16] = $data[17] = 32
    $white = [byte[]](@(255) * (4*120))
    for ($y=335; $y -lt 370; $y++) { $white.CopyTo($data,23+4*($y*640+25)) }
    $data[25] = 80
    [IO.File]::WriteAllBytes($shot,$data)
    if (![KitFrames]::IsComplete($shot) -or [KitFrames]::Compare($shot,$reference,$pair) -notmatch 'maximum=80\b') {
        throw 'A single changed channel went unnoticed.'
    }
    [BitConverter]::GetBytes([uint16]360).CopyTo($data,14)
    [IO.File]::WriteAllBytes($shot,$data)
    try { [void][KitFrames]::Compare($shot,$reference,$pair); throw 'Stretched a widescreen picture.' }
    catch [NotSupportedException] { }
    try { [void][KitFrames]::MeasureHarbor($shot); throw 'Measured a different Harbor view.' }
    catch [NotSupportedException] { }
    'PASS changed channel, TGA image ID, 32-bit pixels and incompatible view'
} finally { $work.Delete($true) }
