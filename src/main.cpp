// OledFps - contador de FPS (PresentMon/ETW) y protector de pantalla para OLED.
// Win32 puro, un solo proceso, sin telemetria ni conexiones de red.
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>
#include <io.h>
#include <fcntl.h>
#include <cstdio>
#include <cstdarg>
#include <algorithm>
#include <cmath>
#include <set>
#include <vector>
#include "config.h"
#include "fps.h"
#include "gpu.h"
#include "audio.h"
#include "overlay.h"
#include "pad.h"
#include "saver.h"
#include "settings.h"
#include "popup.h"

#define APP_NAME L"OledFps"
static const wchar_t* kMainClass = L"OledFpsMainWnd";

enum {
    WM_TRAY = WM_APP + 1,
    WM_CMD = WM_APP + 2,
    TIMER_FPS = 3,
    HK_FPS = 1, HK_PAUSE = 2, HK_NOW = 3,
    CMD_FPS = 1, CMD_PAUSE = 2, CMD_NOW = 3, CMD_QUIT = 4, CMD_SETTINGS = 5,
    ID_FPS = 100, ID_PAUSE, ID_NOW, ID_STARTUP, ID_OPENINI, ID_RELOAD, ID_QUIT, ID_STATUS,
    ID_CORNER = 200,       // +0..3
    ID_DATA = 400, ID_SIZE = 420, ID_OPAC = 440, ID_COLOR = 460,
    ID_MON_ALL = 300,      // +1..n
    ID_SETTINGS = 390, ID_HIDEBAR = 380, ID_TDIM = 500, ID_TOFF = 520, ID_TBAR = 540, ID_ANIM = 340,         // +0..n
};

struct App {
    HINSTANCE hi = nullptr;
    HWND hwnd = nullptr;
    Config cfg;
    FpsCounter fps;
    GpuInfo gpu;
    Overlay overlay;
    PadWatcher pad;
    Saver saver;
    std::wstring fpsError;     // mensaje corto si ETW no arranco
    UINT taskbarCreated = 0;
    NOTIFYICONDATAW nid = {};
    HICON icon = nullptr;
    bool hotkeyOk[3] = {};
} g;

// ---------- consola para los modos de prueba ----------
static void SetupConsole() {
    HANDLE cur = GetStdHandle(STD_OUTPUT_HANDLE);
    bool usable = cur && cur != INVALID_HANDLE_VALUE && GetFileType(cur) != FILE_TYPE_UNKNOWN;   // redirigido a archivo/tuberia
    if (!usable && AttachConsole(ATTACH_PARENT_PROCESS)) {
        HANDLE o = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (o != INVALID_HANDLE_VALUE) SetStdHandle(STD_OUTPUT_HANDLE, o);
    }
}

// printf sencillo hacia la salida estandar (consola o tuberia); la app es del subsistema Windows
void ConsolePrint(const char* fmt, ...) {
    char buf[1024];
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD w;
    if (h && h != INVALID_HANDLE_VALUE) WriteFile(h, buf, (DWORD)std::min<int>(n, (int)sizeof buf - 1), &w, nullptr);
}

// ---------- inicio con Windows: acceso directo en la carpeta Inicio (sin registro) ----------
static std::wstring StartupLinkPath(const wchar_t* dirOverride = nullptr) {
    std::wstring dir;
    if (dirOverride) dir = dirOverride;
    else {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Startup, 0, nullptr, &p))) { dir = p; CoTaskMemFree(p); }
    }
    return dir.empty() ? L"" : dir + L"\\" + APP_NAME + L".lnk";
}
static bool StartupEnabled(const wchar_t* dir = nullptr) {
    std::wstring p = StartupLinkPath(dir);
    return !p.empty() && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}
static bool SetStartup(bool on, const wchar_t* dir = nullptr) {
    std::wstring link = StartupLinkPath(dir);
    if (link.empty()) return false;
    if (!on) return DeleteFileW(link.c_str()) != 0;
    bool comInit = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    IShellLinkW* sl = nullptr;
    bool ok = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&sl)))) {
        sl->SetPath(ExePath().c_str());
        sl->SetWorkingDirectory(ExeDir().c_str());
        sl->SetDescription(L"Contador de FPS y protector OLED");
        IPersistFile* pf = nullptr;
        if (SUCCEEDED(sl->QueryInterface(IID_PPV_ARGS(&pf)))) {
            ok = SUCCEEDED(pf->Save(link.c_str(), TRUE));
            pf->Release();
        }
        sl->Release();
    }
    if (comInit) CoUninitialize();
    return ok;
}

