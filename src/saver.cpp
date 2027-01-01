#include "saver.h"
#include <objbase.h>
#include <dwmapi.h>
#include <powrprof.h>
#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#pragma comment(lib, "powrprof.lib")
#pragma comment(lib, "dwmapi.lib")

enum { ID_IDLE = 1, ID_ANIM = 2 };
static const wchar_t* kClass = L"OledFpsSaverWnd";

static BOOL CALLBACK EnumCb(HMONITOR h, HDC, LPRECT, LPARAM lp) {
    auto* v = (std::vector<MonitorInfo>*)lp;
    MONITORINFOEXW mi = {}; mi.cbSize = sizeof mi;
    if (GetMonitorInfoW(h, &mi))
        v->push_back({h, mi.rcMonitor, mi.szDevice, (mi.dwFlags & MONITORINFOF_PRIMARY) != 0});
    return TRUE;
}

std::vector<MonitorInfo> ListMonitors() {
    std::vector<MonitorInfo> v;
    EnumDisplayMonitors(nullptr, nullptr, EnumCb, (LPARAM)&v);
    std::sort(v.begin(), v.end(), [](const MonitorInfo& a, const MonitorInfo& b) { return a.name < b.name; });
    return v;
}

void Saver::Init(HWND owner, const Config* cfg, PadWatcher* pad) {
    owner_ = owner; cfg_ = cfg; pad_ = pad;
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kClass;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassW(&wc);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);    // para el medidor de audio
    rng_ ^= GetTickCount();
    SetTimers(false);
}

void Saver::Shutdown() {
    RegisterKM(false);
    RestoreTaskbars();
    Destroy();
    if (owner_) { KillTimer(owner_, ID_IDLE); KillTimer(owner_, ID_ANIM); }
}

void Saver::Reload() {
    if (state_ != Idle) Dismiss();
}

float Saver::Rand() {  // xorshift, suficiente para efectos visuales
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    return (rng_ & 0xFFFFFF) / 16777216.0f;
}

void Saver::SetTimers(bool fast) {
    fast_ = fast;
    if (fast) {
        SetTimer(owner_, ID_ANIM, 1000 / std::max(1, cfg_->saverFps), nullptr);
        KillTimer(owner_, ID_IDLE);
    } else {
        KillTimer(owner_, ID_ANIM);
        SetTimer(owner_, ID_IDLE, 1000, nullptr);
    }
}

ULONGLONG Saver::IdleMs() const {
    LASTINPUTINFO li = {sizeof li};
    ULONGLONG idle = 0;
    if (GetLastInputInfo(&li)) idle = (DWORD)(GetTickCount() - li.dwTime);
    if (cfg_->gamepads && pad_) {
        ULONGLONG l = pad_->LastActivityTick();
        if (l) idle = std::min<ULONGLONG>(idle, GetTickCount64() - l);
    }
    return idle;
}

std::vector<MonitorInfo> Saver::Targets() const {
    auto all = ListMonitors();
    if (_wcsicmp(cfg_->saverMonitors.c_str(), L"todos") == 0 || cfg_->saverMonitors.empty()) return all;
    std::vector<MonitorInfo> out;
    for (auto& m : all) {
        // lista separada por comas de nombres \\.\DISPLAYn
        std::wstring list = L"," + cfg_->saverMonitors + L",";
        for (auto& c : list) c = (wchar_t)towlower(c);
        std::wstring n = L"," + m.name + L",";
        for (auto& c : n) c = (wchar_t)towlower(c);
        std::wstring spaced;
        // tolerar espacios tras la coma
        for (wchar_t c : list) if (c != L' ') spaced += c;
        if (spaced.find(n) != std::wstring::npos) out.push_back(m);
    }
    return out;
}

bool Saver::TargetsAllMonitors(const std::vector<MonitorInfo>& all, const std::vector<MonitorInfo>& t) const {
    return !all.empty() && all.size() == t.size();
}

// Una ventana de aplicacion en el primer plano que cubre el monitor completo
// (juego sin bordes, video a pantalla completa...).
bool Saver::MonitorBusyFullscreen(const MonitorInfo& m) const {
    HWND fg = GetForegroundWindow();
    if (!fg || !IsWindowVisible(fg)) return false;
    wchar_t cls[64] = {};
    GetClassNameW(fg, cls, 64);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, kClass))
        return false;
    RECT r;
    if (!GetWindowRect(fg, &r)) return false;
    return r.left <= m.rc.left && r.top <= m.rc.top && r.right >= m.rc.right && r.bottom >= m.rc.bottom;
}

