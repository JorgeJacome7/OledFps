// OledFps - ventana de configuracion: mapa de monitores, proteccion por monitor y tiempos.
// Solo existe mientras esta abierta: al cerrarla se destruye y no consume nada.
#include "settings.h"
#include "saver.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
enum {
    ID_SEL_SAVER = 1001, ID_SEL_ANIM, ID_SEL_FPS,
    ID_C_DIM = 1010, ID_C_OFF, ID_C_BAR,
    ID_K_LOW = 1020, ID_K_VRAM, ID_K_TEMP, ID_K_FULL, ID_K_REQ, ID_K_AUDIO, ID_K_PAD, ID_K_PAUSE,
    ID_A_CORNER = 1030, ID_A_SIZE, ID_A_OPAC, ID_A_COLOR,
    ID_CLOSE = 1040,
};
const wchar_t* kCls = L"OledFpsSettingsWnd";

struct State {
    HWND hwnd = nullptr;
    HFONT font = nullptr, fontB = nullptr, fontT = nullptr;
    Config* cfg = nullptr;
    SettingsHooks hooks;
    std::vector<MonitorInfo> mons;
    int sel = 0;
    double dpi = 1.0;
    std::map<int, bool> chk;      // estado de las casillas propias
} S;

int PX(int v) { return (int)(v * S.dpi + 0.5); }

std::wstring Lower(std::wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }

std::set<std::wstring> ParseNames(const std::wstring& list) {
    std::set<std::wstring> r; std::wstring cur;
    for (wchar_t c : list + L",") {
        if (c == L',') { if (!cur.empty()) r.insert(Lower(cur)); cur.clear(); } else if (c != L' ') cur += c;
    }
    return r;
}

bool InSaverList(const MonitorInfo& m) {
    const std::wstring& l = S.cfg->saverMonitors;
    if (l.empty() || _wcsicmp(l.c_str(), L"todos") == 0) return true;
    return ParseNames(l).count(Lower(m.name)) > 0;
}
bool InAnimList(const MonitorInfo& m) { return ParseNames(S.cfg->animatedDesktop).count(Lower(m.name)) > 0; }

int FpsMonitorIndex() {
    const std::wstring& sel = S.cfg->overlayMonitor;
    int found = -1;
    if (_wcsicmp(sel.c_str(), L"principal") != 0) {
        int idx = _wtoi(sel.c_str());
        if (idx >= 1 && idx <= (int)S.mons.size() && sel.find(L'\\') == std::wstring::npos) found = idx - 1;
        else for (size_t i = 0; i < S.mons.size(); i++) if (_wcsicmp(S.mons[i].name.c_str(), sel.c_str()) == 0) found = (int)i;
    }
    if (found < 0) for (size_t i = 0; i < S.mons.size(); i++) if (S.mons[i].primary) found = (int)i;
    return found < 0 ? 0 : found;
}

std::wstring Join(const std::set<std::wstring>& s, const std::vector<MonitorInfo>& mons) {
    std::wstring out;
    for (auto& m : mons) if (s.count(Lower(m.name))) out += (out.empty() ? L"" : L",") + m.name;
    return out;
}

HWND Mk(const wchar_t* cls, const wchar_t* txt, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style, PX(x), PX(y), PX(w), PX(h), S.hwnd, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)S.font, TRUE);
    return c;
}
void Check(int id, bool on) { S.chk[id] = on; if (HWND c = GetDlgItem(S.hwnd, id)) InvalidateRect(c, nullptr, FALSE); }
bool Checked(int id) { return S.chk[id]; }
bool IsCheckId(int id) { return (id >= ID_SEL_SAVER && id <= ID_SEL_FPS) || (id >= ID_K_LOW && id <= ID_K_PAUSE); }

