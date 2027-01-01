// OledFps - ventana de configuracion (se crea al abrirla y se destruye al cerrarla)
#pragma once
#include <windows.h>
#include <functional>
#include "config.h"

struct SettingsHooks {
    std::function<void()> overlayChanged;     // apariencia o datos del contador
    std::function<void()> saverChanged;       // protector: reiniciar con la nueva configuracion
    std::function<void()> taskbarOff;         // se desactivo ocultar la barra: restaurarla
    std::function<bool()> paused;             // el protector esta en pausa
};

void OpenSettings(HINSTANCE hi, Config* cfg, const SettingsHooks& hooks);
void CloseSettings();        // al salir de la app
bool SettingsSnapshot(HINSTANCE hi, Config* cfg, const wchar_t* path);   // solo para pruebas