// Estado de ejecucion agregado del sistema: ES_DISPLAY_REQUIRED (0x2) lo activan
// reproductores de video y presentaciones para que la pantalla no se apague.
bool Saver::DisplayRequested() const {
    ULONG s = 0;
    if (CallNtPowerInformation(SystemExecutionState, nullptr, 0, &s, sizeof s) != 0) return false;
    return (s & ES_DISPLAY_REQUIRED) != 0;
}

void Saver::SetPaused(bool p) {
    paused_ = p;
    if (p && state_ != Idle) Dismiss();
}

std::wstring Saver::StatusText() const {
    if (!cfg_->saverEnabled) return L"Protector: desactivado en el .ini";
    if (paused_) return L"Protector: en pausa";
    switch (state_) {
    case Showing: return L"Protector: activo";
    case Black: return L"Protector: negro (sin gotas)";
    case ScreenOff: return L"Protector: pantalla apagada";
    default: break;
    }
    if (blockedByRequest_) return L"Protector: en espera (una app mantiene la pantalla encendida)";
    if (blockedByFullscreen_) return L"Protector: en espera (pantalla completa)";
    return L"Protector: esperando";
}

void Saver::OnIdleTimer() {
    UpdateTaskbar();
    if (cfg_->gamepads && pad_) {
        // Escuchar el mando solo cuando el teclado/raton ya llevan casi lo necesario para activar el protector,
        // y no mientras se sabe que el mando se esta usando (ahorra ~2 % de un nucleo con un mando conectado).
        ULONGLONG now = GetTickCount64(), dimMs = (ULONGLONG)(cfg_->dimMin * 60000.0);
        LASTINPUTINFO li = {sizeof li};
        ULONGLONG kb = GetLastInputInfo(&li) ? (DWORD)(GetTickCount() - li.dwTime) : 0;
        ULONGLONG last = pad_->LastActivityTick();
        bool recent = last && now - last < 4000;
        pad_->Enable(cfg_->saverEnabled && !paused_ && kb + 20000 >= dimMs && !recent);
        pad_->PollXInput();
    }
    blockedByRequest_ = blockedByFullscreen_ = false;
    if (!cfg_->saverEnabled || paused_ || state_ != Idle) return;
    ULONGLONG idle = IdleMs();
    auto block = [&](const wchar_t* why) {
        if (lastBlock_ != why) { lastBlock_ = why; Log(L"automatico bloqueado: %s (inactivo %llus)", why, (unsigned long long)(idle / 1000)); }
    };
    if (idle < (ULONGLONG)(cfg_->dimMin * 60000.0)) { lastBlock_.clear(); return; }
    if (cfg_->gamepads && pad_ && !pad_->EnabledFor(5000)) { block(L"esperando observar el mando"); return; }
    if (cfg_->skipDisplayRequest && DisplayRequested()) { blockedByRequest_ = true; block(L"una app pide mantener la pantalla encendida"); return; }
    auto targets = Targets();
    if (targets.empty()) { block(L"sin monitores elegidos"); return; }
    // monitores con fondo animado: solo se protegen si hay una ventana encima
    { std::vector<MonitorInfo> keep;
      for (auto& m : targets) if (!(InAnimatedList(m) && DesktopOnly(m))) keep.push_back(m);
      if (keep.empty()) { block(L"escritorio con fondo animado"); return; }
      targets = keep; }
    if (cfg_->skipFullscreen) {
        std::vector<MonitorInfo> ok;
        for (auto& m : targets) if (!MonitorBusyFullscreen(m)) ok.push_back(m);
        if (ok.empty()) { blockedByFullscreen_ = true; block(L"ventana a pantalla completa en el monitor"); return; }
        targets = ok;
    }
    lastBlock_.clear();
    Show(targets, false);
}