const double kDim[] = {1, 2, 2.5, 3, 5, 10};
const double kOff[] = {0, 5, 10, 15, 30};
const double kBar[] = {0, 1, 2, 3, 5};
const wchar_t* kDimN[] = {L"1 minuto", L"2 minutos", L"2,5 minutos", L"3 minutos", L"5 minutos", L"10 minutos"};
const wchar_t* kOffN[] = {L"Nunca", L"5 minutos", L"10 minutos", L"15 minutos", L"30 minutos"};
const wchar_t* kBarN[] = {L"Nunca", L"1 minuto", L"2 minutos", L"3 minutos", L"5 minutos"};

const int kSizeV[] = {12, 16, 24, 32};  const wchar_t* kSizeN[] = {L"Muy pequeno", L"Pequeno", L"Medio", L"Grande"};
const int kOpacV[] = {0, 25, 47, 75};     const wchar_t* kOpacN[] = {L"0 %", L"25 %", L"47 %", L"75 %"};
const unsigned kColV[] = {0xFFFFFF, 0x50DC8C, 0x5AD2FF, 0xFFDC50, 0xFF9650};  const wchar_t* kColN[] = {L"Blanco", L"Verde", L"Cian", L"Amarillo", L"Naranja"};
const wchar_t* kCornerN[] = {L"Arriba izquierda", L"Arriba derecha", L"Abajo izquierda", L"Abajo derecha"};

void FillList(int id, const wchar_t* const* names, int n, int cur) {
    HWND c = GetDlgItem(S.hwnd, id);
    SendMessageW(c, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < n; i++) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)names[i]);
    if (cur < 0) { SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"Otro (ini)"); cur = n; }
    SendMessageW(c, CB_SETCURSEL, cur, 0);
}
int IndexOf(const int* v, int n, int x) { for (int i = 0; i < n; i++) if (v[i] == x) return i; return -1; }

void FillCombo(int id, const wchar_t* const* names, const double* vals, int n, double cur) {
    HWND c = GetDlgItem(S.hwnd, id);
    SendMessageW(c, CB_RESETCONTENT, 0, 0);
    int sel = -1;
    for (int i = 0; i < n; i++) {
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)names[i]);
        if (fabs(vals[i] - cur) < 0.01) sel = i;
    }
    if (sel < 0) {      // valor personalizado del .ini
        wchar_t b[48]; swprintf_s(b, L"%g minutos (ini)", cur);
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)b); sel = n;
    }
    SendMessageW(c, CB_SETCURSEL, sel, 0);
}

void SaveD(const wchar_t* key, double v) { wchar_t b[32]; swprintf_s(b, L"%g", v); S.cfg->SaveString(L"protector", key, b); }

void RefreshSelControls() {
    if (S.mons.empty()) return;
    const MonitorInfo& m = S.mons[S.sel];
    Check(ID_SEL_SAVER, InSaverList(m));
    Check(ID_SEL_ANIM, InAnimList(m));
    Check(ID_SEL_FPS, FpsMonitorIndex() == S.sel);
}

void RefreshAll() {
    RefreshSelControls();
    FillCombo(ID_C_DIM, kDimN, kDim, 6, S.cfg->dimMin);
    FillCombo(ID_C_OFF, kOffN, kOff, 5, S.cfg->offMin);
    FillCombo(ID_C_BAR, kBarN, kBar, 5, S.cfg->hideTaskbarMin);
    FillList(ID_A_CORNER, kCornerN, 4, S.cfg->corner);
    FillList(ID_A_SIZE, kSizeN, 4, IndexOf(kSizeV, 4, S.cfg->fontPx));
    FillList(ID_A_OPAC, kOpacN, 4, IndexOf(kOpacV, 4, S.cfg->opacityPct));
    { int ci = -1; for (int i = 0; i < 5; i++) if (kColV[i] == S.cfg->color) ci = i; FillList(ID_A_COLOR, kColN, 5, ci); }
    Check(ID_K_LOW, S.cfg->showLow); Check(ID_K_VRAM, S.cfg->showVram); Check(ID_K_TEMP, S.cfg->showTemp);
    Check(ID_K_FULL, S.cfg->skipFullscreen); Check(ID_K_REQ, S.cfg->skipDisplayRequest);
    Check(ID_K_AUDIO, S.cfg->noOffWithAudio); Check(ID_K_PAD, S.cfg->gamepads);
    InvalidateRect(S.hwnd, nullptr, TRUE);
}

