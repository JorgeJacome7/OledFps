// Carga de prueba: ventana pequena que presenta con D3D11 (flip model) para generar eventos de presentacion.
// Uso: present_load.exe [segundos=60] [fps_objetivo=0 (sin limite, con vsync)]
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <cstdlib>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "user32.lib")

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int) {
    int argc; wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    int seconds = argc > 1 ? _wtoi(argv[1]) : 60;
    int target = argc > 2 ? _wtoi(argv[2]) : 0;
    WNDCLASSW wc = {}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = hi; wc.lpszClassName = L"PresentLoad";
    RegisterClassW(&wc);
    HWND w = CreateWindowW(L"PresentLoad", L"Carga de prueba (OledFps)", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 200, 200, 420, 260, nullptr, nullptr, hi, nullptr);
    DXGI_SWAP_CHAIN_DESC1 sd = {}; sd.Width = 400; sd.Height = 200; sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ID3D11Device* dev; ID3D11DeviceContext* ctx;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx))) return 1;
    IDXGIDevice* dxd; dev->QueryInterface(IID_PPV_ARGS(&dxd));
    IDXGIAdapter* ad; dxd->GetAdapter(&ad);
    IDXGIFactory2* fac; ad->GetParent(IID_PPV_ARGS(&fac));
    IDXGISwapChain1* sc;
    if (FAILED(fac->CreateSwapChainForHwnd(dev, w, &sd, nullptr, nullptr, &sc))) return 2;
    ULONGLONG end = GetTickCount64() + seconds * 1000ull;
    LARGE_INTEGER f, t0, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
    long long n = 0;
    while (GetTickCount64() < end) {
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        ID3D11Texture2D* bb; sc->GetBuffer(0, IID_PPV_ARGS(&bb));
        ID3D11RenderTargetView* rtv; dev->CreateRenderTargetView(bb, nullptr, &rtv);
        float c[4] = {(n % 120) / 120.0f, 0.2f, 0.4f, 1}; ctx->ClearRenderTargetView(rtv, c);
        rtv->Release(); bb->Release();
        sc->Present(target ? 0 : 1, 0);
        n++;
        if (target) { // pacing simple
            QueryPerformanceCounter(&t);
            double due = (double)n / target, now = (double)(t.QuadPart - t0.QuadPart) / f.QuadPart;
            if (due > now) Sleep((DWORD)((due - now) * 1000));
        }
    }
    return 0;
}
