// OledFps - ventana transparente, siempre encima y que deja pasar los clics
#pragma once
#include <windows.h>
#include <string>
#include "config.h"
#include "fps.h"
#include "gpu.h"
#include <vector>

class Overlay {
public:
    bool Init(HINSTANCE hi);
    void Shutdown();
    void Apply(const Config& cfg);              // posicion, fuente
    void Show(bool show);
    bool Visible() const { return visible_; }
    void Update(const FpsSample& s, const GpuStats& g, const std::wstring& message);   // redibuja
private:
    void Place();
    void Render(const std::vector<std::wstring>& lines, const std::vector<float>& graph);
    int lineCount_ = 2, graphH_ = 0;
    std::wstring lastKey_;
    HWND hwnd_ = nullptr;
    HFONT font_ = nullptr;
    HDC mem_ = nullptr;
    HBITMAP bmp_ = nullptr;
    void* bits_ = nullptr;
    int w_ = 0, h_ = 0;
    Config cfg_;
    bool visible_ = false;
    POINT pos_ = {0, 0};
};