void Saver::Show(const std::vector<MonitorInfo>& targets, bool forced) {
    forced_ = forced;
    LASTINPUTINFO li = {sizeof li};
    GetLastInputInfo(&li);
    inputAtShow_ = li.dwTime;
    GetCursorPos(&cur0_); curLast_ = cur0_;
    rawDismiss_ = false; moveAccum_ = 0; moveTick_ = shownAt_;
    RegisterKM(true);
    Log(L"mostrar: manual=%d monitores=%d inactivo=%llus", (int)forced, (int)targets.size(), (unsigned long long)(IdleMs() / 1000));
    shownAt_ = GetTickCount64();
    lastAudio_ = 0;
    if (cfg_->gamepads && pad_) pad_->Enable(true);     // para cerrar el protector con el mando
    screenOffSent_ = false;
    t_ = 0;
    for (auto& m : targets) {
        Win w = {};
        w.rc = m.rc;
        w.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClass, L"OledFpsSaver", WS_POPUP,
                                 m.rc.left, m.rc.top, m.rc.right - m.rc.left, m.rc.bottom - m.rc.top,
                                 nullptr, nullptr, GetModuleHandleW(nullptr), this);
        if (!w.hwnd) continue;
        w.cols = std::max(1, (int)(w.rc.right - w.rc.left) / cfg_->cellPx);
        w.rows = std::max(1, (int)(w.rc.bottom - w.rc.top) / cfg_->cellPx);
        w.drops.resize(cfg_->drops);
        for (auto& d : w.drops) Respawn(w, d, true);
        // por encima de la barra de tareas, sin activarse ni tomar el foco
        SetWindowPos(w.hwnd, HWND_TOPMOST, m.rc.left, m.rc.top, m.rc.right - m.rc.left, m.rc.bottom - m.rc.top,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
        UpdateWindow(w.hwnd);
        wins_.push_back(std::move(w));
    }
    if (wins_.empty()) return;
    state_ = Showing;
    SetTimers(true);
}

void Saver::Respawn(Win& w, Drop& d, bool initial) {
    d.x = (float)(int)(Rand() * w.cols);
    d.len = 6 + (int)(Rand() * 8);
    d.speed = 2.5f + Rand() * 5.0f;            // celdas por segundo
    d.hue = Rand() * 360.0f;
    d.y = initial ? Rand() * (float)w.rows : -(float)d.len - Rand() * 40.0f;   // empiezan escalonadas
}

static COLORREF Hsv(float h, float s, float v) {
    float c = v * s, x = c * (1 - fabsf(fmodf(h / 60.0f, 2) - 1)), m = v - c, r, g, b;
    int i = (int)(h / 60.0f) % 6;
    switch (i) {
    case 0: r = c; g = x; b = 0; break;
    case 1: r = x; g = c; b = 0; break;
    case 2: r = 0; g = c; b = x; break;
    case 3: r = 0; g = x; b = c; break;
    case 4: r = x; g = 0; b = c; break;
    default: r = c; g = 0; b = x; break;
    }
    return RGB((int)((r + m) * 255), (int)((g + m) * 255), (int)((b + m) * 255));
}

