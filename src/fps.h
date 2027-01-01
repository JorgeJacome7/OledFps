// OledFps - captura de FPS con PresentMon (ETW, sin inyectarse en los juegos)
#pragma once
#include <windows.h>
#include <memory>
#include <thread>
#include <deque>
#include <unordered_map>
#include <vector>
#include <string>

struct PMTraceConsumer;
struct PMTraceSession;

struct FpsSample {
    bool valid = false;       // hay un proceso con fotogramas recientes
    double fps = 0;
    double low1 = 0;          // 1% low (promedio del 1% peor de los fotogramas de la ventana)
    DWORD pid = 0;
    std::wstring exe;
    std::vector<float> frameMs;   // ultimos tiempos de fotograma (para la grafica)
};

class FpsCounter {
public:
    FpsCounter();
    ~FpsCounter();
    // Devuelve 0 si arranco; si no, el codigo de error de Windows (5 = sin permisos).
    ULONG Start(int lowWindowSec);
    void Stop();
    bool Running() const { return running_; }
    FpsSample Poll();                      // vaciar la cola de eventos y calcular
private:
    struct History { std::deque<uint64_t> t; };   // QPC de cada fotograma mostrado
    std::unique_ptr<PMTraceConsumer> consumer_;
    std::unique_ptr<PMTraceSession> session_;
    std::thread thread_;
    bool running_ = false;
    int lowSec_ = 30;
    std::unordered_map<DWORD, History> hist_;
    std::unordered_map<DWORD, std::wstring> names_;
    DWORD selfPid_ = 0;
    std::wstring ExeName(DWORD pid);
};
