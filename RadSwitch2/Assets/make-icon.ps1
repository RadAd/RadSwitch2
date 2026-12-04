# Generates RadSwitch2.ico: a blue rounded square showing a window list with the middle row selected.
# Run with Windows PowerShell:  powershell -ExecutionPolicy Bypass -File make-icon.ps1
# Each size is drawn separately; small sizes are snapped to whole pixels so they stay sharp.

param([string]$OutFile = (Join-Path $PSScriptRoot 'RadSwitch2.ico'))

Add-Type -AssemblyName System.Drawing

$sizes = 16, 20, 24, 32, 40, 48, 64, 96, 128, 256

function New-RoundedRect([single]$x, [single]$y, [single]$w, [single]$h, [single]$r) {
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $r = [Math]::Min($r, [Math]::Min($w, $h) / 2)
    if ($r -le 0) { $path.AddRectangle((New-Object System.Drawing.RectangleF $x, $y, $w, $h)); return $path }
    $d = $r * 2
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    return $path
}

$blueTop    = [System.Drawing.Color]::FromArgb(255, 0x5B, 0x7C, 0xFA)
$blueBottom = [System.Drawing.Color]::FromArgb(255, 0x2E, 0x45, 0xD3)
$blueInk    = [System.Drawing.Color]::FromArgb(255, 0x34, 0x4D, 0xDB)
$white      = [System.Drawing.Color]::White
$whiteSoft  = [System.Drawing.Color]::FromArgb(205, 255, 255, 255)

# Hand-placed pixel layouts for the small sizes (x, y, width, height in pixels).
# soft = unselected rows (icon square + title bar), pill = selected row, ink = selected row content.
$pixelLayouts = @{
    16 = @{ radius = 3; pill = @(1, 6, 14, 4)
            soft = @(@(3, 2, 2, 2), @(6, 2, 7, 2), @(3, 12, 2, 2), @(6, 12, 5, 2))
            ink  = @(@(3, 7, 2, 2), @(6, 7, 7, 2)) }
    20 = @{ radius = 4; pill = @(2, 7, 16, 6)
            soft = @(@(4, 3, 2, 2), @(7, 3, 9, 2), @(4, 15, 2, 2), @(7, 15, 6, 2))
            ink  = @(@(4, 9, 2, 2), @(7, 9, 9, 2)) }
    24 = @{ radius = 5; pill = @(2, 9, 20, 6)
            soft = @(@(5, 3, 4, 4), @(11, 4, 9, 2), @(5, 17, 4, 4), @(11, 18, 7, 2))
            ink  = @(@(5, 10, 4, 4), @(11, 11, 9, 2)) }
    32 = @{ radius = 6; pill = @(3, 12, 26, 8)
            soft = @(@(7, 5, 4, 4), @(14, 6, 12, 2), @(7, 23, 4, 4), @(14, 24, 9, 2))
            ink  = @(@(7, 14, 4, 4), @(14, 15, 12, 2)) }
}

function Draw-PixelIcon([int]$size, $layout) {
    $bmp = New-Object System.Drawing.Bitmap $size, $size, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.Clear([System.Drawing.Color]::Transparent)

    # Background: anti-aliased rounded corners look right even at 16 px.
    $g.SmoothingMode = 'AntiAlias'
    $g.PixelOffsetMode = 'Half'
    $bg = New-RoundedRect 0 0 $size $size $layout.radius
    $grad = New-Object System.Drawing.Drawing2D.LinearGradientBrush (New-Object System.Drawing.PointF 0, 0), (New-Object System.Drawing.PointF 0, $size), $blueTop, $blueBottom
    $g.FillPath($grad, $bg)

    # Content: hard pixel edges.
    $g.SmoothingMode = 'None'
    $fill = { param($brush, $r) $g.FillRectangle($brush, $r[0], $r[1], $r[2], $r[3]) }
    $soft = New-Object System.Drawing.SolidBrush $whiteSoft
    foreach ($r in $layout.soft) { & $fill $soft $r }

    # Selected-row pill with its corner pixels cut off.
    $p = $layout.pill
    $pill = New-Object System.Drawing.SolidBrush $white
    & $fill $pill @(($p[0] + 1), $p[1], ($p[2] - 2), $p[3])
    & $fill $pill @($p[0], ($p[1] + 1), $p[2], ($p[3] - 2))

    $ink = New-Object System.Drawing.SolidBrush $blueInk
    foreach ($r in $layout.ink) { & $fill $ink $r }

    $g.Dispose()
    return $bmp
}