void Saver::OnAnimTimer() {
    if (state_ == Idle) return;
    // cualquier entrada nueva (teclado, raton o mando) cierra el protector
    LASTINPUTINFO li = {sizeof li};
    GetLastInputInfo(&li);
    // en modo manual (forzado) solo teclado o raton lo cierran; el mando no
    bool padActive = !forced_ && cfg_->gamepads && pad_ && pad_->LastActivityTick() > shownAt_;
    bool inputChanged = false;
    if (state_ == ScreenOff) {
        inputChanged = li.dwTime != inputAtShow_;
        if (inputChanged) Log(L"cierra: entrada (pantalla apagada)");
    } else if (kmRaw_) {
        inputChanged = rawDismiss_;       // decidido en OnRawInput: tecla, boton, rueda o movimiento intencional
    } else if (li.dwTime != inputAtShow_) {
        inputChanged = true;              // sin entrada directa disponible: cualquier entrada lo cierra
        Log(L"cierra: entrada");
    }
    if (padActive) Log(L"cierra: mando");
    if (inputChanged || padActive) {
        if (padActive && state_ == ScreenOff) WakeScreen();
        Dismiss();
        return;
    }

    ULONGLONG idle = IdleMs();
    ULONGLONG offMs = (ULONGLONG)(cfg_->offMin * 60000.0);
    if (!forced_ && cfg_->noOffWithAudio && state_ == Showing) {      // muestrear el audio (llamada, musica)
        static int n = 0;
        if (++n % cfg_->saverFps == 0 && audio_.Peak() > 0.002f) lastAudio_ = GetTickCount64();   // ~1 vez por segundo
    }
    bool audioRecent = lastAudio_ && GetTickCount64() - lastAudio_ < 60000;
    if (!forced_ && cfg_->offMin > 0 && idle >= offMs && state_ == Showing && !audioRecent) {
        auto all = ListMonitors();
        if (wins_.size() == all.size()) {    // solo se apaga si el protector cubre todos los monitores
            TurnScreenOff();
            Destroy();
            state_ = ScreenOff;
            SetTimers(false);       // vigilar entrada con el temporizador lento
            SetTimer(owner_, ID_ANIM, 250, nullptr);  // reaccionar rapido al despertar
            return;
        }
        state_ = Black;             // solo algunos monitores: negro puro sin gotas
        for (auto& w : wins_) { HDC dc = GetDC(w.hwnd); RECT r = {0, 0, w.rc.right - w.rc.left, w.rc.bottom - w.rc.top}; FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); ReleaseDC(w.hwnd, dc); }
        SetTimer(owner_, ID_ANIM, 250, nullptr);
        return;
    }
    if (state_ != Showing) return;

    float dt = 1.0f / std::max(1, cfg_->saverFps);
    t_ += dt;
    int cp = cfg_->cellPx;
    for (auto& w : wins_) {
        HDC dc = GetDC(w.hwnd);
        if (!dc) continue;
        for (auto& d : w.drops) {
            int x = (int)d.x * cp;
            // borrar la huella anterior de la gota
            int oy0 = (int)floorf(d.y) - d.len, oy1 = (int)floorf(d.y);
            RECT er = {x, std::max(0, oy0 * cp), x + cp, std::max(0, (oy1 + 1) * cp)};
            if (er.bottom > er.top) {
                SetBkColor(dc, RGB(0, 0, 0));
                ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &er, nullptr, 0, nullptr);
            }
            d.y += d.speed * dt;
            d.hue = fmodf(d.hue + 12.0f * dt, 360.0f);     // el color cambia con el tiempo
            if ((int)floorf(d.y) - d.len > w.rows) { Respawn(w, d, false); continue; }
            // cabeza tenue (maximo ~30% de brillo) que se apaga hacia la cola
            for (int i = 0; i < d.len; i++) {
                int cy = (int)floorf(d.y) - i;
                if (cy < 0 || cy >= w.rows) continue;
                float f = 1.0f - (float)i / d.len;
                COLORREF c = Hsv(fmodf(d.hue + i * 6.0f, 360.0f), 0.85f, 0.04f + 0.26f * f * f);
                RECT cr = {x, cy * cp, x + cp - 1, cy * cp + cp - 1};   // 1 px de separacion
                SetBkColor(dc, c);
                ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &cr, nullptr, 0, nullptr);
            }
        }
        ReleaseDC(w.hwnd, dc);
    }
}

void Saver::TurnScreenOff() {
    if (screenOffSent_) return;
    screenOffSent_ = true;
    // 2 = apagar. Solo apaga la salida de video; no cambia ninguna configuracion de energia.
    SendMessageTimeoutW(owner_, WM_SYSCOMMAND, SC_MONITORPOWER, 2, SMTO_ABORTIFHUNG, 1000, nullptr);
}

void Saver::WakeScreen() {
    SendMessageTimeoutW(owner_, WM_SYSCOMMAND, SC_MONITORPOWER, (LPARAM)-1, SMTO_ABORTIFHUNG, 1000, nullptr);
    SetThreadExecutionState(ES_DISPLAY_REQUIRED);   // reinicia el temporizador de pantalla una vez
}

void Saver::ActivateNow() {
    if (state_ != Idle) { Dismiss(); return; }     // el atajo alterna
    auto t = Targets();
    if (t.empty()) t = ListMonitors();
    Show(t, true);
}

void Saver::Destroy() {
    for (auto& w : wins_) if (w.hwnd) DestroyWindow(w.hwnd);
    wins_.clear();
}

void Saver::Dismiss() {
    RegisterKM(false);
    Destroy();
    state_ = Idle;
    forced_ = false;
    screenOffSent_ = false;
    SetTimers(false);
}

LRESULT CALLBACK Saver::WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SETCURSOR: SetCursor(nullptr); return TRUE;           // sin puntero visible
    case WM_ERASEBKGND: {
        RECT r; GetClientRect(h, &r);
        FillRect((HDC)w, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
        return 1;
    }
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    }
    return DefWindowProcW(h, m, w, l);
}


