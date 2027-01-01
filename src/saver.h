// OledFps - protector de pantalla para OLED
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include "config.h"
#include "pad.h"
#include "audio.h"

struct MonitorInfo {
    HMONITOR h;
    RECT rc;
    std::wstring name;   // \\.\DISPLAYn
    bool primary;
};
std::vector<MonitorInfo> ListMonitors();

void ShowAllTaskbars();    // recupera las barras de tareas ocultas por esta app

class Saver {
public:
    enum State { Idle, Showing, Black, ScreenOff };

    void Init(HWND owner, const Config* cfg, PadWatcher* pad);
    void Shutdown();
    void RestoreTaskbars();
    void Reload();                 // aplicar cambios de configuracion
    void OnIdleTimer();            // cada ~1 s
    void OnRawInput(HRAWINPUT h);  // teclado/mouse mientras el protector esta puesto (WM_INPUT)
    void OnAnimTimer();            // cada 1/fps s mientras esta activo
    void ActivateNow();            // probar (ignora condiciones y tiempos)
    void Dismiss();
    void SetPaused(bool p);
    bool Paused() const { return paused_; }
    State state() const { return state_; }
    std::wstring StatusText() const;   // para la bandeja

    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);

private:
    struct Drop { float x, y, speed; int len; float hue; };
    struct Win {
        HWND hwnd; RECT rc; std::vector<Drop> drops; int cols, rows;
    };
    ULONGLONG IdleMs() const;
    bool TargetsAllMonitors(const std::vector<MonitorInfo>& all, const std::vector<MonitorInfo>& targets) const;
    std::vector<MonitorInfo> Targets() const;
    bool MonitorBusyFullscreen(const MonitorInfo& m) const;
    bool DisplayRequested() const;
    bool DesktopOnly(const MonitorInfo& m) const;
    bool InAnimatedList(const MonitorInfo& m) const;
    void UpdateTaskbar();
    std::vector<HWND> hiddenBars_;
    void Show(const std::vector<MonitorInfo>& targets, bool forced);
    void Destroy();
    void Respawn(Win& w, Drop& d, bool initial);
    void TurnScreenOff();
    void WakeScreen();
    void SetTimers(bool fast);

    HWND owner_ = nullptr;
    const Config* cfg_ = nullptr;
    PadWatcher* pad_ = nullptr;
    State state_ = Idle;
    bool paused_ = false;
    bool blockedByRequest_ = false;
    bool blockedByFullscreen_ = false;
    bool forced_ = false;
    bool screenOffSent_ = false;
    bool fast_ = false;
    ULONGLONG shownAt_ = 0;
    DWORD inputAtShow_ = 0;
    POINT cur0_ = {0, 0}, curLast_ = {0, 0};
    bool kmRaw_ = false, rawDismiss_ = false;
    float moveAccum_ = 0;
    ULONGLONG moveTick_ = 0;
    void RegisterKM(bool on);
    std::wstring lastBlock_;
    void Log(const wchar_t* fmt, ...) const;
    std::vector<Win> wins_;
    unsigned rng_ = 0x9E3779B9u;
    float Rand();
    float t_ = 0;
    AudioMeter audio_;
    ULONGLONG lastAudio_ = 0;
};