RECT MapRect() { return RECT{PX(32), PX(108), PX(748), PX(288)}; }

// rectangulo de cada monitor dentro del mapa, a escala
std::vector<RECT> MapRects() {
    std::vector<RECT> out;
    if (S.mons.empty()) return out;
    RECT u = S.mons[0].rc;
    for (auto& m : S.mons) { u.left = std::min(u.left, m.rc.left); u.top = std::min(u.top, m.rc.top); u.right = std::max(u.right, m.rc.right); u.bottom = std::max(u.bottom, m.rc.bottom); }
    RECT mr = MapRect();
    double vw = u.right - u.left, vh = u.bottom - u.top, gap = PX(6);
    double sc = std::min((mr.right - mr.left - 2 * gap) / vw, (mr.bottom - mr.top - 2 * gap) / vh);
    double ox = mr.left + ((mr.right - mr.left) - vw * sc) / 2, oy = mr.top + ((mr.bottom - mr.top) - vh * sc) / 2;
    for (auto& m : S.mons)
        out.push_back(RECT{(LONG)(ox + (m.rc.left - u.left) * sc) + 2, (LONG)(oy + (m.rc.top - u.top) * sc) + 2,
                           (LONG)(ox + (m.rc.right - u.left) * sc) - 2, (LONG)(oy + (m.rc.bottom - u.top) * sc) - 2});
    return out;
}

const COLORREF kBg = RGB(243, 243, 243), kCard = RGB(255, 255, 255), kLine = RGB(225, 225, 225),
               kText = RGB(28, 28, 28), kMuted = RGB(110, 110, 110), kAccent = RGB(0, 103, 192),
               kOk = RGB(16, 124, 16), kWarn = RGB(176, 110, 0), kGrey = RGB(150, 150, 150);

void RR(HDC dc, RECT r, int rad, COLORREF fill, COLORREF line, int w = 1) {
    HBRUSH b = CreateSolidBrush(fill); HPEN p = CreatePen(PS_SOLID, w, line);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, PX(rad) * 2, PX(rad) * 2);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(p);
}
void Dot(HDC dc, int x, int y, int d, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c); HPEN p = CreatePen(PS_SOLID, 1, c);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    Ellipse(dc, x, y, x + d, y + d);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(p);
}
void Txt(HDC dc, const wchar_t* s, RECT r, COLORREF c, HFONT f, UINT fmt = DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS) {
    HGDIOBJ of = SelectObject(dc, f);
    SetTextColor(dc, c); SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s, -1, &r, fmt);
    SelectObject(dc, of);
}
RECT CR(int l, int t, int r, int b) { return RECT{PX(l), PX(t), PX(r), PX(b)}; }

