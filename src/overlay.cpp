#include "overlay.h"
#include "saver.h"   // ListMonitors
#include <cstdio>
#include <cstdlib>
#include <algorithm>

static const wchar_t* kClass = L"OledFpsOverlayWnd";

bool Overlay::Init(HINSTANCE hi) {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = hi;
    wc.lpszClassName = kClass;
    RegisterClassW(&wc);
    // WS_EX_TRANSPARENT + LAYERED: los clics atraviesan; NOACTIVATE/TOOLWINDOW: sin foco ni boton en la barra
    hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                            kClass, L"OledFpsOverlay", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, hi, nullptr);
    return hwnd_ != nullptr;
}

void Overlay::Shutdown() {
    if (hwnd_) DestroyWindow(hwnd_);
    hwnd_ = nullptr;
    if (font_) DeleteObject(font_);
    if (bmp_) DeleteObject(bmp_);
    if (mem_) DeleteDC(mem_);
    font_ = nullptr; bmp_ = nullptr; mem_ = nullptr;
}

void Overlay::Apply(const Config& cfg) {
    cfg_ = cfg;
    if (font_) DeleteObject(font_);
    font_ = CreateFontW(-cfg.fontPx, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                        CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    if (!mem_) mem_ = CreateCompatibleDC(nullptr);
    SelectObject(mem_, font_);
    // tamano fijo segun el texto mas ancho de las lineas activas, para que no salte de lugar
    SIZE a = {}, b = {}, c = {};
    const wchar_t* s1 = L"FPS 0000"; const wchar_t* s2 = L"1% low 0000"; const wchar_t* s3 = L"VRAM 00.0/00.0 GB";
    GetTextExtentPoint32W(mem_, s1, (int)wcslen(s1), &a);
    GetTextExtentPoint32W(mem_, s2, (int)wcslen(s2), &b);
    GetTextExtentPoint32W(mem_, s3, (int)wcslen(s3), &c);
    int pad = cfg.fontPx / 3;
    lineCount_ = 1 + (cfg.showLow ? 1 : 0) + (cfg.showVram ? 1 : 0) + (cfg.showTemp ? 1 : 0);
    int wmax = a.cx;
    if (cfg.showLow) wmax = std::max<int>(wmax, b.cx);
    if (cfg.showVram) wmax = std::max<int>(wmax, c.cx);
    graphH_ = cfg.showGraph ? cfg.fontPx * 2 : 0;
    if (graphH_) wmax = std::max<int>(wmax, cfg.fontPx * 7);
    w_ = wmax + pad * 2;
    h_ = a.cy * lineCount_ + pad * 2 + (graphH_ ? graphH_ + pad : 0);
    if (bmp_) DeleteObject(bmp_);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w_;
    bi.bmiHeader.biHeight = -h_;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    bmp_ = CreateDIBSection(mem_, &bi, DIB_RGB_COLORS, &bits_, nullptr, 0);
    SelectObject(mem_, bmp_);
    SelectObject(mem_, font_);
    Place();
    lastKey_.clear();
}

void Overlay::Place() {
    auto mons = ListMonitors();
    if (mons.empty()) return;
    const MonitorInfo* m = nullptr;
    const std::wstring& sel = cfg_.overlayMonitor;
    if (_wcsicmp(sel.c_str(), L"principal") != 0) {
        int idx = _wtoi(sel.c_str());
        if (idx >= 1 && idx <= (int)mons.size() && sel.find(L'\\') == std::wstring::npos) m = &mons[idx - 1];
        else for (auto& x : mons) if (_wcsicmp(x.name.c_str(), sel.c_str()) == 0) m = &x;
    }
    if (!m) for (auto& x : mons) if (x.primary) m = &x;
    if (!m) m = &mons[0];
    bool right = cfg_.corner == 1 || cfg_.corner == 3;
    bool bottom = cfg_.corner == 2 || cfg_.corner == 3;
    pos_.x = right ? m->rc.right - cfg_.margin - w_ : m->rc.left + cfg_.margin;
    pos_.y = bottom ? m->rc.bottom - cfg_.margin - h_ : m->rc.top + cfg_.margin;
}

void Overlay::Show(bool show) {
    visible_ = show;
    if (!hwnd_) return;
    if (show) {
        Place();
        lastKey_.clear();
        SetWindowPos(hwnd_, HWND_TOPMOST, pos_.x, pos_.y, w_, h_, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        ShowWindow(hwnd_, SW_HIDE);
    }
}

void Overlay::Update(const FpsSample& s, const GpuStats& g, const std::wstring& message) {
    if (!visible_ || !hwnd_ || !bits_) return;
    std::vector<std::wstring> lines;
    wchar_t b[64];
    if (!message.empty()) lines.push_back(message);
    else {
        if (s.valid) swprintf_s(b, L"FPS %.0f", s.fps); else wcscpy_s(b, L"FPS --");
        lines.push_back(b);
        if (cfg_.showLow) {
            if (s.valid && s.low1 > 0) swprintf_s(b, L"1%% low %.0f", s.low1); else wcscpy_s(b, L"1% low --");
            lines.push_back(b);
        }
        if (cfg_.showVram) {
            if (g.vramOk) swprintf_s(b, L"VRAM %.1f/%.1f GB", g.vramUsedMB / 1024.0, g.vramBudgetMB / 1024.0);
            else wcscpy_s(b, L"VRAM --");
            lines.push_back(b);
        }
        if (cfg_.showTemp) {
            if (g.tempOk) swprintf_s(b, L"GPU %d\u00B0C", g.tempC); else wcscpy_s(b, L"GPU --\u00B0C");
            lines.push_back(b);
        }
    }
    std::vector<float> graph;
    if (cfg_.showGraph && message.empty() && s.valid) graph = s.frameMs;
    // sin cambios visibles: solo mantener la ventana por encima
    std::wstring key;
    for (auto& l : lines) key += l + L"|";
    for (float f : graph) key += (wchar_t)(int)(f * 4 + 1);
    if (key == lastKey_) {
        SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return;
    }
    lastKey_ = key;
    Render(lines, graph);
}

void Overlay::Render(const std::vector<std::wstring>& lines, const std::vector<float>& graph) {
    // 1) texto blanco sobre negro; 2) la luminosidad del texto pasa a ser la opacidad del color elegido
    //    sobre un fondo oscuro semitransparente para que se lea sobre cualquier juego.
    RECT all = {0, 0, w_, h_};
    FillRect(mem_, &all, (HBRUSH)GetStockObject(BLACK_BRUSH));
    SetBkMode(mem_, TRANSPARENT);
    SetTextColor(mem_, RGB(255, 255, 255));
    int pad = cfg_.fontPx / 3;
    TEXTMETRICW tm; GetTextMetricsW(mem_, &tm);
    for (size_t i = 0; i < lines.size() && (int)i < lineCount_; i++)
        TextOutW(mem_, pad, pad + (int)i * tm.tmHeight, lines[i].c_str(), (int)lines[i].size());
    GdiFlush();
    const BYTE bg = (BYTE)(cfg_.opacityPct * 255 / 100);
    const unsigned cr = (cfg_.color >> 16) & 0xFF, cg = (cfg_.color >> 8) & 0xFF, cb = cfg_.color & 0xFF;
    DWORD* px = (DWORD*)bits_;
    for (int i = 0; i < w_ * h_; i++) {
        unsigned cov = px[i] & 0xFF;                          // el texto es gris: B == G == R
        BYTE al = (BYTE)(bg + (cov * (255 - bg)) / 255);
        px[i] = ((DWORD)al << 24) | ((DWORD)(cov * cr / 255) << 16) | ((DWORD)(cov * cg / 255) << 8) | (cov * cb / 255);
    }
    if (graphH_ && !graph.empty()) {
        // barras: una por fotograma; altura proporcional al tiempo (40 ms = altura completa)
        int top = pad + tm.tmHeight * lineCount_ + pad / 2, gh = graphH_;
        int gw = w_ - pad * 2, n = (int)graph.size();
        for (int x = 0; x < gw; x++) {
            int idx = (int)((long long)x * n / gw);
            float ms = graph[idx];
            int bh = std::min(gh, (int)(ms / 40.0f * gh) + 1);
            DWORD col = ms <= 20.0f ? 0xFF50DC8C : ms <= 33.4f ? 0xFFF0C83C : 0xFFF05050;   // ARGB opaco
            for (int y = gh - bh; y < gh; y++) px[(top + y) * w_ + pad + x] = col;
        }
    }
    POINT src = {0, 0}, dst = pos_;
    SIZE sz = {w_, h_};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd_, nullptr, &dst, &sz, mem_, &src, 0, &bf, ULW_ALPHA);
}
