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
    std::function<void()> testNow;            // activar el protector ahora (modo manual) para verlo a tamano real
};

void OpenSettings(HINSTANCE hi, Config* cfg, const SettingsHooks& hooks);
void CloseSettings();        // al salir de la app
bool SettingsSnapshot(HINSTANCE hi, Config* cfg, const wchar_t* path);   // solo para pruebas
bool AnimSnapshot(HINSTANCE hi, Config* cfg, const wchar_t* path, int count);   // solo para pruebas
int UiCheck(HINSTANCE hi, Config* cfg, const wchar_t* dir);                      // solo para pruebas: mueve los controles y revisa el repintado
