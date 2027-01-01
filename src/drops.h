// OledFps - campo de gotas de pixeles (lo usan el protector y la vista previa)
#pragma once
#include <windows.h>
#include <vector>
#include <cstdint>

struct Drop { float x, y, speed; int len; float hue; };

class DropField {
public:
    // cols x rows celdas; con rainbow los colores siguen el ancho de la pantalla (cascada de arcoiris)
    void Init(int cols, int rows, int count, uint32_t seed, bool rainbow);
    // borra la huella de todas las gotas, las mueve dt segundos y las dibuja (cp = lado de cada celda en px)
    void Update(HDC dc, int cp, float dt);
    int cols() const { return cols_; }
    int rows() const { return rows_; }
private:
    float Rand();
    void Respawn(Drop& d, bool initial);
    std::vector<Drop> d_;
    int cols_ = 1, rows_ = 1;
    bool rainbow_ = false;
    uint32_t rng_ = 1;
};
