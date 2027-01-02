#include "config.h"
#include <vector>
#include <algorithm>
#include <cwctype>
#include <cstdio>

std::wstring ExePath() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)std::size(buf));
    return std::wstring(buf, n);
}

std::wstring ExeDir() {
    std::wstring p = ExePath();
    size_t i = p.find_last_of(L"\\/");
    return i == std::wstring::npos ? L"." : p.substr(0, i);
}

static std::wstring Trim(std::wstring s) {
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) a++;
    while (b > a && iswspace(s[b - 1])) b--;
    return s.substr(a, b - a);
}

static std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

bool ParseHotkey(const std::wstring& text, Hotkey* out) {
    Hotkey h;
    h.mods = MOD_NOREPEAT;
    size_t pos = 0;
    std::wstring t = Lower(text);
    std::vector<std::wstring> parts;
    while (true) {
        size_t p = t.find(L'+', pos);
        parts.push_back(Trim(t.substr(pos, p == std::wstring::npos ? p : p - pos)));
        if (p == std::wstring::npos) break;
        pos = p + 1;
    }
    for (auto& p : parts) {
        if (p == L"ctrl" || p == L"control") h.mods |= MOD_CONTROL;
        else if (p == L"alt") h.mods |= MOD_ALT;
        else if (p == L"shift") h.mods |= MOD_SHIFT;
        else if (p == L"win") h.mods |= MOD_WIN;
        else if (p.size() == 1 && ((p[0] >= L'a' && p[0] <= L'z') || (p[0] >= L'0' && p[0] <= L'9')))
            h.vk = (UINT)towupper(p[0]);
        else if (p.size() >= 2 && p[0] == L'f' && iswdigit(p[1])) {
            int n = _wtoi(p.c_str() + 1);
            if (n >= 1 && n <= 24) h.vk = VK_F1 + (n - 1);
        }
        else if (p == L"pause") h.vk = VK_PAUSE;
        else if (p == L"home") h.vk = VK_HOME;
        else if (p == L"end") h.vk = VK_END;
        else if (p == L"insert") h.vk = VK_INSERT;
        else if (p == L"delete") h.vk = VK_DELETE;
        else if (p == L"pgup") h.vk = VK_PRIOR;
        else if (p == L"pgdn") h.vk = VK_NEXT;
        else if (p == L"space") h.vk = VK_SPACE;
        else return false;
    }
    if (!h.vk) return false;
    *out = h;
    return true;
}

static const wchar_t* kDefaultIni =
    L"; OledFps - configuracion. Se lee al iniciar y con \"Recargar configuracion\" en la bandeja.\r\n"
    L"; Este archivo es lo unico que la app escribe en disco (no toca el registro).\r\n"
    L"\r\n"
    L"[contador]\r\n"
    L"; esquina: arriba-izq | arriba-der | abajo-izq | abajo-der\r\n"
    L"esquina=arriba-der\r\n"
    L"; monitor: principal | 1, 2, ... | \\\\.\\DISPLAY1\r\n"
    L"monitor=principal\r\n"
    L"margen=16\r\n"
    L"tamano_letra=16\r\n"
    L"actualizar_ms=500\r\n"
    L"ventana_1pct_low_seg=30\r\n"
    L"atajo=ctrl+alt+f\r\n"
    L"; color del texto RRGGBB, opacidad del fondo 0-100\r\n"
    L"color=FFFFFF\r\n"
    L"opacidad=47\r\n"
    L"mostrar_1pct_low=1\r\n"
    L"; VRAM usada/total del adaptador principal (no necesita permisos)\r\n"
    L"mostrar_vram=0\r\n"
    L"; temperatura de GPU: solo si hay una NVIDIA (usa nvml.dll del driver); si no, no se muestra\r\n"
    L"mostrar_temp_gpu=0\r\n"
    L"mostrar_grafica=0\r\n"    L"\r\n"
    L"[protector]\r\n"
    L"activo=1\r\n"
    L"; minutos sin uso (teclado, raton o mando) hasta mostrar el protector\r\n"
    L"minutos_protector=2.5\r\n"
    L"; minutos sin uso hasta apagar la pantalla\r\n"
    L"minutos_apagar=10\r\n"
    L"; todos | lista de monitores separados por coma, p. ej. \\\\.\\DISPLAY2  (tambien desde la bandeja)\r\n"
    L"monitores=todos\r\n"
    L"no_activar_pantalla_completa=1\r\n"
    L"no_activar_si_app_pide_pantalla=1\r\n"
    L"; no apagar la pantalla (queda el protector negro con gotas) si sonó audio en el último minuto: llamadas, música\r\n"
    L"no_apagar_con_audio=1\r\n"
    L"; monitores con fondo animado (Wallpaper Engine): en ellos no se activa el protector ni se apaga la pantalla\r\n"
    L"; mientras solo se vea el escritorio; con otras ventanas encima protege normal. Vacio = ninguno. Tambien desde la bandeja.\r\n"
    L"fondo_animado_monitores=\r\n"
    L"; ocultar la barra de tareas tras N minutos sin teclado ni mouse, solo si se ve el escritorio (0 = no).\r\n"
    L"; Reaparece al mover el mouse o pulsar una tecla, sin tocar el ajuste de ocultar de Windows.\r\n"
    L"ocultar_barra_minutos=0\r\n"
    L"; registro=1 escribe OledFps.log junto al .exe con lo que abre, cierra o bloquea el protector (sin teclas concretas).\r\n"
    L"registro=0\r\n"    L"; gotas del protector: cantidad (1 a 5000), cuadros por segundo (5 a 60), tamano de la celda en px (0 = automatico),\r\n"
    L"; estilo (0 = puntos, 1 = estela suave) y redondez (0 = cuadrado, 100 = circulo). Tambien desde Configuracion.\r\n"
    L"gotas=6\r\n"
    L"fps=15\r\n"
    L"pixel=0\r\n"
    L"estilo=0\r\n"
    L"redondez=70\r\n"
    L"atajo_pausar=ctrl+alt+p\r\n"
    L"atajo_probar=ctrl+alt+s\r\n"
    L"\r\n"
    L"[mandos]\r\n"
    L"contar_como_uso=1\r\n"
    L"; % del recorrido de los sticks que se ignora (ruido en reposo)\r\n"
    L"zona_muerta_pct=20\r\n";