// se dibuja todo en WM_ERASEBKGND para que los controles tematicos copien este fondo
void PaintAll(HDC dc) {
    RECT cl; GetClientRect(S.hwnd, &cl);
    HBRUSH bg = CreateSolidBrush(kBg); FillRect(dc, &cl, bg); DeleteObject(bg);
    Txt(dc, L"OledFps", CR(24, 10, 400, 42), kText, S.fontT);
    Txt(dc, L"Contador de FPS y protector para pantallas OLED", CR(24, 44, 600, 64), kMuted, S.font);

    // tarjetas
    RECT c1 = CR(16, 72, 764, 300), c2 = CR(16, 312, 764, 424), c3 = CR(16, 520, 388, 724), c4 = CR(400, 520, 764, 724), c5 = CR(16, 436, 764, 508);
    for (RECT c : {c1, c2, c3, c4, c5}) RR(dc, c, 8, kCard, kLine);
    Txt(dc, L"Tus monitores", CR(32, 80, 300, 102), kText, S.fontB);
    Txt(dc, L"Haz clic en un monitor para ajustarlo", CR(300, 82, 748, 102), kMuted, S.font, DT_RIGHT | DT_TOP | DT_SINGLELINE);
    wchar_t h2[200] = L"Monitor seleccionado";
    if (!S.mons.empty()) swprintf_s(h2, L"Monitor %d   %s", S.sel + 1, S.mons[S.sel].name.c_str());
    Txt(dc, h2, CR(32, 320, 748, 340), kText, S.fontB);
    Txt(dc, L"Tiempos sin usar teclado, mouse ni mando", CR(32, 528, 380, 548), kText, S.fontB);
    Txt(dc, L"Opciones", CR(416, 528, 750, 548), kText, S.fontB);
    Txt(dc, L"Contador de FPS", CR(32, 444, 200, 464), kText, S.fontB);
    Txt(dc, L"Esquina", CR(32, 476, 94, 496), kMuted, S.font);
    Txt(dc, L"Tamano", CR(236, 476, 298, 496), kMuted, S.font);
    Txt(dc, L"Fondo", CR(430, 476, 482, 496), kMuted, S.font);
    Txt(dc, L"Color", CR(584, 476, 632, 496), kMuted, S.font);
    Txt(dc, L"Activar protector tras", CR(32, 560, 190, 580), kText, S.font);
    Txt(dc, L"Apagar pantalla tras", CR(32, 598, 190, 618), kText, S.font);
    Txt(dc, L"Ocultar barra de tareas tras", CR(32, 636, 190, 656), kText, S.font);

    auto rects = MapRects();
    for (size_t i = 0; i < rects.size(); i++) {
        const MonitorInfo& m = S.mons[i];
        RECT r = rects[i];
        bool sel = (int)i == S.sel;
        RR(dc, r, 8, sel ? RGB(232, 241, 252) : RGB(247, 247, 248), sel ? kAccent : RGB(200, 200, 205), sel ? 2 : 1);

        bool prot = S.cfg->saverEnabled && InSaverList(m);
        bool paused = S.hooks.paused && S.hooks.paused();
        bool anim = InAnimList(m);
        bool fps = FpsMonitorIndex() == (int)i;
        wchar_t head[96];
        swprintf_s(head, L"%zu   %d x %d", i + 1, (int)(m.rc.right - m.rc.left), (int)(m.rc.bottom - m.rc.top));
        RECT hr = {r.left + PX(12), r.top + PX(8), r.right - PX(8), r.top + PX(28)};
        Txt(dc, head, hr, kText, S.fontB);
        if (m.primary) {
            RECT pr = {r.right - PX(78), r.top + PX(8), r.right - PX(10), r.top + PX(27)};
            RR(dc, pr, 9, kAccent, kAccent);
            Txt(dc, L"Principal", pr, RGB(255, 255, 255), S.font, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        wchar_t l1[96], l2[96], l3[96], l4[96];
        swprintf_s(l1, L"Protector: %s", !S.cfg->saverEnabled ? L"desactivado (ini)" : !prot ? L"no" : paused ? L"en pausa" : L"activo");
        swprintf_s(l2, L"Fondo animado: %s", anim ? L"si, no actua con solo escritorio" : L"no");
        swprintf_s(l3, L"Contador de FPS: %s", fps ? L"aqui" : L"no");
        if (S.cfg->hideTaskbarMin > 0) swprintf_s(l4, L"Barra de tareas: se oculta a los %g min", S.cfg->hideTaskbarMin);
        else swprintf_s(l4, L"Barra de tareas: siempre visible");
        struct Ln { const wchar_t* t; COLORREF c; } lines[] = {
            {l1, (prot && S.cfg->saverEnabled) ? (paused ? kWarn : kOk) : kGrey},
            {l2, anim ? kAccent : kGrey}, {l3, fps ? kAccent : kGrey}, {l4, S.cfg->hideTaskbarMin > 0 ? kAccent : kGrey}};
        int lh = PX(22), y = r.top + PX(36);
        for (auto& ln : lines) {
            if (y + lh > r.bottom - PX(2)) break;
            Dot(dc, r.left + PX(14), y + PX(7), PX(8), ln.c);
            RECT lr = {r.left + PX(28), y, r.right - PX(8), y + lh};
            Txt(dc, ln.t, lr, ln.c == kGrey ? kMuted : kText, S.font);
            y += lh;
        }
    }
}

void SaverToggle(int id) {
    const MonitorInfo& m = S.mons[S.sel];
    if (id == ID_SEL_SAVER) {
        std::set<std::wstring> cur;
        bool all = S.cfg->saverMonitors.empty() || _wcsicmp(S.cfg->saverMonitors.c_str(), L"todos") == 0;
        if (all) for (auto& x : S.mons) cur.insert(Lower(x.name)); else cur = ParseNames(S.cfg->saverMonitors);
        if (Checked(id)) cur.insert(Lower(m.name)); else cur.erase(Lower(m.name));
        if (cur.empty()) { MessageBeep(MB_ICONWARNING); Check(id, true); return; }     // para desactivarlo todo: desmarca "activo" en el .ini
        std::wstring v = cur.size() >= S.mons.size() ? L"todos" : Join(cur, S.mons);
        S.cfg->saverMonitors = v; S.cfg->SaveString(L"protector", L"monitores", v);
        if (S.hooks.saverChanged) S.hooks.saverChanged();
    } else if (id == ID_SEL_ANIM) {
        auto cur = ParseNames(S.cfg->animatedDesktop);
        if (Checked(id)) cur.insert(Lower(m.name)); else cur.erase(Lower(m.name));
        std::wstring v = Join(cur, S.mons);
        S.cfg->animatedDesktop = v; S.cfg->SaveString(L"protector", L"fondo_animado_monitores", v);
        if (S.hooks.saverChanged) S.hooks.saverChanged();
    } else if (id == ID_SEL_FPS) {
        if (!Checked(id)) { Check(id, true); return; }         // siempre debe estar en algun monitor
        S.cfg->overlayMonitor = m.name; S.cfg->SaveString(L"contador", L"monitor", m.name);
        if (S.hooks.overlayChanged) S.hooks.overlayChanged();
    }
    InvalidateRect(S.hwnd, nullptr, TRUE);
}

void OnCombo(int id) {
    int i = (int)SendDlgItemMessageW(S.hwnd, id, CB_GETCURSEL, 0, 0);
    if (id >= ID_A_CORNER && id <= ID_A_COLOR) {
        static const wchar_t* cv[] = {L"arriba-izq", L"arriba-der", L"abajo-izq", L"abajo-der"};
        if (id == ID_A_CORNER && i >= 0 && i < 4) { S.cfg->corner = i; S.cfg->SaveString(L"contador", L"esquina", cv[i]); }
        else if (id == ID_A_SIZE && i >= 0 && i < 4) { S.cfg->fontPx = kSizeV[i]; S.cfg->SaveInt(L"contador", L"tamano_letra", kSizeV[i]); }
        else if (id == ID_A_OPAC && i >= 0 && i < 4) { S.cfg->opacityPct = kOpacV[i]; S.cfg->SaveInt(L"contador", L"opacidad", kOpacV[i]); }
        else if (id == ID_A_COLOR && i >= 0 && i < 5) { S.cfg->color = kColV[i]; wchar_t hx[16]; swprintf_s(hx, L"%06X", kColV[i]); S.cfg->SaveString(L"contador", L"color", hx); }
        else return;
        if (S.hooks.overlayChanged) S.hooks.overlayChanged();
        return;
    }
    if (id == ID_C_DIM && i >= 0 && i < 6) {
        S.cfg->dimMin = kDim[i];
        if (S.cfg->offMin > 0 && S.cfg->offMin <= S.cfg->dimMin) { S.cfg->offMin = 0; SaveD(L"minutos_apagar", 0); }
        SaveD(L"minutos_protector", S.cfg->dimMin);
        if (S.hooks.saverChanged) S.hooks.saverChanged();
    } else if (id == ID_C_OFF && i >= 0 && i < 5) {
        if (kOff[i] > 0 && kOff[i] <= S.cfg->dimMin) { MessageBeep(MB_ICONWARNING); }   // debe ser mayor que el tiempo del protector
        else { S.cfg->offMin = kOff[i]; SaveD(L"minutos_apagar", kOff[i]); if (S.hooks.saverChanged) S.hooks.saverChanged(); }
    } else if (id == ID_C_BAR && i >= 0 && i < 5) {
        S.cfg->hideTaskbarMin = kBar[i]; SaveD(L"ocultar_barra_minutos", kBar[i]);
        if (kBar[i] <= 0 && S.hooks.taskbarOff) S.hooks.taskbarOff();
    }
    RefreshAll();
}

void OnCheck(int id) {
    auto sv = [&](const wchar_t* sec, const wchar_t* key, bool v) { S.cfg->SaveInt(sec, key, v ? 1 : 0); };
    switch (id) {
    case ID_K_LOW: S.cfg->showLow = Checked(id); sv(L"contador", L"mostrar_1pct_low", S.cfg->showLow); if (S.hooks.overlayChanged) S.hooks.overlayChanged(); break;
    case ID_K_VRAM: S.cfg->showVram = Checked(id); sv(L"contador", L"mostrar_vram", S.cfg->showVram); if (S.hooks.overlayChanged) S.hooks.overlayChanged(); break;
    case ID_K_TEMP: S.cfg->showTemp = Checked(id); sv(L"contador", L"mostrar_temp_gpu", S.cfg->showTemp); if (S.hooks.overlayChanged) S.hooks.overlayChanged(); break;
    case ID_K_FULL: S.cfg->skipFullscreen = Checked(id); sv(L"protector", L"no_activar_pantalla_completa", S.cfg->skipFullscreen); break;
    case ID_K_REQ: S.cfg->skipDisplayRequest = Checked(id); sv(L"protector", L"no_activar_si_app_pide_pantalla", S.cfg->skipDisplayRequest); break;
    case ID_K_AUDIO: S.cfg->noOffWithAudio = Checked(id); sv(L"protector", L"no_apagar_con_audio", S.cfg->noOffWithAudio); break;
    case ID_K_PAD: S.cfg->gamepads = Checked(id); sv(L"mandos", L"contar_como_uso", S.cfg->gamepads); if (S.hooks.saverChanged) S.hooks.saverChanged(); break;
    }
}

LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: PaintAll((HDC)w); return 1;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: SetBkMode((HDC)w, TRANSPARENT); return (LRESULT)GetStockObject(NULL_BRUSH);
    case WM_DRAWITEM: {
        auto* d = (DRAWITEMSTRUCT*)l;
        if (d->CtlType != ODT_BUTTON || !IsCheckId((int)d->CtlID)) break;
        HDC dc = d->hDC; RECT r = d->rcItem;
        HBRUSH bg = CreateSolidBrush(kCard); FillRect(dc, &r, bg); DeleteObject(bg);
        bool on = Checked((int)d->CtlID), hot = (d->itemState & ODS_SELECTED) != 0;
        int bs = PX(16), by = r.top + ((r.bottom - r.top) - bs) / 2;
        RECT box = {r.left + 1, by, r.left + 1 + bs, by + bs};
        RR(dc, box, 3, on ? (hot ? RGB(0, 85, 160) : kAccent) : RGB(255, 255, 255), on ? kAccent : RGB(120, 120, 120), 1);
        if (on) {
            HPEN p = CreatePen(PS_SOLID, std::max(2, PX(2)), RGB(255, 255, 255));
            HGDIOBJ op = SelectObject(dc, p);
            MoveToEx(dc, box.left + PX(4), by + PX(8), nullptr); LineTo(dc, box.left + PX(7), by + PX(11)); LineTo(dc, box.left + PX(12), by + PX(5));
            SelectObject(dc, op); DeleteObject(p);
        }
        wchar_t tx[200]; GetWindowTextW(d->hwndItem, tx, 200);
        RECT tr = {box.right + PX(8), r.top, r.right, r.bottom};
        Txt(dc, tx, tr, kText, S.font, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (d->itemState & ODS_FOCUS) { RECT fr = {tr.left - 3, r.top + 1, r.right, r.bottom - 1}; DrawFocusRect(dc, &fr); }
        return TRUE;
    }
    case WM_LBUTTONDOWN: {
        POINT p = {(short)LOWORD(l), (short)HIWORD(l)};
        auto rects = MapRects();
        for (size_t i = 0; i < rects.size(); i++) if (PtInRect(&rects[i], p)) { S.sel = (int)i; RefreshSelControls(); InvalidateRect(h, nullptr, TRUE); break; }
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(w), code = HIWORD(w);
        if (IsCheckId(id) && code == BN_CLICKED) {
            Check(id, !Checked(id));
            if (id <= ID_SEL_FPS) SaverToggle(id); else OnCheck(id);
        }
        else if (((id >= ID_C_DIM && id <= ID_C_BAR) || (id >= ID_A_CORNER && id <= ID_A_COLOR)) && code == CBN_SELCHANGE) OnCombo(id);
        else if (id == ID_CLOSE) DestroyWindow(h);
        return 0;
    }
    case WM_DISPLAYCHANGE:
        S.mons = ListMonitors(); S.sel = std::min(S.sel, (int)S.mons.size() - 1); if (S.sel < 0) S.sel = 0;
        RefreshAll();
        return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY:
        if (S.font) DeleteObject(S.font);
        if (S.fontB) DeleteObject(S.fontB);
        if (S.fontT) DeleteObject(S.fontT);
        S = State();
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
}  // namespace

void OpenSettings(HINSTANCE hi, Config* cfg, const SettingsHooks& hooks) {
    if (S.hwnd) { ShowWindow(S.hwnd, SW_SHOWNORMAL); SetForegroundWindow(S.hwnd); return; }
    WNDCLASSW wc = {};
    wc.lpfnWndProc = Proc; wc.hInstance = hi; wc.lpszClassName = kCls;
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassW(&wc);
    S = State();
    S.cfg = cfg; S.hooks = hooks; S.mons = ListMonitors();
    { auto m = ListMonitors(); for (size_t i = 0; i < m.size(); i++) if (m[i].primary) S.sel = (int)i; }
    UINT dpi = 96;
    if (HDC sdc = GetDC(nullptr)) { dpi = GetDeviceCaps(sdc, LOGPIXELSX); ReleaseDC(nullptr, sdc); }
    S.dpi = dpi / 96.0;
    RECT rc = {0, 0, PX(780), PX(744)};
    AdjustWindowRect(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    S.hwnd = CreateWindowExW(0, kCls, L"OledFps - Configuracion", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                             CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, hi, nullptr);
    if (!S.hwnd) return;
    NONCLIENTMETRICSW ncm = {sizeof ncm};
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0);
    S.font = CreateFontIndirectW(&ncm.lfMessageFont);
    LOGFONTW lb = ncm.lfMessageFont; lb.lfWeight = FW_SEMIBOLD;
    S.fontB = CreateFontIndirectW(&lb);
    LOGFONTW lt = ncm.lfMessageFont; lt.lfWeight = FW_SEMIBOLD; lt.lfHeight = lt.lfHeight * 5 / 3;
    S.fontT = CreateFontIndirectW(&lt);

    Mk(L"BUTTON", L"Protector OLED activo en este monitor", BS_OWNERDRAW | WS_TABSTOP, 32, 346, 400, 22, ID_SEL_SAVER);
    Mk(L"BUTTON", L"Tiene fondo animado (Wallpaper Engine): no proteger si solo se ve el escritorio", BS_OWNERDRAW | WS_TABSTOP, 32, 370, 700, 22, ID_SEL_ANIM);
    Mk(L"BUTTON", L"Mostrar aqui el contador de FPS", BS_OWNERDRAW | WS_TABSTOP, 32, 394, 400, 22, ID_SEL_FPS);

    Mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 206, 556, 166, 200, ID_C_DIM);
    Mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 206, 594, 166, 200, ID_C_OFF);
    Mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 206, 632, 166, 200, ID_C_BAR);

    Mk(L"BUTTON", L"Contador: 1% low", BS_OWNERDRAW | WS_TABSTOP, 416, 556, 160, 22, ID_K_LOW);
    Mk(L"BUTTON", L"Contador: VRAM", BS_OWNERDRAW | WS_TABSTOP, 584, 556, 160, 22, ID_K_VRAM);
    Mk(L"BUTTON", L"Contador: temperatura de GPU (NVIDIA)", BS_OWNERDRAW | WS_TABSTOP, 416, 581, 330, 22, ID_K_TEMP);
    Mk(L"BUTTON", L"No activar con pantalla completa o juego", BS_OWNERDRAW | WS_TABSTOP, 416, 606, 330, 22, ID_K_FULL);
    Mk(L"BUTTON", L"No activar si una app pide pantalla encendida", BS_OWNERDRAW | WS_TABSTOP, 416, 631, 330, 22, ID_K_REQ);
    Mk(L"BUTTON", L"No apagar pantalla si hay audio (llamada, musica)", BS_OWNERDRAW | WS_TABSTOP, 416, 656, 334, 22, ID_K_AUDIO);
    Mk(L"BUTTON", L"Los mandos cuentan como uso", BS_OWNERDRAW | WS_TABSTOP, 416, 681, 330, 22, ID_K_PAD);

    Mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 98, 472, 122, 200, ID_A_CORNER);
    Mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 300, 472, 112, 200, ID_A_SIZE);
    Mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 486, 472, 80, 200, ID_A_OPAC);
    Mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 636, 472, 112, 200, ID_A_COLOR);
    Mk(L"BUTTON", L"Cerrar", BS_DEFPUSHBUTTON | WS_TABSTOP, 32, 678, 110, 30, ID_CLOSE);
    RefreshAll();
    ShowWindow(S.hwnd, SW_SHOW);
    SetForegroundWindow(S.hwnd);
}

