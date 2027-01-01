#include "pad.h"
#include <hidusage.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#pragma comment(lib, "hid.lib")
void ConsolePrint(const char* fmt, ...);

// Estructura de XINPUT_STATE (para no depender del encabezado ni del import)
struct XGamepad { WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };
struct XState { DWORD packet; XGamepad pad; };

bool PadWatcher::Init(HWND hwnd, int deadzonePct) {
    hwnd_ = hwnd;
    dz_ = deadzonePct;
    bool ok = true;
    xinput_ = LoadLibraryW(L"xinput1_4.dll");
    if (xinput_) xget_ = (XGetState)GetProcAddress(xinput_, "XInputGetState");
    return ok;
}

void PadWatcher::Shutdown() {
    Enable(false);
    if (xinput_) { FreeLibrary(xinput_); xinput_ = nullptr; xget_ = nullptr; }
    devs_.clear();
}

void PadWatcher::Mark(const char* src) {
    last_ = GetTickCount64();
    if (verbose_) ConsolePrint("[%llu] actividad: %s\n", last_, src);
}

PadWatcher::Dev& PadWatcher::GetDev(HANDLE h) {
    Dev& d = devs_[h];
    if (d.inited) return d;
    d.inited = true;
    RID_DEVICE_INFO info = {}; info.cbSize = sizeof info; UINT sz = sizeof info;
    if (GetRawInputDeviceInfoW(h, RIDI_DEVICEINFO, &info, &sz) > 0 && info.dwType == RIM_TYPEHID) {
        d.vid = (WORD)info.hid.dwVendorId;
        d.pid = (WORD)info.hid.dwProductId;
    }
    UINT n = 0;
    GetRawInputDeviceInfoW(h, RIDI_PREPARSEDDATA, nullptr, &n);
    if (n) {
        d.ppd.resize(n);
        if ((int)GetRawInputDeviceInfoW(h, RIDI_PREPARSEDDATA, d.ppd.data(), &n) <= 0) d.ppd.clear();
    }
    if (!d.ppd.empty()) {
        PHIDP_PREPARSED_DATA ppd = (PHIDP_PREPARSED_DATA)d.ppd.data();
        HIDP_CAPS caps;
        if (HidP_GetCaps(ppd, &caps) == HIDP_STATUS_SUCCESS) {
            USHORT nb = caps.NumberInputButtonCaps, nv = caps.NumberInputValueCaps;
            std::vector<HIDP_BUTTON_CAPS> bc(nb ? nb : 1);
            std::vector<HIDP_VALUE_CAPS> vc(nv ? nv : 1);
            if (nb && HidP_GetButtonCaps(HidP_Input, bc.data(), &nb, ppd) == HIDP_STATUS_SUCCESS) {
                for (USHORT i = 0; i < nb; i++)
                    if (bc[i].UsagePage == HID_USAGE_PAGE_BUTTON) { d.buttonPages.push_back(bc[i].UsagePage); break; }
            }
            if (nv && HidP_GetValueCaps(HidP_Input, vc.data(), &nv, ppd) == HIDP_STATUS_SUCCESS) {
                for (USHORT i = 0; i < nv; i++) {
                    if (vc[i].UsagePage != HID_USAGE_PAGE_GENERIC) continue;
                    USHORT a = vc[i].IsRange ? vc[i].Range.UsageMin : vc[i].NotRange.Usage;
                    USHORT b = vc[i].IsRange ? vc[i].Range.UsageMax : vc[i].NotRange.Usage;
                    for (USHORT u = a; u <= b; u++) {
                        if (u < HID_USAGE_GENERIC_X || u > HID_USAGE_GENERIC_HATSWITCH) continue;
                        d.axes.push_back({vc[i].UsagePage, u, vc[i].LogicalMin, vc[i].LogicalMax, 0, false});
                    }
                }
            }
        }
    }
    if (verbose_)
        ConsolePrint("mando nuevo: VID %04X PID %04X, ejes %zu, botones %s\n", d.vid, d.pid, d.axes.size(),
               d.buttonPages.empty() ? "no" : "si");
    return d;
}

static inline bool Outside(int v, int center, int dead) { return abs(v - center) > dead; }

// Disposiciones conocidas de PlayStation (VID 0x054C). Devuelve true si el informe
// pertenece a una disposicion conocida; 'active' dice si hay uso real.
//   DS4  USB  0x01 (64 B): LX LY RX RY | botones[3] | L2 R2      (desde byte 1)
//   DS4  BT   0x01 (10 B): igual que USB
//   DS4  BT   0x11 (78 B): igual, empezando en el byte 3
//   DualSense USB 0x01 (64 B): LX LY RX RY L2 R2 cnt | botones[4] (desde byte 1)
//   DualSense BT 0x31 (78 B): igual, empezando en el byte 2
static bool SonyLayout(const PadWatcher* /*unused*/, WORD pid, const BYTE* r, DWORD n, bool* active, int dz) {
    bool dualsense = pid == 0x0CE6 || pid == 0x0DF2;
    bool ds4 = pid == 0x05C4 || pid == 0x09CC || pid == 0x0BA0;
    if (!dualsense && !ds4) return false;
    const BYTE* p = nullptr;
    bool ds = dualsense;
    if (r[0] == 0x01 && n >= 10 && n < 70) p = r + 1;
    else if (r[0] == 0x11 && n >= 12 && ds4) p = r + 3;
    else if (r[0] == 0x31 && n >= 12 && dualsense) p = r + 2;
    else return false;
    if (r[0] == 0x01 && n == 10) ds = false;          // informe BT simple: disposicion tipo DS4
    int dead = 128 * dz / 100;
    int lx = p[0], ly = p[1], rx = p[2], ry = p[3];
    int l2, r2, b0, b1, b2;
    if (ds) { l2 = p[4]; r2 = p[5]; b0 = p[7]; b1 = p[8]; b2 = p[9] & 0x07; }
    else    { b0 = p[4]; b1 = p[5]; b2 = p[6] & 0x03; l2 = p[7]; r2 = p[8]; }
    bool a = Outside(lx, 128, dead) || Outside(ly, 128, dead) || Outside(rx, 128, dead) || Outside(ry, 128, dead);
    a = a || l2 > dead || r2 > dead;
    a = a || (b0 & 0x0F) < 8 || (b0 & 0xF0) || b1 || b2;   // cruceta (8 = neutro), botones
    *active = a;
    return true;
}