function Draw-Icon([int]$size) {
    if ($pixelLayouts.ContainsKey($size)) { return Draw-PixelIcon $size $pixelLayouts[$size] }

    $bmp = New-Object System.Drawing.Bitmap $size, $size, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $g.PixelOffsetMode = 'HighQuality'
    $g.Clear([System.Drawing.Color]::Transparent)

    $small = $false
    $s = $size / 256.0
    $u = { param($v) [single]($v * $s) }

    # Background tile
    $m = if ($small) { 0 } else { 8 }
    $bg = New-RoundedRect (& $u $m) (& $u $m) (& $u (256 - 2 * $m)) (& $u (256 - 2 * $m)) ([Math]::Max(2, 48 * $s))
    $grad = New-Object System.Drawing.Drawing2D.LinearGradientBrush (New-Object System.Drawing.PointF 0, 0), (New-Object System.Drawing.PointF 0, $size), $blueTop, $blueBottom
    $g.FillPath($grad, $bg)

    # Rows: [centre y, title bar length]; the middle row is the selected one.
    $rows = @(@(70, 104), @(128, 0), @(186, 84))
    $rowH  = 30      # height of the small app-icon square
    $barH  = 14      # height of the title bar
    $left  = 52      # x of the app-icon square
    $barX  = 96      # x of the title bar
    if ($size -le 20) { $rowH = 40; $barH = 24; $left = 40; $barX = 104 }   # chunkier at tiny sizes

    foreach ($i in 0..2) {
        $cy = $rows[$i][0]
        if ($i -eq 1) {
            # Selected row: white pill with blue content
            $pillX = if ($size -le 20) { 24 } else { 34 }
            $pillH = if ($size -le 20) { 72 } else { 64 }
            $pill = New-RoundedRect (& $u $pillX) (& $u ($cy - $pillH / 2)) (& $u (256 - 2 * $pillX)) (& $u $pillH) ([Math]::Max(1, 16 * $s))
            $g.FillPath((New-Object System.Drawing.SolidBrush $white), $pill)
            $ink = New-Object System.Drawing.SolidBrush $blueInk
            $sq = New-RoundedRect (& $u $left) (& $u ($cy - $rowH / 2)) (& $u $rowH) (& $u $rowH) ([Math]::Max(0, 7 * $s))
            $g.FillPath($ink, $sq)
            $bar = New-RoundedRect (& $u $barX) (& $u ($cy - $barH / 2)) (& $u (200 - $barX)) (& $u $barH) ([Math]::Max(0, $barH / 2 * $s))
            $g.FillPath($ink, $bar)
        }
        else {
            $soft = New-Object System.Drawing.SolidBrush $whiteSoft
            $sq = New-RoundedRect (& $u $left) (& $u ($cy - $rowH / 2)) (& $u $rowH) (& $u $rowH) ([Math]::Max(0, 7 * $s))
            $g.FillPath($soft, $sq)
            $bar = New-RoundedRect (& $u $barX) (& $u ($cy - $barH / 2)) (& $u $rows[$i][1]) (& $u $barH) ([Math]::Max(0, $barH / 2 * $s))
            $g.FillPath($soft, $bar)
        }
    }

    $g.Dispose()
    return $bmp
}

# Write an .ico with PNG-compressed entries (supported by Windows Vista and later).
$images = foreach ($size in $sizes) {
    $bmp = Draw-Icon $size
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    , $ms.ToArray()
}

$fs = [System.IO.File]::Create($OutFile)
$w = New-Object System.IO.BinaryWriter $fs
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$sizes.Count)   # ICONDIR
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {                                    # ICONDIRENTRY
    $dim = if ($sizes[$i] -ge 256) { 0 } else { $sizes[$i] }
    $w.Write([byte]$dim); $w.Write([byte]$dim); $w.Write([byte]0); $w.Write([byte]0)
    $w.Write([uint16]1); $w.Write([uint16]32)
    $w.Write([uint32]$images[$i].Length); $w.Write([uint32]$offset)
    $offset += $images[$i].Length
}
foreach ($img in $images) { $w.Write($img) }
$w.Close()

Write-Host "Wrote $OutFile ($($sizes -join ', ') px)"
