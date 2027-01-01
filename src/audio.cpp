#include "audio.h"
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audiopolicy.h>

void AudioMeter::Release() {
    if (meter_) { ((IAudioMeterInformation*)meter_)->Release(); meter_ = nullptr; }
}

float AudioMeter::Peak() {
    ULONGLONG now = GetTickCount64();
    if (meter_ && now - acquiredAt_ > 30000) Release();      // el dispositivo predeterminado puede cambiar
    if (!meter_) {
        IMMDeviceEnumerator* en = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&en)))) return -1;
        IMMDevice* dev = nullptr;
        HRESULT hr = en->GetDefaultAudioEndpoint(eRender, eConsole, &dev);
        en->Release();
        if (FAILED(hr)) return -1;
        IAudioMeterInformation* m = nullptr;
        hr = dev->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr, (void**)&m);
        dev->Release();
        if (FAILED(hr)) return -1;
        meter_ = m;
        acquiredAt_ = now;
    }
    float p = 0;
    if (FAILED(((IAudioMeterInformation*)meter_)->GetPeakValue(&p))) { Release(); return -1; }
    return p;
}