// ---------- bandeja ----------
static HICON MakeIcon() {
    int n = GetSystemMetrics(SM_CXSMICON);
    HICON ic = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, n, n, LR_DEFAULTCOLOR);
    return ic ? ic : LoadIconW(nullptr, IDI_APPLICATION);
}

static void UpdateTray(const wchar_t* balloon = nullptr) {
    std::wstring tip = std::wstring(APP_NAME L" - FPS: ") + (g.overlay.Visible() ? L"visible" : L"oculto") + L"\n" + g.saver.StatusText();
    wcsncpy_s(g.nid.szTip, tip.c_str(), _TRUNCATE);
    g.nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    if (balloon) {
        g.nid.uFlags |= NIF_INFO;
        wcsncpy_s(g.nid.szInfo, balloon, _TRUNCATE);
        wcsncpy_s(g.nid.szInfoTitle, APP_NAME, _TRUNCATE);
        g.nid.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
    }
    Shell_NotifyIconW(NIM_MODIFY, &g.nid);
    g.nid.uFlags &= ~NIF_INFO;
}

static void AddTray() {
    g.nid = {};
    g.nid.cbSize = sizeof g.nid;
    g.nid.hWnd = g.hwnd;
    g.nid.uID = 1;
    g.nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    g.nid.uCallbackMessage = WM_TRAY;
    g.nid.hIcon = g.icon;
    Shell_NotifyIconW(NIM_ADD, &g.nid);
    UpdateTray();
}

// ---------- contador ----------
static void TrimMemory() { SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1); }

static void Tick() {
    FpsSample s = g.fps.Running() ? g.fps.Poll() : FpsSample{};
    GpuStats gs;
    if (g.cfg.showVram || g.cfg.showTemp) gs = g.gpu.Query(g.cfg.showVram, g.cfg.showTemp);
    else g.gpu.Shutdown();         // sin esos datos no se carga DXGI ni NVML
    g.overlay.Update(s, gs, g.fpsError);
}

static void SetFps(bool on) {
    if (on == g.overlay.Visible()) return;
    if (on) {
        g.fpsError.clear();
        ULONG st = g.fps.Start(g.cfg.lowWindowSec);
        if (st != 0) {
            wchar_t b[256];
            if (st == ERROR_ACCESS_DENIED) {
                g.fpsError = L"FPS: sin permiso ETW";
                swprintf_s(b, L"Sin permiso para leer eventos ETW. Agrega tu usuario al grupo \"Usuarios del registro de rendimiento\" y cierra sesion (ver LEEME).");
            } else {
                g.fpsError = L"FPS: error ETW";
                swprintf_s(b, L"No se pudo iniciar la captura ETW (codigo %lu).", st);
            }
            UpdateTray(b);
        }
        g.overlay.Show(true);
        SetTimer(g.hwnd, TIMER_FPS, g.cfg.updateMs, nullptr);
        Tick();
    } else {
        KillTimer(g.hwnd, TIMER_FPS);
        g.overlay.Show(false);
        g.fps.Stop();           // sin contador visible no hay sesion ETW ni consumo
        g.gpu.Shutdown();
        TrimMemory();
    }
    UpdateTray();
}

// ---------- configuracion / atajos ----------
static void RegisterHotkeys() {
    UnregisterHotKey(g.hwnd, HK_FPS); UnregisterHotKey(g.hwnd, HK_PAUSE); UnregisterHotKey(g.hwnd, HK_NOW);
    g.hotkeyOk[0] = RegisterHotKey(g.hwnd, HK_FPS, g.cfg.hkFps.mods, g.cfg.hkFps.vk) != 0;
    g.hotkeyOk[1] = RegisterHotKey(g.hwnd, HK_PAUSE, g.cfg.hkPause.mods, g.cfg.hkPause.vk) != 0;
    g.hotkeyOk[2] = RegisterHotKey(g.hwnd, HK_NOW, g.cfg.hkSaverNow.mods, g.cfg.hkSaverNow.vk) != 0;
}