bool PadWatcher::AnalyzeSony(const Dev& d, const BYTE* r, DWORD n, const char** why) {
    bool act = false;
    if (!SonyLayout(this, d.pid, r, n, &act, dz_)) return false;
    if (act) *why = "PlayStation (HID)";
    return act;
}

bool PadWatcher::AnalyzeGeneric(Dev& d, BYTE* r, DWORD n, const char** why) {
    if (d.ppd.empty()) return false;
    PHIDP_PREPARSED_DATA ppd = (PHIDP_PREPARSED_DATA)d.ppd.data();
    if (!d.buttonPages.empty()) {
        USAGE usages[64]; ULONG len = 64;
        if (HidP_GetUsages(HidP_Input, HID_USAGE_PAGE_BUTTON, 0, usages, &len, ppd, (PCHAR)r, n) == HIDP_STATUS_SUCCESS && len > 0) {
            *why = "boton (HID generico)";
            return true;
        }
    }
    for (auto& a : d.axes) {
        ULONG v = 0;
        if (HidP_GetUsageValue(HidP_Input, a.page, 0, a.usage, &v, ppd, (PCHAR)r, n) != HIDP_STATUS_SUCCESS) continue;
        double range = (double)a.lmax - (double)a.lmin;
        if (range <= 0) continue;
        if (a.usage == HID_USAGE_GENERIC_HATSWITCH) {        // fuera de rango = neutro
            if ((LONG)v >= a.lmin && (LONG)v <= a.lmax) { *why = "cruceta (HID generico)"; return true; }
            continue;
        }
        if (!a.haveBase) { a.baseline = (double)v; a.haveBase = true; continue; }  // reposo = primer valor visto
        if (fabs((double)v - a.baseline) > range * dz_ / 100.0 * 0.5 + range * 0.02) {
            *why = "eje (HID generico)";
            return true;
        }
    }
    return false;
}

void PadWatcher::OnRawInput(HRAWINPUT h) {
    // Un mando en reposo envia cientos de informes por segundo: se muestrea como mucho
    // una vez por tick del reloj (~15 ms), suficiente para detectar uso real.
    ULONGLONG t = GetTickCount64();
    if (!verbose_ && t == lastSample_) return;
    lastSample_ = t;

    alignas(8) BYTE buf[512];
    UINT size = sizeof buf;
    UINT got = GetRawInputData(h, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER));
    if (got == (UINT)-1) return;
    RAWINPUT* ri = (RAWINPUT*)buf;
    if (ri->header.dwType != RIM_TYPEHID) return;
    Dev& d = GetDev(ri->header.hDevice);
    DWORD sz = ri->data.hid.dwSizeHid, cnt = ri->data.hid.dwCount;
    for (DWORD i = 0; i < cnt; i++) {
        BYTE* rep = ri->data.hid.bRawData + i * sz;
        const char* why = nullptr;
        bool act = false;
        if (d.vid == 0x054C && SonyLayout(this, d.pid, rep, sz, &act, dz_)) {
            if (act) { Mark("PlayStation (HID)"); return; }
            continue;
        }
        if (AnalyzeGeneric(d, rep, sz, &why)) { Mark(why); return; }
    }
}

void PadWatcher::PollXInput() {
    if (!xget_) return;
    for (DWORD i = 0; i < 4; i++) {
        XState s = {};
        if (xget_(i, &s) != ERROR_SUCCESS) continue;
        const XGamepad& g = s.pad;
        int dzL = 32767 * dz_ / 100, dzR = dzL;
        bool a = (g.buttons & 0xF3FF) != 0 || g.lt > 40 || g.rt > 40 ||
                 Outside(g.lx, 0, dzL) || Outside(g.ly, 0, dzL) || Outside(g.rx, 0, dzR) || Outside(g.ry, 0, dzR);
        if (a) { Mark("XInput"); return; }
    }
}

void PadWatcher::Enable(bool on) {
    if (on == enabled_ || !hwnd_) return;
    RAWINPUTDEVICE rid[2] = {};
    for (int i = 0; i < 2; i++) {
        rid[i].usUsagePage = HID_USAGE_PAGE_GENERIC;
        rid[i].usUsage = i == 0 ? HID_USAGE_GENERIC_GAMEPAD : HID_USAGE_GENERIC_JOYSTICK;
        rid[i].dwFlags = on ? RIDEV_INPUTSINK : RIDEV_REMOVE;   // recibir aunque no tengamos el foco
        rid[i].hwndTarget = on ? hwnd_ : nullptr;
    }
    if (RegisterRawInputDevices(rid, 2, sizeof(RAWINPUTDEVICE))) {
        enabled_ = on;
        if (on) enabledSince_ = GetTickCount64();
    }
}
