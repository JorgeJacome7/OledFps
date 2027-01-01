#include "gpu.h"
#include <dxgi1_4.h>
#pragma comment(lib, "dxgi.lib")

bool GpuInfo::InitVram() {
    vramTried_ = true;
    IDXGIFactory1* f = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) return false;
    IDXGIAdapter3* best = nullptr; SIZE_T bestMem = 0;
    for (UINT i = 0;; i++) {
        IDXGIAdapter1* a = nullptr;
        if (f->EnumAdapters1(i, &a) == DXGI_ERROR_NOT_FOUND) break;
        DXGI_ADAPTER_DESC1 d; a->GetDesc1(&d);
        IDXGIAdapter3* a3 = nullptr;
        if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(&a3)))) {
            // la GPU dedicada (la de mas VRAM propia) gana sobre la integrada
            if (!best || d.DedicatedVideoMemory > bestMem) { if (best) best->Release(); best = a3; bestMem = d.DedicatedVideoMemory; }
            else a3->Release();
        }
        a->Release();
    }
    f->Release();
    adapter_ = best;
    return best != nullptr;
}

bool GpuInfo::InitNvml() {
    nvmlTried_ = true;
    nvml_ = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);   // la instala el driver NVIDIA
    if (!nvml_) return false;
    auto init = (FnInit)GetProcAddress(nvml_, "nvmlInit_v2");
    auto handle = (FnHandle)GetProcAddress(nvml_, "nvmlDeviceGetHandleByIndex_v2");
    nvmlTemp_ = (FnTemp)GetProcAddress(nvml_, "nvmlDeviceGetTemperature");
    nvmlShut_ = (FnShut)GetProcAddress(nvml_, "nvmlShutdown");
    if (!init || !handle || !nvmlTemp_ || init() != 0 || handle(0, &nvmlDev_) != 0) {
        FreeLibrary(nvml_); nvml_ = nullptr; nvmlTemp_ = nullptr; nvmlDev_ = nullptr;
        return false;
    }
    return true;
}

GpuStats GpuInfo::Query(bool wantVram, bool wantTemp) {
    GpuStats s;
    if (wantVram) {
        if (!vramTried_) InitVram();
        if (adapter_) {
            DXGI_QUERY_VIDEO_MEMORY_INFO m = {};
            if (SUCCEEDED(((IDXGIAdapter3*)adapter_)->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &m))) {
                s.vramOk = true;
                s.vramUsedMB = m.CurrentUsage / 1048576.0;
                s.vramBudgetMB = m.Budget / 1048576.0;
            }
        }
    }
    if (wantTemp) {
        if (!nvmlTried_) InitNvml();
        unsigned t = 0;
        if (nvml_ && nvmlTemp_(nvmlDev_, 0, &t) == 0) { s.tempOk = true; s.tempC = (int)t; }
    }
    return s;
}

void GpuInfo::Shutdown() {
    if (adapter_) { ((IDXGIAdapter3*)adapter_)->Release(); adapter_ = nullptr; }
    if (nvml_) { if (nvmlShut_) nvmlShut_(); FreeLibrary(nvml_); nvml_ = nullptr; }
    vramTried_ = nvmlTried_ = false;
}
