#include "popup.h"
#include <dwmapi.h>
#include <algorithm>
#pragma comment(lib, "dwmapi.lib")

namespace {
const wchar_t* kCls = L"OledFpsPopupWnd";
struct P {
    HWND hwnd = nullptr;
    HFONT font = nullptr;
    std::vector<PopupItem> items;
    std::function<void(int)> pick;
    int hot = -1;
    double dpi = 1.0;
    bool tracking = false, keep = false;
    ULONGLONG born = 0;
} S;
int PX(int v) { return (int)(v * S.dpi + 0.5); }
int ItemH(const PopupItem& it) { return PX(34) + (it.separatorBefore ? PX(9) : 0); }

RECT ItemRect(int i) {
    int y = PX(6);
    for (int k = 0; k < i; k++) y += ItemH(S.items[k]);
    RECT c; GetClientRect(S.hwnd, &c);
    int top = y + (S.items[i].separatorBefore ? PX(9) : 0);
    return RECT{PX(6), top, c.right - PX(6), y + ItemH(S.items[i])};
}

void Paint(HDC dc) {
    RECT c; GetClientRect(S.hwnd, &c);
    HBRUSH bg = CreateSolidBrush(RGB(252, 252, 252)); FillRect(dc, &c, bg); DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, S.font);
    for (size_t i = 0; i < S.items.size(); i++) {
        const PopupItem& it = S.items[i];
        RECT r = ItemRect((int)i);
        if (it.separatorBefore) {
            HPEN p = CreatePen(PS_SOLID, 1, RGB(225, 225, 225)); HGDIOBJ op = SelectObject(dc, p);
            int y = r.top - PX(5); MoveToEx(dc, PX(14), y, nullptr); LineTo(dc, c.right - PX(14), y);
            SelectObject(dc, op); DeleteObject(p);
        }
        if ((int)i == S.hot && !it.disabled) {
            HBRUSH b = CreateSolidBrush(RGB(232, 241, 252)); HPEN p = CreatePen(PS_SOLID, 1, RGB(232, 241, 252));
            HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
            RoundRect(dc, r.left, r.top, r.right, r.bottom, PX(8), PX(8));
            SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(p);
        }
        if (it.checked) {     // marca: circulo de acento
            HBRUSH b = CreateSolidBrush(RGB(0, 103, 192)); HPEN p = CreatePen(PS_SOLID, 1, RGB(0, 103, 192));
            HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
            int d = PX(8), x = r.left + PX(10), y = (r.top + r.bottom - d) / 2;
            Ellipse(dc, x, y, x + d, y + d);
            SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(p);
        }
        SetTextColor(dc, it.disabled ? RGB(120, 120, 120) : RGB(28, 28, 28));
        RECT tr = {r.left + PX(28), r.top, r.right - PX(10), r.bottom};
        DrawTextW(dc, it.text.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (!it.hint.empty()) {
            SetTextColor(dc, RGB(120, 120, 120));
            DrawTextW(dc, it.hint.c_str(), -1, &tr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
    }
    SelectObject(dc, of);
    HPEN lp = CreatePen(PS_SOLID, 1, RGB(215, 215, 215)); HGDIOBJ op = SelectObject(dc, lp), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, 0, 0, c.right, c.bottom);
    SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(lp);
}

int HitTest(int x, int y) {
    for (size_t i = 0; i < S.items.size(); i++) { RECT r = ItemRect((int)i); POINT p = {x, y}; if (PtInRect(&r, p)) return (int)i; }
    return -1;
}

LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PRINTCLIENT: Paint((HDC)w); return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        RECT c; GetClientRect(h, &c);
        HDC mem = CreateCompatibleDC(dc); HBITMAP bm = CreateCompatibleBitmap(dc, c.right, c.bottom);
        HGDIOBJ ob = SelectObject(mem, bm);
        Paint(mem);
        BitBlt(dc, 0, 0, c.right, c.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob); DeleteObject(bm); DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int i = HitTest((short)LOWORD(l), (short)HIWORD(l));
        if (!S.tracking) { TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t); S.tracking = true; }
        if (i != S.hot) { S.hot = i; InvalidateRect(h, nullptr, FALSE); }
        return 0;
    }
    case WM_MOUSELEAVE: S.tracking = false; if (S.hot != -1) { S.hot = -1; InvalidateRect(h, nullptr, FALSE); } return 0;
    case WM_LBUTTONUP: {
        int i = HitTest((short)LOWORD(l), (short)HIWORD(l));
        if (i >= 0 && !S.items[i].disabled) {
            int id = S.items[i].id; auto cb = S.pick;
            DestroyWindow(h);
            if (cb) cb(id);
        }
        return 0;
    }
    case WM_KEYDOWN: if (w == VK_ESCAPE) DestroyWindow(h); return 0;
    case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE && !S.keep && GetTickCount64() - S.born > 300) DestroyWindow(h); return 0;
    case WM_TIMER: if (!S.keep && GetForegroundWindow() != h && GetTickCount64() - S.born > 300) DestroyWindow(h); return 0;
    case WM_MOUSEACTIVATE: return MA_ACTIVATE;
    case WM_DESTROY:
        if (S.font) DeleteObject(S.font);
        S = P();
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
}  // namespace

void ShowTrayPopup(HINSTANCE hi, POINT anchor, const std::vector<PopupItem>& items, std::function<void(int)> onPick) {
    if (S.hwnd) DestroyWindow(S.hwnd);
    WNDCLASSW wc = {};
    wc.style = CS_DROPSHADOW; wc.lpfnWndProc = Proc; wc.hInstance = hi; wc.lpszClassName = kCls;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&wc);
    S = P();
    S.items = items; S.pick = onPick;
    HMONITOR mon = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(mon, &mi);
    UINT dpi = 96;
    if (HDC sdc = GetDC(nullptr)) { dpi = GetDeviceCaps(sdc, LOGPIXELSX); ReleaseDC(nullptr, sdc); }
    S.dpi = dpi / 96.0;
    NONCLIENTMETRICSW ncm = {sizeof ncm};
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0);
    S.font = CreateFontIndirectW(&ncm.lfMessageFont);
    int h = PX(12);
    for (auto& it : S.items) h += ItemH(it);
    int w = PX(300);
    int x = std::clamp((int)anchor.x - w / 2, (int)mi.rcWork.left + PX(8), (int)mi.rcWork.right - w - PX(8));
    int y = anchor.y - h - PX(10);
    if (y < mi.rcWork.top) y = std::min((int)anchor.y + PX(10), (int)mi.rcWork.bottom - h - PX(8));
    S.hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kCls, L"OledFps", WS_POPUP, x, y, w, h, nullptr, nullptr, hi, nullptr);
    if (!S.hwnd) return;
    S.born = GetTickCount64(); SetTimer(S.hwnd, 1, 300, nullptr);
    int pref = 2;     // DWMWCP_ROUND (Windows 11): esquinas redondeadas
    DwmSetWindowAttribute(S.hwnd, 33, &pref, sizeof pref);
    ShowWindow(S.hwnd, SW_SHOW);
    SetForegroundWindow(S.hwnd);
}

// Prueba: dibuja el menu en un BMP.
bool PopupSnapshot(HINSTANCE hi, const std::vector<PopupItem>& items, const wchar_t* path) {
    POINT p = {800, 700};
    ShowTrayPopup(hi, p, items, nullptr);
    S.keep = true;
    if (!S.hwnd) return false;
    S.hot = 1;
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
    DestroyWindow(S.hwnd);
    return ok;
}