static void Reload() {
    bool wasVisible = g.overlay.Visible();
    if (wasVisible) SetFps(false);
    g.cfg.Load();
    g.overlay.Apply(g.cfg);
    g.saver.Reload();
    g.pad.SetVerbose(false);
    RegisterHotkeys();
    if (wasVisible) SetFps(true);
    UpdateTray(!g.hotkeyOk[0] || !g.hotkeyOk[1] || !g.hotkeyOk[2] ? L"Algun atajo ya esta en uso por otro programa; cambialo en el .ini." : nullptr);
}

static void ApplyOverlayCfg() {
    g.overlay.Apply(g.cfg);
    if (g.overlay.Visible()) { g.overlay.Show(true); Tick(); }
}

static void OpenSettingsWindow() {
    SettingsHooks hk;
    hk.overlayChanged = [] { ApplyOverlayCfg(); };
    hk.saverChanged = [] { g.saver.Reload(); };
    hk.taskbarOff = [] { g.saver.RestoreTaskbars(); };
    hk.paused = [] { return g.saver.Paused(); };
    hk.testNow = [] { g.saver.ActivateNow(); };
    OpenSettings(g.hi, &g.cfg, hk);
}

static std::wstring HotkeyText(const Hotkey& h) {
    std::wstring s;
    if (h.mods & MOD_CONTROL) s += L"Ctrl+";
    if (h.mods & MOD_ALT) s += L"Alt+";
    if (h.mods & MOD_SHIFT) s += L"Shift+";
    if (h.mods & MOD_WIN) s += L"Win+";
    if (h.vk >= VK_F1 && h.vk <= VK_F24) s += L"F" + std::to_wstring(h.vk - VK_F1 + 1);
    else s += (wchar_t)h.vk;
    return s;
}

