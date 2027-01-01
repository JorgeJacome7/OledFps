// OledFps - actividad de mandos (PlayStation por HID, y XInput como respaldo)
#pragma once
#include <windows.h>
#include <map>
#include <vector>

class PadWatcher {
public:
    // deadzonePct: % del recorrido de sticks/gatillos que se ignora (ruido en reposo)
    bool Init(HWND hwnd, int deadzonePct);
    void Shutdown();
    // Registrar/quitar la recepcion de informes HID: un mando conectado envia cientos por segundo
    // aunque este quieto, asi que solo se escucha cuando hace falta (ver Saver::OnIdleTimer).
    void Enable(bool on);
    bool EnabledFor(ULONGLONG ms) const { return enabled_ && GetTickCount64() - enabledSince_ >= ms; }
    void OnRawInput(HRAWINPUT h);      // desde WM_INPUT
    void PollXInput();                 // llamar ~1 vez por segundo
    ULONGLONG LastActivityTick() const { return last_; }  // GetTickCount64; 0 = nunca
    void SetVerbose(bool v) { verbose_ = v; }

private:
    struct Dev {
        WORD vid = 0, pid = 0;
        std::vector<BYTE> ppd;        // datos preparsed del HID
        struct Axis { USHORT page, usage; LONG lmin, lmax; double baseline; bool haveBase; };
        std::vector<Axis> axes;
        std::vector<USHORT> buttonPages;
        bool inited = false;
    };
    Dev& GetDev(HANDLE h);
    bool AnalyzeSony(const Dev& d, const BYTE* r, DWORD n, const char** why);
    bool AnalyzeGeneric(Dev& d, BYTE* r, DWORD n, const char** why);
    void Mark(const char* src);

    HWND hwnd_ = nullptr;
    int dz_ = 20;
    bool verbose_ = false;
    bool enabled_ = false;
    ULONGLONG enabledSince_ = 0;
    ULONGLONG last_ = 0;
    ULONGLONG lastSample_ = 0;
    std::map<HANDLE, Dev> devs_;
    HMODULE xinput_ = nullptr;
    typedef DWORD(WINAPI* XGetState)(DWORD, void*);
    XGetState xget_ = nullptr;
};
