// OledFps - detectar si el equipo esta reproduciendo audio (llamada, musica) sin permisos especiales
#pragma once
#include <windows.h>

class AudioMeter {
public:
    ~AudioMeter() { Release(); }
    // Pico de salida del dispositivo de reproduccion predeterminado, 0..1; negativo si no se pudo leer.
    float Peak();
private:
    void Release();
    void* meter_ = nullptr;      // IAudioMeterInformation*
    ULONGLONG acquiredAt_ = 0;
};