static void ShowMenu() {
    enum { M_SET = 1, M_FPS, M_NOW, M_PAUSE, M_START, M_INI, M_QUIT };
    std::vector<PopupItem> it;
    it.push_back({M_SET, L"Abrir configuración", L"", false, false, false});
    it.push_back({M_FPS, L"Contador de FPS", HotkeyText(g.cfg.hkFps), g.overlay.Visible(), true, false});
    it.push_back({M_NOW, L"Protector manual", HotkeyText(g.cfg.hkSaverNow), false, false, false});
    it.push_back({M_PAUSE, L"Pausar protector", HotkeyText(g.cfg.hkPause), g.saver.Paused(), false, false});
    it.push_back({M_START, L"Iniciar con Windows", L"", StartupEnabled(), true, false});
    it.push_back({M_INI, L"Abrir archivo .ini", L"", false, false, false});
    it.push_back({M_QUIT, L"Salir", L"", false, true, false});
    POINT pt; GetCursorPos(&pt);
    TrimMemory();
    ShowTrayPopup(g.hi, pt, it, [](int id) {
        if (id == M_SET) OpenSettingsWindow();
        else if (id == M_FPS) SetFps(!g.overlay.Visible());
        else if (id == M_NOW) g.saver.ActivateNow();
        else if (id == M_PAUSE) { g.saver.SetPaused(!g.saver.Paused()); UpdateTray(); }
        else if (id == M_START) { if (!SetStartup(!StartupEnabled())) UpdateTray(L"No se pudo cambiar el acceso directo de inicio."); }
        else if (id == M_INI) ShellExecuteW(nullptr, L"open", g.cfg.path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        else if (id == M_QUIT) PostMessage(g.hwnd, WM_CLOSE, 0, 0);
    });
}


static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == g.taskbarCreated && m != 0) { AddTray(); return 0; }
    switch (m) {
    case WM_TIMER:
        if (w == TIMER_FPS) Tick();
        else if (w == 1) {
            g.saver.OnIdleTimer();
            static int n = 0;
            if (++n >= 60) { n = 0; if (!g.overlay.Visible() && g.saver.state() == Saver::Idle) TrimMemory(); }   // devolver paginas sin uso
        }
        else if (w == 2) { g.saver.OnAnimTimer(); }
        return 0;
    case WM_INPUT:
        g.pad.OnRawInput((HRAWINPUT)l);
        g.saver.OnRawInput((HRAWINPUT)l);
        return DefWindowProcW(h, m, w, l);
    case WM_HOTKEY:
        if (w == HK_FPS) SetFps(!g.overlay.Visible());
        else if (w == HK_PAUSE) { g.saver.SetPaused(!g.saver.Paused()); UpdateTray(g.saver.Paused() ? L"Protector en pausa" : L"Protector reanudado"); }
        else if (w == HK_NOW) g.saver.ActivateNow();
        return 0;
    case WM_TRAY:
        if (LOWORD(l) == WM_RBUTTONUP || LOWORD(l) == WM_CONTEXTMENU) ShowMenu();
        else if (LOWORD(l) == WM_LBUTTONUP) OpenSettingsWindow();      // un clic en el icono abre la configuracion
        return 0;
    case WM_CMD:
        if (w == CMD_FPS) SetFps(!g.overlay.Visible());
        else if (w == CMD_PAUSE) { g.saver.SetPaused(!g.saver.Paused()); UpdateTray(); }
        else if (w == CMD_NOW) g.saver.ActivateNow();
        else if (w == CMD_SETTINGS) OpenSettingsWindow();
        else if (w == CMD_QUIT) PostMessage(h, WM_CLOSE, 0, 0);
        return 0;
    case WM_DISPLAYCHANGE:
        g.overlay.Apply(g.cfg);
        if (g.overlay.Visible()) g.overlay.Show(true);
        return 0;
    case WM_ENDSESSION:
        ShowAllTaskbars();
        return 0;
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        SetFps(false);
        CloseSettings();
        g.saver.Shutdown();
        g.pad.Shutdown();
        g.overlay.Shutdown();
        Shell_NotifyIconW(NIM_DELETE, &g.nid);
        if (g.icon) DestroyIcon(g.icon);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// ---------- modos de linea de comandos ----------
static int RunSelfTest() {
    SetupConsole();
    int fail = 0;
    auto check = [&](bool ok, const char* what) { ConsolePrint("%s  %s\n", ok ? "OK  " : "FALLA", what); if (!ok) fail++; };
    Hotkey h;
    check(ParseHotkey(L"ctrl+alt+f", &h) && h.vk == 'F' && (h.mods & MOD_CONTROL) && (h.mods & MOD_ALT), "atajo ctrl+alt+f");
    check(ParseHotkey(L"Ctrl + Shift + F10", &h) && h.vk == VK_F10 && (h.mods & MOD_SHIFT), "atajo con espacios y F10");
    check(!ParseHotkey(L"ctrl+alt", &h), "atajo sin tecla se rechaza");
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"OledFps-selftest";
    CreateDirectoryW(dir.c_str(), nullptr);
    check(SetStartup(true, dir.c_str()) && StartupEnabled(dir.c_str()), "crear acceso directo de inicio (carpeta temporal)");
    check(SetStartup(false, dir.c_str()) && !StartupEnabled(dir.c_str()), "borrar acceso directo de inicio");
    RemoveDirectoryW(dir.c_str());
    Config c; c.Load();
    check(c.dimMin > 0 && c.offMin >= 0 && c.hkFps.valid(), "leer .ini");
    { GpuInfo gi; GpuStats gs = gi.Query(true, true);
      ConsolePrint("      VRAM: %s %.0f/%.0f MB; temperatura NVML: %s\n", gs.vramOk ? "ok" : "no disponible", gs.vramUsedMB, gs.vramBudgetMB, gs.tempOk ? "ok" : "no disponible (sin NVIDIA)"); }
    { CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); AudioMeter am; float p = am.Peak();
      ConsolePrint("      audio: %s (pico %.3f)\n", p >= 0 ? "medidor ok" : "no disponible", p); }
    auto mons = ListMonitors();
    ConsolePrint("      monitores: %zu\n", mons.size());
    for (auto& m : mons) ConsolePrint("      %ls %ldx%ld%s\n", m.name.c_str(), m.rc.right - m.rc.left, m.rc.bottom - m.rc.top, m.primary ? " (principal)" : "");
    ConsolePrint("%s\n", fail ? "HAY FALLAS" : "todo bien");
    return fail;
}

