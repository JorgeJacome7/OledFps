# OledFps

Programa **muy liviano para Windows 11** que hace dos cosas, en un solo `OledFps.exe` (C++20, Win32 puro, sin frameworks):

1. **Contador de FPS en pantalla** (FPS, 1% low y, opcional, VRAM y temperatura de GPU), usando [PresentMon](https://github.com/GameTechDev/PresentMon) de Intel. Lee los eventos de Windows (ETW): **no se inyecta en los juegos**.
2. **Protector para pantallas OLED**: tras unos minutos sin usar el equipo, pone fondo negro puro con pocas gotas tenues que caen y cambian de color, para que el panel no se marque. Más tarde puede apagar la pantalla.

**Sin telemetría y sin conexiones a internet** (el programa no usa ninguna API de red). No modifica el registro. Lo único que escribe en disco es `OledFps.ini` junto al `.exe`, un `OledFps.log` opcional (desactivado por defecto) y, solo si tú lo activas, un acceso directo en la carpeta Inicio.

| Configuración | Menú de la bandeja |
|---|---|
| ![Ventana de configuración](docs/configuracion.png) | ![Menú de la bandeja](docs/menu-bandeja.png) |

## Qué hace

- **Contador de FPS**: ventana transparente, siempre encima, que deja pasar los clics, en la esquina que elijas. Se actualiza 2 veces por segundo. Se oculta o muestra con `Ctrl+Alt+F`.
- **Protector OLED**:
  - Se activa tras 2,5 min sin teclado, mouse ni mando (configurable) y apaga la pantalla a los 10 min (configurable).
  - Cubre solo los monitores que elijas, incluida la barra de tareas, sin cambiar su configuración.
  - No se activa con un juego o video a pantalla completa, ni si una aplicación pide mantener la pantalla encendida.
  - Los mandos (DualShock 4, DualSense, Xbox y otros) cuentan como uso, ignorando el ruido de los sticks en reposo.
  - **Modo manual** (`Ctrl+Alt+S`): se activa cuando quieras, aunque haya llamada, música o video, y se quita solo con teclado o mouse. No corta el audio.
  - **Pausa** (`Ctrl+Alt+P`).
  - Si hay audio reciente (llamada, música), la pantalla no se apaga, solo queda en negro.
- **Fondo animado** (Wallpaper Engine): por monitor, el protector y el apagado no actúan mientras solo se ve el escritorio.
- **Barra de tareas**: opcionalmente se oculta tras unos minutos sin uso con el escritorio a la vista y reaparece al mover el mouse. Se restaura sola al cerrar la app o si falla.
- **Ventana de configuración**: mapa de monitores con las protecciones activas en cada uno, tiempos y opciones. Se abre con un clic en el ícono de la bandeja y no consume nada mientras está cerrada.

## Uso

Ícono en la bandeja: **clic izquierdo** abre la configuración, **clic derecho** abre el menú.

| Acción | Atajo (cambiable en el .ini) |
|---|---|
| Mostrar u ocultar el contador de FPS | `Ctrl+Alt+F` |
| Pausar o reanudar el protector | `Ctrl+Alt+P` |
| Protector manual (alterna) | `Ctrl+Alt+S` |

Si abres `OledFps.exe` estando ya abierto, te muestra la ventana de configuración en lugar de abrir otra copia. Desde otra consola: `OledFps.exe --cmd fps|pause|saver-now|settings|quit`.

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

## Descargar

Si no quieres compilar, baja `OledFps-v1.0.0-x64.exe` desde [Releases](https://github.com/JorgeJacome7/OledFps/releases). El ejecutable no está firmado, así que Windows SmartScreen puede avisar la primera vez (*Más información*, *Ejecutar de todos modos*); puedes comparar su SHA-256 con el de la página de la versión o compilarlo tú mismo.

## Compilar

Requisitos: Visual Studio Build Tools 2022 con "Desarrollo para escritorio con C++" (incluye el SDK de Windows) y Git.

```powershell
git clone https://github.com/JorgeJacome7/OledFps.git
cd OledFps
.\build.bat      # tarda ~1 min; deja build\OledFps.exe
```

El código de PresentMon que se usa viene incluido en `third_party\PresentMon` (versión 2.6.1, solo las carpetas necesarias) con su licencia. Opcional: `tools\build_tools.bat` compila `build\present_load.exe`, una ventana que genera fotogramas de prueba, y `tools\measure.ps1` repite las mediciones de consumo.

Pruebas: `OledFps.exe --selftest`, `--fps-test <seg>`, `--gamepad-test <seg>`.

## Configuración

`OledFps.ini` se crea junto al `.exe` con todas las opciones comentadas en español (esquina, tamaño, color, tiempos, monitores, atajos, zona muerta de los sticks, etc.). Casi todo se cambia desde la ventana de configuración. `registro=1` en la sección `[protector]` escribe `OledFps.log` con lo que abre, cierra o bloquea el protector, sin guardar teclas concretas.

## Consumo medido

Medido en un Ryzen 5600G (iGPU Radeon) con un script incluido (`tools\measure.ps1`), CPU en % de un núcleo, GPU 0 % en todos los casos:

| Estado | CPU | RAM (working set) |
|---|---|---|
| Reposo | 0,00 a 0,05 % | 1 a 13 MB |
| Contador visible | 0,2 a 0,4 % | 8 a 17 MB |
| Protector activo | 0,03 a 0,2 % | 1 a 15 MB |

Los rangos reflejan medir con y sin un juego abierto. La sesión ETW del contador solo existe mientras el contador está visible.

## Límites conocidos

- En pantalla completa **exclusiva** el contador puede no verse; en modo ventana sin bordes sí.
- Windows apaga todos los monitores a la vez, así que la pantalla solo se apaga si el protector cubre todos; si no, queda negro puro sin gotas (en OLED, píxeles apagados).
- La temperatura de GPU solo funciona con NVIDIA (vía `nvml.dll` del driver) y no se ha probado con una tarjeta real.
- Una ventana Borderless a pantalla completa, aunque esté en segundo plano, cuenta como "juego a pantalla completa" y frena el protector automático. El manual funciona siempre.
- Si una aplicación mantiene siempre pedida la pantalla encendida, el protector automático no entra; se puede desactivar esa condición en la ventana de configuración.

## Licencias

[PresentMon](https://github.com/GameTechDev/PresentMon) es MIT © Intel Corporation; su licencia está en `LICENSES\PresentMon-LICENSE.txt` y `third_party\PresentMon\LICENSE.txt`. El código propio de este proyecto es MIT (ver `LICENSE`).
