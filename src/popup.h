// OledFps - menu pequeno de la bandeja con el mismo estilo que la ventana de configuracion.
#pragma once
#include <windows.h>
#include <functional>
#include <string>
#include <vector>

struct PopupItem {
    int id = 0;
    std::wstring text, hint;
    bool checked = false, separatorBefore = false, disabled = false;
};

// Se muestra junto al cursor, se cierra al elegir algo, pulsar fuera o Esc, y se destruye.
void ShowTrayPopup(HINSTANCE hi, POINT anchor, const std::vector<PopupItem>& items, std::function<void(int)> onPick);
bool PopupSnapshot(HINSTANCE hi, const std::vector<PopupItem>& items, const wchar_t* path);   // solo para pruebas