void CloseSettings() { if (S.hwnd) DestroyWindow(S.hwnd); }

// Prueba: abre la ventana, la dibuja en un BMP y la cierra (para revisar el aspecto sin ver la pantalla).
bool SettingsSnapshot(HINSTANCE hi, Config* cfg, const wchar_t* path) {
    SettingsHooks none;
    OpenSettings(hi, cfg, none);
    if (!S.hwnd) return false;
    UpdateWindow(S.hwnd);
    RECT r; GetWindowRect(S.hwnd, &r);
    int w = r.right - r.left, h = r.bottom - r.top;
    HDC sdc = GetDC(nullptr), mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mdc, bmp);
    PrintWindow(S.hwnd, mdc, PW_RENDERFULLCONTENT);
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    bool ok = f != INVALID_HANDLE_VALUE;
    if (ok) {
        BITMAPFILEHEADER fh = {}; fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof bi.bmiHeader; fh.bfSize = fh.bfOffBits + w * h * 4;
        DWORD wr; WriteFile(f, &fh, sizeof fh, &wr, nullptr); WriteFile(f, &bi.bmiHeader, sizeof bi.bmiHeader, &wr, nullptr);
        WriteFile(f, bits, w * h * 4, &wr, nullptr); CloseHandle(f);
    }
    SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); ReleaseDC(nullptr, sdc);
    CloseSettings();
    return ok;
}