static int RunGamepadTest(int seconds) {
    SetupConsole();
    UINT n = 0;
    GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST));
    std::vector<RAWINPUTDEVICELIST> list(n);
    GetRawInputDeviceList(list.data(), &n, sizeof(RAWINPUTDEVICELIST));
    int found = 0;
    for (auto& d : list) {
        if (d.dwType != RIM_TYPEHID) continue;
        RID_DEVICE_INFO info = {}; info.cbSize = sizeof info; UINT sz = sizeof info;
        if (GetRawInputDeviceInfoW(d.hDevice, RIDI_DEVICEINFO, &info, &sz) <= 0) continue;
        if (info.hid.usUsagePage == 1 && (info.hid.usUsage == 4 || info.hid.usUsage == 5)) {
            ConsolePrint("mando HID: VID %04lX PID %04lX (uso %lu)\n", info.hid.dwVendorId, info.hid.dwProductId, (unsigned long)info.hid.usUsage);
            found++;
        }
    }
    if (!found) ConsolePrint("no hay mandos HID conectados ahora mismo\n");
    WNDCLASSW wc = {}; wc.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
        if (m == WM_INPUT) { g.pad.OnRawInput((HRAWINPUT)l); }
        return DefWindowProcW(h, m, w, l); };
    wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"OledFpsPadTest";
    RegisterClassW(&wc);
    HWND w = CreateWindowExW(0, wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
    Config c; c.Load();
    g.pad.SetVerbose(true);
    g.pad.Init(w, c.stickDeadzonePct);
    g.pad.Enable(true);
    ConsolePrint("escuchando %d s: toca botones y sticks (y deja los sticks quietos para comprobar que no cuentan)...\n", seconds);
    ULONGLONG end = GetTickCount64() + seconds * 1000ull, lastPrint = 0;
    ULONGLONG lastAct = 0;
    while (GetTickCount64() < end) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        g.pad.PollXInput();
        ULONGLONG a = g.pad.LastActivityTick();
        if (a != lastAct) lastAct = a;
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
        (void)lastPrint;
    }
    ConsolePrint("fin. ultima actividad: %s\n", lastAct ? "si hubo" : "ninguna");
    return 0;
}

static int RunFpsTest(int seconds) {
    SetupConsole();
    ULONG st = g.fps.Start(30);
    if (st) { ConsolePrint("no se pudo iniciar ETW: codigo %lu\n", st); return 1; }
    ConsolePrint("captura ETW activa %d s\n", seconds);
    for (int i = 0; i < seconds * 2; i++) {
        Sleep(500);
        FpsSample s = g.fps.Poll();
        if (s.valid) ConsolePrint("%ls (pid %lu): FPS %.1f  1%% low %.1f\n", s.exe.c_str(), s.pid, s.fps, s.low1);
        else ConsolePrint("sin fotogramas\n");
    }
    g.fps.Stop();
    return 0;
}

