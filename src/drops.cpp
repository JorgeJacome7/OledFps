#include "drops.h"
#include <algorithm>
#include <cmath>

static COLORREF Hsv(float h, float s, float v) {
    float c = v * s, x = c * (1 - fabsf(fmodf(h / 60.0f, 2) - 1)), m = v - c, r = 0, g = 0, b = 0;
    switch ((int)(h / 60.0f) % 6) {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x; break;
    }
    return RGB((int)((r + m) * 255), (int)((g + m) * 255), (int)((b + m) * 255));
}

float DropField::Rand() {  // xorshift, suficiente para efectos visuales
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    return (rng_ & 0xFFFFFF) / 16777216.0f;
}

void DropField::Respawn(Drop& d, bool initial) {
    d.x = (float)(int)(Rand() * cols_);
    d.len = 6 + (int)(Rand() * 8);
    d.speed = 2.5f + Rand() * 5.0f;            // celdas por segundo
    d.hue = rainbow_ ? fmodf(d.x / (float)cols_ * 360.0f + (Rand() - 0.5f) * 30.0f + 360.0f, 360.0f) : Rand() * 360.0f;
    d.y = initial ? Rand() * (float)rows_ : -(float)d.len - Rand() * 40.0f;   // empiezan escalonadas
}

void DropField::Init(int cols, int rows, int count, uint32_t seed, bool rainbow) {
    cols_ = std::max(1, cols); rows_ = std::max(1, rows);
    rng_ = seed ? seed : 1;
    rainbow_ = rainbow;
    d_.assign(std::max(0, count), Drop{});
    for (auto& d : d_) Respawn(d, true);
}

void DropField::Update(HDC dc, int cp, float dt) {
    // 1) borrar todas las huellas anteriores (asi dos gotas en la misma columna no se pisan)
    SetBkColor(dc, RGB(0, 0, 0));
    for (auto& d : d_) {
        int x = (int)d.x * cp;
        int oy0 = (int)floorf(d.y) - d.len, oy1 = (int)floorf(d.y);
        RECT er = {x, std::max(0, oy0 * cp), x + cp, std::max(0, (oy1 + 1) * cp)};
        if (er.bottom > er.top) ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &er, nullptr, 0, nullptr);
    }
    // 2) mover y dibujar
    for (auto& d : d_) {
        d.y += d.speed * dt;
        d.hue = fmodf(d.hue + 12.0f * dt, 360.0f);     // el color cambia con el tiempo
        if ((int)floorf(d.y) - d.len > rows_) { Respawn(d, false); continue; }
        int x = (int)d.x * cp;
        // cabeza tenue (maximo ~30% de brillo) que se apaga hacia la cola
        for (int i = 0; i < d.len; i++) {
            int cy = (int)floorf(d.y) - i;
            if (cy < 0 || cy >= rows_) continue;
            float f = 1.0f - (float)i / d.len;
            COLORREF c = Hsv(fmodf(d.hue + i * 6.0f, 360.0f), 0.85f, 0.04f + 0.26f * f * f);
            RECT cr = {x, cy * cp, x + cp - 1, cy * cp + cp - 1};   // 1 px de separacion
            SetBkColor(dc, c);
            ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &cr, nullptr, 0, nullptr);
        }
    }
}
