# Compila en build\next y muestra solo lo importante
param([int]$TimeoutSec = 280)
$root = Split-Path $PSScriptRoot -Parent
$env:OUTDIR = Join-Path $root 'build\next'
Remove-Item (Join-Path $env:OUTDIR 'obj') -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $env:OUTDIR | Out-Null
$log = Join-Path $env:OUTDIR 'b.log'
$p = Start-Process cmd -ArgumentList '/c', "$root\build.bat > $log 2>&1" -PassThru -WindowStyle Hidden
$p.WaitForExit($TimeoutSec * 1000) | Out-Null
Select-String -Path $log -Pattern ' error |fatal|Listo|LNK' | Select-Object -First 12 | ForEach-Object { $_.Line.Substring(0, [Math]::Min(260, $_.Line.Length)) }