static int SendCommand(const wchar_t* name) {
    HWND w = FindWindowW(kMainClass, nullptr);
    if (!w) return 2;
    WPARAM c = !_wcsicmp(name, L"fps") ? CMD_FPS : !_wcsicmp(name, L"pause") ? CMD_PAUSE :
               !_wcsicmp(name, L"saver-now") ? CMD_NOW : !_wcsicmp(name, L"quit") ? CMD_QUIT : !_wcsicmp(name, L"settings") ? CMD_SETTINGS : 0;
    if (!c) return 3;
    PostMessageW(w, WM_CMD, c, 0);
    return 0;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc >= 2) {
        if (!wcscmp(argv[1], L"--selftest")) return RunSelfTest();
        if (!wcscmp(argv[1], L"--settings-shot") && argc >= 3) { Config c; c.Load(); return SettingsSnapshot(hi, &c, argv[2]) ? 0 : 1; }
        if (!wcscmp(argv[1], L"--ui-check") && argc >= 3) { Config c; c.Load(); std::wstring rp = std::wstring(argv[2]) + L"\\resultado.txt"; _wfreopen(rp.c_str(), L"w,ccs=UTF-8", stdout); int rc = UiCheck(hi, &c, argv[2]); fflush(stdout); return rc; }
        if (!wcscmp(argv[1], L"--bench-drops") && argc >= 5) {
            // --bench-drops <gotas> <ancho> <alto> [celda(0=auto)] [estilo] [fps]: coste de dibujo en memoria, sin tocar la pantalla
            int n = _wtoi(argv[2]), W = _wtoi(argv[3]), H = _wtoi(argv[4]);
            DropParams p; p.w = W; p.h = H; p.count = n; p.cell = ResolveCell(argc > 5 ? _wtoi(argv[5]) : 0, H);
            p.style = argc > 6 ? _wtoi(argv[6]) : 0; p.round = 70; p.rainbow = n >= 40; p.seed = 12345u;
            int fps = argc > 7 ? _wtoi(argv[7]) : 15;
            DropField f; f.Init(p);
            HDC sdc = GetDC(nullptr); HDC dst = CreateCompatibleDC(sdc); HBITMAP b = CreateCompatibleBitmap(sdc, W, H); SelectObject(dst, b);
            for (int i = 0; i < 30; i++) { f.Update(1.0f / fps); f.Blit(dst, 0, 0); }
            LARGE_INTEGER q0, q1, fq; QueryPerformanceFrequency(&fq); const int N = 300;
            FILETIME a0, a1, k0, k1, u0, u1; GetProcessTimes(GetCurrentProcess(), &a0, &a1, &k0, &u0);
            QueryPerformanceCounter(&q0); for (int i = 0; i < N; i++) { f.Update(1.0f / fps); f.Blit(dst, 0, 0); } QueryPerformanceCounter(&q1);
            GetProcessTimes(GetCurrentProcess(), &a1, &a1, &k1, &u1);
            auto ft = [](FILETIME x) { return (double)(((unsigned long long)x.dwHighDateTime << 32) | x.dwLowDateTime) / 1e4; };
            double ms = (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / fq.QuadPart / N, cpu = (ft(k1) + ft(u1) - ft(k0) - ft(u0)) / N;
            wchar_t o[300]; swprintf_s(o, L"gotas=%d %dx%d celda=%d estilo=%d %dfps: %.3f ms por cuadro (CPU %.3f ms) -> %.2f %% de un nucleo\n", n, W, H, p.cell, p.style, fps, ms, cpu, cpu * fps / 10.0);
            char ob[400]; int nb = WideCharToMultiByte(CP_UTF8, 0, o, -1, ob, 400, nullptr, nullptr); HANDLE ho = GetStdHandle(STD_OUTPUT_HANDLE); DWORD w; WriteFile(ho, ob, nb - 1, &w, nullptr);
            return 0;
        }
        if (!wcscmp(argv[1], L"--anim-shot") && argc >= 4) { Config c; c.Load(); if (argc > 4) c.dropStyle = _wtoi(argv[4]); if (argc > 5) c.cellPx = _wtoi(argv[5]); if (argc > 6) c.dropRound = _wtoi(argv[6]); return AnimSnapshot(hi, &c, argv[2], _wtoi(argv[3])) ? 0 : 1; }
        if (!wcscmp(argv[1], L"--popup-shot") && argc >= 3) {
            std::vector<PopupItem> it = {{1, L"Abrir configuración", L"", false, false, false}, {2, L"Contador de FPS", L"Ctrl+Alt+F", true, true, false}, {3, L"Protector manual", L"Ctrl+Alt+S", false, false, false}, {4, L"Pausar protector", L"Ctrl+Alt+P", false, false, false}, {5, L"Iniciar con Windows", L"", true, true, false}, {6, L"Abrir archivo .ini", L"", false, false, false}, {7, L"Salir", L"", false, true, false}};
            return PopupSnapshot(hi, it, argv[2]) ? 0 : 1;
        }
        if (!wcscmp(argv[1], L"--fps-test")) return RunFpsTest(argc >= 3 ? _wtoi(argv[2]) : 10);
        if (!wcscmp(argv[1], L"--gamepad-test")) return RunGamepadTest(argc >= 3 ? _wtoi(argv[2]) : 30);
        if (!wcscmp(argv[1], L"--cmd") && argc >= 3) return SendCommand(argv[2]);
    }

    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\OledFps_SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) { SendCommand(L"settings"); return 1; }     // ya esta abierta: mostrar su ventana

    g.hi = hi;
    g.cfg.Load();
    ShowAllTaskbars();                                   // por si una ejecucion anterior termino con la barra oculta
    atexit([] { ShowAllTaskbars(); });
    SetUnhandledExceptionFilter([](EXCEPTION_POINTERS*) -> LONG { ShowAllTaskbars(); return EXCEPTION_CONTINUE_SEARCH; });
    g.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.lpszClassName = kMainClass;
    RegisterClassW(&wc);
    g.hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, kMainClass, APP_NAME, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, hi, nullptr);
    if (!g.hwnd) return 1;
    g.icon = MakeIcon();
    g.overlay.Init(hi);
    g.overlay.Apply(g.cfg);
    if (g.cfg.gamepads) g.pad.Init(g.hwnd, g.cfg.stickDeadzonePct);
    g.saver.Init(g.hwnd, &g.cfg, &g.pad);
    RegisterHotkeys();
    AddTray();
    if (!g.hotkeyOk[0] || !g.hotkeyOk[1] || !g.hotkeyOk[2])
        UpdateTray(L"Algun atajo ya esta en uso por otro programa; cambialo en el .ini.");

    TrimMemory();
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return 0;
}
