// OledFps - configuracion (archivo .ini junto al .exe)
#pragma once
#include <windows.h>
#include <string>

struct Hotkey {
    UINT mods = 0;
    UINT vk = 0;
    bool valid() const { return vk != 0; }
};

struct Config {
    std::wstring path;  // ruta completa del .ini

    // --- contador de FPS ---
    int corner = 1;                       // 0 arriba-izq, 1 arriba-der, 2 abajo-izq, 3 abajo-der
    std::wstring overlayMonitor = L"principal";  // "principal", numero (1..n) o nombre \\.\DISPLAYn
    int margin = 16;                      // px desde el borde del monitor
    int fontPx = 16;                      // alto de letra en px
    int updateMs = 500;                   // 2 actualizaciones por segundo
    int lowWindowSec = 30;                // ventana para el 1% low
    Hotkey hkFps{MOD_CONTROL | MOD_ALT, 'F'};
    unsigned color = 0xFFFFFF;            // RRGGBB del texto
    int opacityPct = 47;                  // opacidad del fondo oscuro, 0..100
    bool showLow = true;                  // linea de 1% low
    bool showVram = false;                // uso de VRAM (DXGI, sin permisos)
    bool showTemp = false;                // temperatura de GPU (solo NVIDIA, via nvml.dll del driver)
    bool showGraph = false;               // mini grafica de tiempos de fotograma

    // --- protector OLED ---
    bool saverEnabled = true;
    double dimMin = 2.5;                  // minutos sin uso hasta el protector
    double offMin = 10.0;                 // minutos sin uso hasta apagar la pantalla
    std::wstring saverMonitors = L"todos";  // "todos" o lista de nombres \\.\DISPLAYn separados por coma
    bool skipFullscreen = true;           // no activar con pantalla completa
    bool skipDisplayRequest = true;       // no activar si una app pide mantener la pantalla encendida (video)
    bool noOffWithAudio = true;           // no apagar la pantalla si hubo audio reciente (llamada, musica)
    std::wstring animatedDesktop;         // monitores (\\.\DISPLAYn, separados por coma) con fondo animado: no proteger mientras solo se ve el escritorio
    double hideTaskbarMin = 0;         // minutos sin uso con solo el escritorio a la vista para ocultar la barra de tareas (0 = no)
    bool logEnabled = false;           // registro local opcional (OledFps.log)
    int drops = 6;                        // gotas por monitor
    int saverFps = 15;
    int cellPx = 0;                       // lado de cada celda de la gota en px; 0 = automatico segun la pantalla
    int dropStyle = 0;                    // 0 = puntos, 1 = estela suave
    int dropRound = 70;                   // 0 = cuadrado ... 100 = circulo
    Hotkey hkPause{MOD_CONTROL | MOD_ALT, 'P'};
    Hotkey hkSaverNow{MOD_CONTROL | MOD_ALT, 'S'};

    // --- mandos ---
    bool gamepads = true;                 // contar actividad de mandos como uso
    int stickDeadzonePct = 20;            // % del recorrido que se ignora en reposo

    void Load();
    void SaveString(const wchar_t* section, const wchar_t* key, const std::wstring& value) const;
    void SaveInt(const wchar_t* section, const wchar_t* key, int value) const;
};

bool ParseHotkey(const std::wstring& text, Hotkey* out);
std::wstring ExeDir();
std::wstring ExePath();