static bool ListContains(const std::wstring& list, const std::wstring& name) {
    std::wstring a = L",", n = L",";
    for (wchar_t c : list) if (c != L' ') a += (wchar_t)towlower(c);
    for (wchar_t c : name) n += (wchar_t)towlower(c);
    a += L","; n += L",";
    return a.find(n) != std::wstring::npos;
}

bool Saver::InAnimatedList(const MonitorInfo& m) const {
    return !cfg_->animatedDesktop.empty() && ListContains(cfg_->animatedDesktop, m.name);
}

// Solo se ve el escritorio (con su fondo animado) si ninguna ventana de aplicacion
// ocupa una parte importante del monitor.
struct DeskScan { RECT mon; bool found; HWND self; };
static BOOL CALLBACK DeskCb(HWND h, LPARAM lp) {
    auto* s = (DeskScan*)lp;
    if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    if ((ex & WS_EX_TOOLWINDOW) || (ex & WS_EX_NOACTIVATE) || (ex & WS_EX_TRANSPARENT)) return TRUE;   // overlays, widgets
    wchar_t cls[64] = {};
    GetClassNameW(h, cls, 64);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd") ||
        !wcscmp(cls, L"Shell_SecondaryTrayWnd") || !wcscmp(cls, L"OledFpsOverlayWnd") || !wcscmp(cls, L"OledFpsSaverWnd")) return TRUE;
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked) return TRUE;   // otro escritorio virtual, UWP oculta
    RECT r, i;
    if (!GetWindowRect(h, &r) || !IntersectRect(&i, &r, &s->mon)) return TRUE;
    long long area = (long long)(i.right - i.left) * (i.bottom - i.top);
    long long mon = (long long)(s->mon.right - s->mon.left) * (s->mon.bottom - s->mon.top);
    if (area * 100 >= mon * 15) { s->found = true; return FALSE; }
    return TRUE;
}

bool Saver::DesktopOnly(const MonitorInfo& m) const {
    DeskScan s = {m.rc, false, owner_};
    EnumWindows(DeskCb, (LPARAM)&s);
    return !s.found;
}

// ---- Barra de tareas: se oculta tras N min sin teclado/mouse con el escritorio a la vista ----
struct BarScan { std::vector<HWND> bars; };
static BOOL CALLBACK BarCb(HWND h, LPARAM lp) {
    wchar_t cls[48] = {};
    GetClassNameW(h, cls, 48);
    if (!wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd")) ((BarScan*)lp)->bars.push_back(h);
    return TRUE;
}

void Saver::RestoreTaskbars() {
    for (HWND h : hiddenBars_) if (IsWindow(h)) ShowWindow(h, SW_SHOWNA);
    hiddenBars_.clear();
}

void Saver::UpdateTaskbar() {
    if (cfg_->hideTaskbarMin <= 0) { if (!hiddenBars_.empty()) RestoreTaskbars(); return; }
    LASTINPUTINFO li = {sizeof li};
    ULONGLONG kb = GetLastInputInfo(&li) ? (DWORD)(GetTickCount() - li.dwTime) : 0;
    if (kb < (ULONGLONG)(cfg_->hideTaskbarMin * 60000.0)) { if (!hiddenBars_.empty()) RestoreTaskbars(); return; }
    BarScan bs;
    EnumWindows(BarCb, (LPARAM)&bs);
    auto mons = ListMonitors();
    for (HWND bar : bs.bars) {
        MONITORINFO mi = {sizeof mi};
        if (!GetMonitorInfoW(MonitorFromWindow(bar, MONITOR_DEFAULTTONEAREST), &mi)) continue;
        for (auto& m : mons) {
            if (!EqualRect(&m.rc, &mi.rcMonitor)) continue;
            if (DesktopOnly(m)) {
                if (IsWindowVisible(bar)) { ShowWindow(bar, SW_HIDE); if (std::find(hiddenBars_.begin(), hiddenBars_.end(), bar) == hiddenBars_.end()) hiddenBars_.push_back(bar); }
            } else if (std::find(hiddenBars_.begin(), hiddenBars_.end(), bar) != hiddenBars_.end()) {
                ShowWindow(bar, SW_SHOWNA);
                hiddenBars_.erase(std::find(hiddenBars_.begin(), hiddenBars_.end(), bar));
            }
        }
    }
}

// Muestra todas las barras de tareas sin importar el estado (inicio, cierre, fallo).
void ShowAllTaskbars() {
    BarScan bs;
    EnumWindows(BarCb, (LPARAM)&bs);
    for (HWND h : bs.bars) if (!IsWindowVisible(h)) ShowWindow(h, SW_SHOWNA);
}

// Registro local opcional (registro=1 en el .ini): solo eventos del protector, sin teclas concretas.
void Saver::Log(const wchar_t* fmt, ...) const {
    if (!cfg_ || !cfg_->logEnabled) return;
    wchar_t msg[300];
    va_list ap; va_start(ap, fmt); _vsnwprintf_s(msg, _TRUNCATE, fmt, ap); va_end(ap);
    std::wstring path = ExeDir() + L"\\OledFps.log";
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa) && fa.nFileSizeLow > 200000) DeleteFileW(path.c_str());
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t line[400];
    swprintf_s(line, L"%02d:%02d:%02d %s\r\n", st.wHour, st.wMinute, st.wSecond, msg);
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    int n = WideCharToMultiByte(CP_UTF8, 0, line, -1, nullptr, 0, nullptr, nullptr);
    std::string u(n, 0); WideCharToMultiByte(CP_UTF8, 0, line, -1, u.data(), n, nullptr, nullptr);
    DWORD w; WriteFile(f, u.data(), (DWORD)strlen(u.c_str()), &w, nullptr);
    CloseHandle(f);
}

