// OledFps - campo de gotas de pixeles (lo usan el protector y la vista previa).
// Dibuja en una superficie propia de 32 bits con los bordes suavizados y copia a pantalla solo lo que cambio.
#pragma once
#include <windows.h>
#include <vector>
#include <cstdint>

struct DropParams {
    int w = 0, h = 0;          // tamano de la superficie en pixeles reales
    int count = 6;             // gotas en total (una gota ocupa una columna de celdas)
    int cell = 4;              // lado de cada celda en pixeles
    int style = 0;             // 0 = puntos (una celda por punto), 1 = estela continua
    int round = 70;            // 0 = cuadrado, 100 = circulo (en la estela: borde duro o difuminado)
    bool rainbow = false;      // el color sigue la posicion horizontal (cascada de arcoiris)
    uint32_t seed = 1;
};

// celda automatica: ~4 px en 1080p, proporcional en pantallas mas grandes (4K queda en 8 px)
inline int ResolveCell(int cfgCell, int monitorHeight) {
    if (cfgCell > 0) return cfgCell;
    int c = (int)(4.0 * monitorHeight / 1080.0 + 0.5);
    return c < 3 ? 3 : (c > 16 ? 16 : c);
}

class DropField {
public:
    DropField() = default;
    ~DropField();
    DropField(const DropField&) = delete;
    DropField& operator=(const DropField&) = delete;
    bool Init(const DropParams& p);
    void Update(float dt);                       // mueve y dibuja en la superficie
    void Blit(HDC dst, int dx, int dy);          // copia a la ventana lo que cambio desde la ultima vez
    void BlitAll(HDC dst, int dx, int dy);
private:
    struct Drop { float x, y, speed; int len; float hue; };
    float Rand();
    void Respawn(Drop& d, bool initial);
    void Erase(const Drop& d);
    void DrawDots(const Drop& d);
    void DrawStreak(const Drop& d);
    void Mark(int col, int top, int bot);
    DropParams p_;
    int cols_ = 1, rows_ = 1;
    std::vector<Drop> d_;
    std::vector<uint8_t> spr_;                   // alfa del punto (cell x cell)
    std::vector<uint8_t> prof_;                  // perfil horizontal de la estela (cell)
    std::vector<uint32_t> lut_;                  // color por (tono 0..359, brillo 0..63)
    std::vector<int> dTop_, dBot_;               // rango vertical modificado por columna
    uint32_t* px_ = nullptr;
    HDC dc_ = nullptr; HBITMAP bmp_ = nullptr, old_ = nullptr;
    uint32_t rng_ = 1;
};
