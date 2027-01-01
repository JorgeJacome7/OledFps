// OledFps - VRAM (DXGI) y temperatura de GPU (NVML si hay NVIDIA). Todo opcional y bajo demanda.
#pragma once
#include <windows.h>

struct GpuStats {
    bool vramOk = false;
    double vramUsedMB = 0, vramBudgetMB = 0;
    bool tempOk = false;
    int tempC = 0;
};

class GpuInfo {
public:
    ~GpuInfo() { Shutdown(); }
    GpuStats Query(bool wantVram, bool wantTemp);
    void Shutdown();      // libera DLLs cuando nada de esto esta activado
private:
    bool InitVram();
    bool InitNvml();
    void* adapter_ = nullptr;      // IDXGIAdapter3*
    HMODULE nvml_ = nullptr;
    void* nvmlDev_ = nullptr;
    bool vramTried_ = false, nvmlTried_ = false;
    typedef int (*FnInit)();
    typedef int (*FnHandle)(unsigned, void**);
    typedef int (*FnTemp)(void*, int, unsigned*);
    typedef int (*FnShut)();
    FnTemp nvmlTemp_ = nullptr;
    FnShut nvmlShut_ = nullptr;
};