void Saver::RegisterKM(bool on) {
    if (!owner_) return;
    if (!on && !kmRaw_) return;
    RAWINPUTDEVICE rid[2] = {};
    rid[0].usUsagePage = 1; rid[0].usUsage = 6;     // teclado
    rid[1].usUsagePage = 1; rid[1].usUsage = 2;     // mouse
    for (auto& r : rid) { r.dwFlags = on ? RIDEV_INPUTSINK : RIDEV_REMOVE; r.hwndTarget = on ? owner_ : nullptr; }
    bool ok = RegisterRawInputDevices(rid, 2, sizeof(RAWINPUTDEVICE)) != 0;
    kmRaw_ = on && ok;
}

// Decide si la entrada es intencional. Los temblores pequenos del mouse no cierran el protector:
// el movimiento se acumula pero decae con el tiempo (mitad cada ~0,3 s); una tecla, un clic o la rueda cierran de inmediato.
void Saver::OnRawInput(HRAWINPUT h) {
    if (!kmRaw_ || rawDismiss_ || state_ == Idle || state_ == ScreenOff) return;
    RAWINPUT ri;
    UINT sz = sizeof ri;
    if (GetRawInputData(h, RID_INPUT, &ri, &sz, sizeof(RAWINPUTHEADER)) == (UINT)-1) return;
    ULONGLONG now = GetTickCount64();
    if (ri.header.dwType == RIM_TYPEKEYBOARD) {
        if (ri.data.keyboard.Flags & RI_KEY_BREAK) return;          // soltar una tecla (p. ej. el propio atajo) no cuenta
        if (forced_ && now - shownAt_ < 2000) return;               // pulsaciones del propio atajo
        rawDismiss_ = true; Log(L"cierra: tecla");
    } else if (ri.header.dwType == RIM_TYPEMOUSE) {
        const RAWMOUSE& m = ri.data.mouse;
        if (m.usButtonFlags & (RI_MOUSE_BUTTON_1_DOWN | RI_MOUSE_BUTTON_2_DOWN | RI_MOUSE_BUTTON_3_DOWN | RI_MOUSE_BUTTON_4_DOWN | RI_MOUSE_BUTTON_5_DOWN | RI_MOUSE_WHEEL | RI_MOUSE_HWHEEL)) {
            rawDismiss_ = true; Log(L"cierra: boton o rueda del mouse");
        } else if (m.lLastX || m.lLastY) {
            float d = sqrtf((float)(m.lLastX * m.lLastX + m.lLastY * m.lLastY));
            if (m.usFlags & MOUSE_MOVE_ABSOLUTE) d = 100.0f;      // pantallas tactiles, escritorio remoto: tratar como intencional
            float dtms = (float)(now - moveTick_);
            moveAccum_ = moveAccum_ * powf(0.5f, dtms / 300.0f) + d;
            moveTick_ = now;
            if (moveAccum_ >= 60.0f) { rawDismiss_ = true; Log(L"cierra: movimiento del mouse (acumulado %d)", (int)moveAccum_); }
        }
    }
}
