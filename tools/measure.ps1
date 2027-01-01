# Mide CPU, RAM y GPU de OledFps en tres estados: reposo, contador visible y protector activo.
# Uso:  powershell -ExecutionPolicy Bypass -File tools\measure.ps1 [-Seconds 60]
param([int]$Seconds = 60, [switch]$NoLoad, [string]$Out = "medicion.json", [string]$Exe = "$PSScriptRoot\..\build\OledFps.exe", [string]$Load = "$PSScriptRoot\..\build\present_load.exe")

Add-Type @"
using System; using System.Runtime.InteropServices;
public static class W { [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t); }
"@
$cores = [Environment]::ProcessorCount
$exeFull = (Resolve-Path $Exe).Path
function Cmd($c) { & $exeFull --cmd $c | Out-Null }

function Measure-State([string]$label, [int]$pidApp, [int]$secs, [string]$mustHaveWindow) {
    $p = Get-Process -Id $pidApp
    $cpu0 = $p.TotalProcessorTime.TotalSeconds; $t0 = Get-Date
    $ws = @(); $priv = @(); $gpu = @(); $gmem = @()
    $n = [int]($secs / 2)
    for ($i = 0; $i -lt $n; $i++) {
        Start-Sleep -Seconds 2
        $p.Refresh(); $ws += $p.WorkingSet64 / 1MB; $priv += $p.PrivateMemorySize64 / 1MB
        try {
            $g = (Get-Counter "\GPU Engine(pid_${pidApp}_*)\Utilization Percentage" -ErrorAction Stop).CounterSamples | Measure-Object CookedValue -Sum
            $gpu += [double]$g.Sum
            $m = (Get-Counter "\GPU Process Memory(pid_${pidApp}_*)\Dedicated Usage" -ErrorAction Stop).CounterSamples | Measure-Object CookedValue -Sum
            $gmem += [double]$m.Sum / 1MB
        } catch { $gpu += 0; $gmem += 0 }
    }
    $p.Refresh()
    $el = ((Get-Date) - $t0).TotalSeconds
    $cpuPct1 = ($p.TotalProcessorTime.TotalSeconds - $cpu0) / $el * 100       # % de un nucleo
    $ok = $true
    if ($mustHaveWindow) { $ok = [W]::FindWindow($mustHaveWindow, $null) -ne [IntPtr]::Zero }
    [pscustomobject]@{
        Estado = $label; Segundos = [math]::Round($el)
        'CPU % de 1 nucleo' = [math]::Round($cpuPct1, 3)
        "CPU % total ($cores hilos)" = [math]::Round($cpuPct1 / $cores, 3)
        'RAM WorkingSet MB (prom)' = [math]::Round(($ws | Measure-Object -Average).Average, 1)
        'RAM Privada MB (prom)' = [math]::Round(($priv | Measure-Object -Average).Average, 1)
        'GPU % (prom)' = [math]::Round(($gpu | Measure-Object -Average).Average, 3)
        'GPU mem dedicada MB' = [math]::Round(($gmem | Measure-Object -Average).Average, 2)
        'Estado valido' = $ok
    }
}

# configuracion de prueba: el protector queda armado pero no se activa solo (el equipo esta sin uso durante la medicion)
$ini = Join-Path (Split-Path $exeFull) "OledFps.ini"
"[protector]`r`nminutos_protector=600`r`nminutos_apagar=0`r`n" | Set-Content -Path $ini -Encoding Unicode
# arrancar limpio
Get-Process OledFps -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep 1
$app = Start-Process $exeFull -PassThru
Start-Sleep 5
$results = @()

# 1) reposo: contador oculto, protector armado
$results += Measure-State "1 Reposo (contador oculto, protector esperando)" $app.Id $Seconds $null

# 2) contador visible, con una carga que presenta fotogramas (~144/s) para que ETW trabaje de verdad
$loadProc = if ($NoLoad) { $null } else { Start-Process $Load -ArgumentList ($Seconds + 15) -PassThru }
Start-Sleep 3
Cmd fps
Start-Sleep 5
$results += Measure-State "2 Contador visible (ETW activo, 1 app presentando ~144 fps)" $app.Id $Seconds $null
Cmd fps
Start-Sleep 1
if ($loadProc -and !$loadProc.HasExited) { $loadProc | Stop-Process -Force }

# 3) protector activo (forzado con el atajo de prueba)
Cmd saver-now
Start-Sleep 3
$results += Measure-State "3 Protector activo (gotas, 15 fps)" $app.Id $Seconds "OledFpsSaverWnd"
Cmd saver-now
Start-Sleep 2

$app | Stop-Process -Force
Remove-Item $ini -ErrorAction SilentlyContinue   # se regenera con los valores por defecto
$results | Format-List
$results | ConvertTo-Json | Out-File (Join-Path "$PSScriptRoot\..\build" $Out) -Encoding utf8
