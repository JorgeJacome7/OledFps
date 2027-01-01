# OledFps

Programa liviano para Windows 11 con dos funciones, en un solo `OledFps.exe` (C++20, Win32 puro, sin frameworks):

1. **Contador de FPS** en pantalla (FPS y 1% low) usando **PresentMon** (Intel, MIT). Lee los eventos ETW de Windows: no se inyecta en los juegos.
2. **Protector para OLED**: tras 2,5 min sin uso, fondo negro puro con pocas gotas tenues en cascada; tras 10 min apaga la pantalla.

Sin telemetría y **sin conexiones de red** (el programa no usa ninguna API de red). No modifica el registro. Lo único que escribe en disco es `OledFps.ini` junto al `.exe` y, solo si tú lo activas en la bandeja, un acceso directo en la carpeta Inicio.

## Compilar

Requisitos: Visual Studio Build Tools 2022 con "Desarrollo para escritorio con C++" (incluye el SDK de Windows) y Git.

```powershell
# 1) solo la primera vez, si falta third_party\PresentMon (ver LICENSES\LEEME-terceros.txt)
git clone --depth 1 --branch v2.6.1 https://github.com/GameTechDev/PresentMon.git third_party\PresentMon
# 2) compilar (tarda ~1 min); deja build\OledFps.exe
.\build.bat
```

Opcional: `tools\build_tools.bat` compila `build\present_load.exe`, una ventana que genera fotogramas de prueba, y `tools\measure.ps1` repite las mediciones.

## Permiso para el contador de FPS (una sola vez)

Windows solo deja leer los eventos de presentación a administradores o a miembros del grupo **Usuarios del registro de rendimiento** (SID `S-1-5-32-559`; en inglés *Performance Log Users*). La app **no pide administrador**: es mejor añadir tu usuario a ese grupo que ejecutarla elevada. Es un cambio del sistema, así que no se hace solo.

Agregar (PowerShell **como administrador**; el nombre del grupo depende del idioma, por eso se usa el SID):

```powershell
Add-LocalGroupMember -SID S-1-5-32-559 -Member $env:USERNAME
```

Revertir:

```powershell
Remove-LocalGroupMember -SID S-1-5-32-559 -Member $env:USERNAME
```

Ver si ya eres miembro (no necesita administrador):

```powershell
whoami /groups | Select-String S-1-5-32-559
```

Suele requerir **cerrar sesión y volver a entrar**. El protector, los mandos y el resto de funciones no necesitan ningún permiso especial.

## Uso

Ícono en la bandeja (clic izquierdo: mostrar/ocultar FPS; clic derecho: menú).

| Acción | Atajo (cambiable en el .ini) |
|---|---|
| Mostrar/ocultar contador de FPS | `Ctrl+Alt+F` |
| Pausar/reanudar el protector | `Ctrl+Alt+P` |
| Probar el protector ahora (alterna) | `Ctrl+Alt+S` |

Menú de la bandeja: esquina del contador, pausar protector, probar protector, monitores donde actúa el protector, estado del protector, iniciar con Windows, abrir/recargar configuración, salir.

Desde otra consola puedes controlar la instancia en marcha: `OledFps.exe --cmd fps|pause|saver-now|quit`.
Pruebas: `OledFps.exe --selftest`, `--fps-test <seg>`, `--gamepad-test <seg>` (lista los mandos y muestra qué cuenta como uso).

## Detalles

- **FPS**: se cuentan los fotogramas que PresentMon marca como *mostrados en pantalla*, del proceso en primer plano (o el más activo). Se actualiza 2 veces por segundo. **1% low** = promedio de los tiempos de fotograma del 1 % más lento en los últimos 30 s, expresado en FPS. La sesión ETW solo existe mientras el contador está visible.
- **Protector**: una ventana negra por monitor elegido, encima de todo (incluida la barra de tareas, sin cambiar su configuración). Cualquier tecla, movimiento, clic o actividad del mando lo cierra. No se activa con una ventana a pantalla completa en ese monitor ni si una aplicación pide mantener la pantalla encendida (video). Si el protector actúa en **todos** los monitores, a los 10 min se apaga la pantalla; si solo en algunos, queda negro puro sin gotas (en OLED, píxeles apagados).
- **Mandos PlayStation** (DualShock 4 / DualSense, USB o Bluetooth): se leen por HID bruto; botones y sticks cuentan como uso, ignorando el ruido en reposo (zona muerta configurable). Mandos tipo Xbox/XInput y otros HID genéricos también cuentan.

## Límites conocidos

- En pantalla completa **exclusiva** el contador puede no verse; en modo ventana sin bordes sí.
- Windows apaga todos los monitores a la vez; no se puede apagar solo uno.
- La detección de "una app pide mantener la pantalla encendida" usa el estado de ejecución del sistema; si otra app lo mantiene activo siempre, el protector no entrará (el menú de la bandeja lo indica). Se puede desactivar con `no_activar_si_app_pide_pantalla=0`.
- Temperatura de GPU y VRAM quedan para una segunda fase.