void Config::Load() {
    path = ExeDir() + L"\\OledFps.ini";
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            // UTF-16 LE con BOM para que GetPrivateProfile* lea bien los acentos
            WORD bom = 0xFEFF; DWORD w;
            WriteFile(f, &bom, 2, &w, nullptr);
            WriteFile(f, kDefaultIni, (DWORD)(wcslen(kDefaultIni) * 2), &w, nullptr);
            CloseHandle(f);
        }
    }
    auto S = [&](const wchar_t* sec, const wchar_t* key, const wchar_t* def) {
        wchar_t buf[512];
        GetPrivateProfileStringW(sec, key, def, buf, (DWORD)std::size(buf), path.c_str());
        return Trim(buf);
    };
    auto I = [&](const wchar_t* sec, const wchar_t* key, int def) {
        return (int)GetPrivateProfileIntW(sec, key, def, path.c_str());
    };
    auto D = [&](const wchar_t* sec, const wchar_t* key, double def) {
        std::wstring s = S(sec, key, L"");
        for (auto& c : s) if (c == L',') c = L'.';
        if (s.empty()) return def;
        wchar_t* end = nullptr;
        double v = wcstod(s.c_str(), &end);
        return end == s.c_str() ? def : v;
    };

    std::wstring c = Lower(S(L"contador", L"esquina", L"arriba-der"));
    corner = c == L"arriba-izq" ? 0 : c == L"abajo-izq" ? 2 : c == L"abajo-der" ? 3 : 1;
    overlayMonitor = S(L"contador", L"monitor", L"principal");
    margin = std::clamp(I(L"contador", L"margen", 16), 0, 400);
    fontPx = std::clamp(I(L"contador", L"tamano_letra", 16), 10, 120);
    updateMs = std::clamp(I(L"contador", L"actualizar_ms", 500), 100, 5000);
    lowWindowSec = std::clamp(I(L"contador", L"ventana_1pct_low_seg", 30), 5, 300);
    Hotkey h;
    if (ParseHotkey(S(L"contador", L"atajo", L"ctrl+alt+f"), &h)) hkFps = h;
    { std::wstring c = S(L"contador", L"color", L"FFFFFF"); wchar_t* e = nullptr; unsigned long v = wcstoul(c.c_str(), &e, 16); if (e != c.c_str()) color = (unsigned)(v & 0xFFFFFF); }
    opacityPct = std::clamp(I(L"contador", L"opacidad", 47), 0, 100);
    showLow = I(L"contador", L"mostrar_1pct_low", 1) != 0;
    showVram = I(L"contador", L"mostrar_vram", 0) != 0;
    showTemp = I(L"contador", L"mostrar_temp_gpu", 0) != 0;
    showGraph = I(L"contador", L"mostrar_grafica", 0) != 0;

    saverEnabled = I(L"protector", L"activo", 1) != 0;
    dimMin = std::clamp(D(L"protector", L"minutos_protector", 2.5), 0.1, 600.0);
    offMin = std::clamp(D(L"protector", L"minutos_apagar", 10.0), 0.0, 1440.0);  // 0 = nunca apagar
    saverMonitors = S(L"protector", L"monitores", L"todos");
    skipFullscreen = I(L"protector", L"no_activar_pantalla_completa", 1) != 0;
    skipDisplayRequest = I(L"protector", L"no_activar_si_app_pide_pantalla", 1) != 0;
    noOffWithAudio = I(L"protector", L"no_apagar_con_audio", 1) != 0;
    animatedDesktop = S(L"protector", L"fondo_animado_monitores", L"");
    hideTaskbarMin = (double)I(L"protector", L"ocultar_barra_minutos", 0);
    logEnabled = I(L"protector", L"registro", 0) != 0;
    drops = std::clamp(I(L"protector", L"gotas", 6), 1, 5000);
    saverFps = std::clamp(I(L"protector", L"fps", 15), 5, 60);
    cellPx = std::clamp(I(L"protector", L"pixel", 0), 0, 24);
    if (cellPx == 1) cellPx = 2;
    dropStyle = std::clamp(I(L"protector", L"estilo", 0), 0, 1);
    dropRound = std::clamp(I(L"protector", L"redondez", 70), 0, 100);
    if (ParseHotkey(S(L"protector", L"atajo_pausar", L"ctrl+alt+p"), &h)) hkPause = h;
    if (ParseHotkey(S(L"protector", L"atajo_probar", L"ctrl+alt+s"), &h)) hkSaverNow = h;

    gamepads = I(L"mandos", L"contar_como_uso", 1) != 0;
    stickDeadzonePct = std::clamp(I(L"mandos", L"zona_muerta_pct", 20), 5, 60);
}

void Config::SaveString(const wchar_t* section, const wchar_t* key, const std::wstring& value) const {
    WritePrivateProfileStringW(section, key, value.c_str(), path.c_str());
}

void Config::SaveInt(const wchar_t* section, const wchar_t* key, int value) const {
    wchar_t b[32];
    swprintf_s(b, L"%d", value);
    WritePrivateProfileStringW(section, key, b, path.c_str());
}
