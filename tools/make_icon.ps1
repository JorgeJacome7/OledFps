# Genera res\oledfps.ico (y una vista previa) sin dependencias: System.Drawing de Windows.
# Idea: la cascada de pixeles del protector. Gotas que caen sobre un fondo negro puro; la cola se apaga
# hasta desaparecer, como un pixel OLED apagado. Rejilla de 8x8 celdas para que a 16 px quede nitido.
param([string]$OutDir = "$PSScriptRoot\..\res", [string]$Preview = "")
Add-Type -AssemblyName System.Drawing

function Hsv([double]$h, [double]$s, [double]$v) {
    $c = $v * $s; $x = $c * (1 - [math]::Abs((($h / 60) % 2) - 1)); $m = $v - $c
    switch ([int][math]::Floor($h / 60) % 6) {
        0 { $r=$c;$g=$x;$b=0 } 1 { $r=$x;$g=$c;$b=0 } 2 { $r=0;$g=$c;$b=$x }
        3 { $r=0;$g=$x;$b=$c } 4 { $r=$x;$g=0;$b=$c } default { $r=$c;$g=0;$b=$x } }
    [System.Drawing.Color]::FromArgb(255, [int](($r+$m)*255), [int](($g+$m)*255), [int](($b+$m)*255))
}

# columna (0..7), fila de la cabeza (0..7), largo de la cola, tono
$drops = @(
    @{ col = 1; head = 5; len = 4; hue = 172 },
    @{ col = 4; head = 7; len = 6; hue = 38  },
    @{ col = 6; head = 3; len = 3; hue = 140 }
)

function Render-Master([int]$S) {
    $bmp = New-Object System.Drawing.Bitmap $S, $S, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'; $g.Clear([System.Drawing.Color]::Transparent)
    # baldosa negra pura con borde fino para separarla de barras oscuras
    $r = $S * 0.22; $d = $r * 2
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $rc = New-Object System.Drawing.RectangleF 0.5, 0.5, ($S - 1), ($S - 1)
    $path.AddArc($rc.X, $rc.Y, $d, $d, 180, 90); $path.AddArc($rc.Right - $d, $rc.Y, $d, $d, 270, 90)
    $path.AddArc($rc.Right - $d, $rc.Bottom - $d, $d, $d, 0, 90); $path.AddArc($rc.X, $rc.Bottom - $d, $d, $d, 90, 90); $path.CloseFigure()
    $g.FillPath([System.Drawing.Brushes]::Black, $path)
    $pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(255, 58, 58, 66)), ([float]($S / 64))
    $g.DrawPath($pen, $path)
    # gotas
    $g.SetClip($path); $g.SmoothingMode = 'None'
    $cell = $S / 8.0
    foreach ($dr in $drops) {
        for ($i = 0; $i -lt $dr.len; $i++) {
            $row = $dr.head - $i
            if ($row -lt 0 -or $row -gt 7) { continue }
            $f = 1.0 - $i / $dr.len
            $v = if ($i -eq 0) { 1.0 } else { 0.20 + 0.62 * [math]::Pow($f, 1.3) }
            $sat = if ($i -eq 0) { 0.18 } else { 0.85 }        # la cabeza es casi blanca; la cola, color
            $col = Hsv ($dr.hue + $i * 6) $sat $v
            $br = New-Object System.Drawing.SolidBrush $col
            $x0 = [math]::Round($dr.col * $cell); $x1 = [math]::Round(($dr.col + 1) * $cell)
            $y0 = [math]::Round($row * $cell);    $y1 = [math]::Round(($row + 1) * $cell)
            $g.FillRectangle($br, $x0, $y0, $x1 - $x0, $y1 - $y0)
            $br.Dispose()
        }
    }
    $g.Dispose(); $bmp
}

function Resize([System.Drawing.Bitmap]$src, [int]$n) {
    $dst = New-Object System.Drawing.Bitmap $n, $n, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($dst)
    $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'; $g.Clear([System.Drawing.Color]::Transparent)
    $g.DrawImage($src, 0, 0, $n, $n); $g.Dispose(); $dst
}

New-Item -ItemType Directory -Force $OutDir | Out-Null
$master = Render-Master 512
$sizes = 16, 20, 24, 32, 48, 64, 256
$pngs = @()
foreach ($n in $sizes) {
    $b = Resize $master $n
    $ms = New-Object System.IO.MemoryStream
    $b.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $pngs += ,@{ n = $n; data = $ms.ToArray() }
    $b.Dispose()
}
# armar el .ico con fotogramas PNG
$ms = New-Object System.IO.MemoryStream; $w = New-Object System.IO.BinaryWriter $ms
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$pngs.Count)
$off = 6 + 16 * $pngs.Count
foreach ($p in $pngs) {
    $dim = if ($p.n -ge 256) { 0 } else { $p.n }
    $w.Write([byte]$dim); $w.Write([byte]$dim); $w.Write([byte]0); $w.Write([byte]0)
    $w.Write([uint16]1); $w.Write([uint16]32); $w.Write([uint32]$p.data.Length); $w.Write([uint32]$off)
    $off += $p.data.Length
}
foreach ($p in $pngs) { $w.Write($p.data) }
[System.IO.File]::WriteAllBytes((Join-Path $OutDir 'oledfps.ico'), $ms.ToArray())
$master.Save((Join-Path $OutDir 'oledfps-512.png'), [System.Drawing.Imaging.ImageFormat]::Png)

if ($Preview) {
    # vista previa: grande + tamano real en barra clara y oscura + ampliado
    $W = 760; $H = 330
    $pv = New-Object System.Drawing.Bitmap $W, $H
    $g = [System.Drawing.Graphics]::FromImage($pv); $g.Clear([System.Drawing.Color]::FromArgb(243, 243, 243))
    $g.InterpolationMode = 'HighQualityBicubic'
    $g.DrawImage((Resize $master 256), 24, 24, 256, 256)
    foreach ($bg in @(@(300, 24, 243, 243, 243), @(300, 90, 32, 32, 32))) {
        $g.FillRectangle((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, $bg[2], $bg[3], $bg[4]))), $bg[0], $bg[1], 430, 56)
        if ($bg[2] -gt 100) { $g.DrawRectangle(([System.Drawing.Pens]::LightGray), $bg[0], $bg[1], 430, 56) }
        $x = $bg[0] + 20
        foreach ($n in 16, 20, 24, 32) { $g.DrawImageUnscaled((Resize $master $n), $x, $bg[1] + 12); $x += $n + 18 }
    }
    $g.InterpolationMode = 'NearestNeighbor'; $g.PixelOffsetMode = 'Half'
    $g.DrawImage((Resize $master 16), 300, 170, 128, 128)
    $g.DrawImage((Resize $master 24), 450, 170, 128, 128)
    $f = New-Object System.Drawing.Font 'Segoe UI', 9
    $g.DrawString('16 px ampliado', $f, [System.Drawing.Brushes]::Gray, 300, 304)
    $g.DrawString('24 px ampliado', $f, [System.Drawing.Brushes]::Gray, 450, 304)
    $g.DrawString('tamano real: 16, 20, 24, 32 px en barra clara y oscura', $f, [System.Drawing.Brushes]::Gray, 300, 154)
    $g.Dispose(); $pv.Save($Preview, [System.Drawing.Imaging.ImageFormat]::Png)
}
"ok: $((Get-Item (Join-Path $OutDir 'oledfps.ico')).Length) bytes"
