#include "drops.h"
#include <algorithm>
#include <cmath>
#include <climits>
#include <cstring>

static uint32_t Hsv(float h, float s, float v) {
    float c = v * s, x = c * (1 - fabsf(fmodf(h / 60.0f, 2) - 1)), m = v - c, r = 0, g = 0, b = 0;
    switch ((int)(h / 60.0f) % 6) {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x; break;
    }
    return ((uint32_t)((r + m) * 255 + 0.5f) << 16) | ((uint32_t)((g + m) * 255 + 0.5f) << 8) | (uint32_t)((b + m) * 255 + 0.5f);
}

DropField::~DropField() {
    if (dc_) { SelectObject(dc_, old_); DeleteObject(bmp_); DeleteDC(dc_); }
}

float DropField::Rand() {  // xorshift: suficiente para efectos visuales
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    return (rng_ & 0xFFFFFF) / 16777216.0f;
}

void DropField::Respawn(Drop& d, bool initial) {
    d.x = (float)(int)(Rand() * cols_);
    d.len = 6 + (int)(Rand() * 8);
    d.speed = 2.5f + Rand() * 5.0f;            // celdas por segundo
    d.hue = p_.rainbow ? fmodf(d.x / (float)cols_ * 360.0f + (Rand() - 0.5f) * 30.0f + 360.0f, 360.0f) : Rand() * 360.0f;
    d.y = initial ? Rand() * (float)rows_ : -(float)d.len - Rand() * 40.0f;   // empiezan escalonadas
}

bool DropField::Init(const DropParams& p) {
    p_ = p;
    p_.w = std::max(1, p.w); p_.h = std::max(1, p.h);
    p_.cell = std::clamp(p.cell, 2, 64); p_.count = std::clamp(p.count, 0, 20000);
    cols_ = std::max(1, p_.w / p_.cell); rows_ = std::max(1, p_.h / p_.cell);
    rng_ = p.seed ? p.seed : 1;
    if (dc_) { SelectObject(dc_, old_); DeleteObject(bmp_); DeleteDC(dc_); dc_ = nullptr; }
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = p_.w; bi.bmiHeader.biHeight = -p_.h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HDC sdc = GetDC(nullptr);
    bmp_ = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    dc_ = CreateCompatibleDC(sdc);
    ReleaseDC(nullptr, sdc);
    if (!bmp_ || !dc_) return false;
    old_ = (HBITMAP)SelectObject(dc_, bmp_);
    px_ = (uint32_t*)bits;
    memset(px_, 0, (size_t)p_.w * p_.h * 4);

    // punto: cuadrado redondeado con borde suavizado (distancia con signo) y una rendija entre celdas
    int cell = p_.cell, gap = cell >= 8 ? 2 : (cell >= 3 ? 1 : 0), ds = std::max(1, cell - gap);
    spr_.assign((size_t)cell * cell, 0);
    float half = ds / 2.0f, r = p_.round / 100.0f * half, c = cell / 2.0f;
    for (int y = 0; y < cell; y++) for (int x = 0; x < cell; x++) {
        // 4x4 muestras por pixel para un borde limpio
        float acc = 0;
        for (int sy = 0; sy < 4; sy++) for (int sx = 0; sx < 4; sx++) {
            float px = x + (sx + 0.5f) / 4 - c, py = y + (sy + 0.5f) / 4 - c;
            float qx = fabsf(px) - (half - r), qy = fabsf(py) - (half - r);
            float sd = sqrtf(std::max(qx, 0.0f) * std::max(qx, 0.0f) + std::max(qy, 0.0f) * std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
            if (sd <= 0) acc += 1;
        }
        spr_[(size_t)y * cell + x] = (uint8_t)(acc / 16.0f * 255 + 0.5f);
    }
    // perfil de la estela: borde duro ... difuminado segun "redondez"
    prof_.assign(cell, 0);
    float k = p_.round / 100.0f;
    for (int x = 0; x < cell; x++) {
        float dist = fabsf(x + 0.5f - c), hard = std::clamp(half - dist + 0.5f, 0.0f, 1.0f);
        float t = std::min(dist / std::max(half, 0.5f), 1.0f), soft = 1 - t * t;
        prof_[x] = (uint8_t)(((1 - k) * hard + k * soft * (hard > 0 ? 1 : 0)) * 255 + 0.5f);
    }
    // tabla de colores: brillo maximo ~30 % para no castigar el OLED
    lut_.assign(360 * 64, 0);
    for (int h = 0; h < 360; h++) for (int v = 0; v < 64; v++) lut_[h * 64 + v] = Hsv((float)h, 0.85f, v / 63.0f * 0.30f);

    dTop_.assign(cols_, INT_MAX); dBot_.assign(cols_, -1);
    d_.assign(p_.count, Drop{});
    for (auto& d : d_) Respawn(d, true);
    // primer cuadro: todo sucio
    for (int i = 0; i < cols_; i++) { dTop_[i] = 0; dBot_[i] = p_.h - 1; }
    return true;
}

void DropField::Mark(int col, int top, int bot) {
    if (col < 0 || col >= cols_) return;
    dTop_[col] = std::min(dTop_[col], std::max(0, top)); dBot_[col] = std::max(dBot_[col], std::min(p_.h - 1, bot));
}

// huella vertical de una gota (en pixeles): desde el final de la cola hasta la celda siguiente a la cabeza
static void Extent(float y, int len, int cell, int h, int* top, int* bot) {
    *top = std::max(0, ((int)floorf(y) - len - 2) * cell);
    *bot = std::min(h - 1, ((int)floorf(y) + 2) * cell - 1);
}

void DropField::Erase(const Drop& d) {
    int top, bot; Extent(d.y, d.len, p_.cell, p_.h, &top, &bot);
    if (bot < top) return;
    int x0 = (int)d.x * p_.cell;
    for (int y = top; y <= bot; y++) memset(px_ + (size_t)y * p_.w + x0, 0, (size_t)std::min(p_.cell, p_.w - x0) * 4);
    Mark((int)d.x, top, bot);
}

// brillo (0..1) a una distancia d (en celdas) detras de la cabeza: entra suave y se apaga hacia la cola
static inline float Intensity(float d, int len) {
    if (d <= 0) return 0;
    if (d < 1) return d;
    float f = 1.0f - (d - 1.0f) / len;
    return f > 0 ? f * f : 0;
}

static inline void PutMax(uint32_t* dst, uint32_t col, int a) {   // a 0..255; fondo negro: se toma el maximo por canal
    a += a >> 7;                                                       // 0..256
    uint32_t r = (((col >> 16) & 255) * a) >> 8, g = (((col >> 8) & 255) * a) >> 8, b = ((col & 255) * a) >> 8;
    uint32_t o = *dst;
    if (!o) { *dst = (r << 16) | (g << 8) | b; return; }               // caso comun: nada debajo
    uint32_t orr = (o >> 16) & 255, og = (o >> 8) & 255, ob = o & 255;
    *dst = (std::max(r, orr) << 16) | (std::max(g, og) << 8) | std::max(b, ob);
}

void DropField::DrawDots(const Drop& d) {
    int cell = p_.cell, head = (int)floorf(d.y), x0 = (int)d.x * cell;
    for (int k = head - d.len - 1; k <= head; k++) {
        if (k < 0 || k >= rows_) continue;
        float dd = d.y - k, I = Intensity(dd, d.len);
        if (I < 0.02f) continue;
        uint32_t col = lut_[((int)(d.hue + dd * 6.0f) % 360) * 64 + std::clamp((int)(I * 63 + 0.5f), 0, 63)];
        for (int y = 0; y < cell; y++) {
            int py = k * cell + y; if (py >= p_.h) break;
            uint32_t* row = px_ + (size_t)py * p_.w + x0;
            const uint8_t* s = &spr_[(size_t)y * cell];
            for (int x = 0; x < cell && x0 + x < p_.w; x++) if (s[x]) PutMax(row + x, col, s[x]);
        }
    }
}

void DropField::DrawStreak(const Drop& d) {
    int cell = p_.cell, x0 = (int)d.x * cell;
    float yf = d.y * cell, inv = 1.0f / cell;
    int top = std::max(0, (int)(yf - (d.len + 1) * cell)), bot = std::min(p_.h - 1, (int)yf);
    for (int py = top; py <= bot; py++) {
        float dd = (yf - py - 0.5f) * inv, I = Intensity(dd, d.len);
        if (I < 0.02f) continue;
        uint32_t col = lut_[((int)(d.hue + dd * 6.0f) % 360) * 64 + std::clamp((int)(I * 63 + 0.5f), 0, 63)];
        uint32_t* row = px_ + (size_t)py * p_.w + x0;
        for (int x = 0; x < cell && x0 + x < p_.w; x++) if (prof_[x]) PutMax(row + x, col, prof_[x]);
    }
}

void DropField::Update(float dt) {
    for (auto& d : d_) Erase(d);
    for (auto& d : d_) {
        d.y += d.speed * dt;
        d.hue = fmodf(d.hue + 12.0f * dt, 360.0f);        // el color cambia con el tiempo
        if ((int)floorf(d.y) - d.len > rows_) { Respawn(d, false); continue; }
        if (p_.style == 1) DrawStreak(d); else DrawDots(d);
        int top, bot; Extent(d.y, d.len, p_.cell, p_.h, &top, &bot);
        Mark((int)d.x, top, bot);
    }
}

void DropField::BlitAll(HDC dst, int dx, int dy) {
    BitBlt(dst, dx, dy, p_.w, p_.h, dc_, 0, 0, SRCCOPY);
    std::fill(dTop_.begin(), dTop_.end(), INT_MAX); std::fill(dBot_.begin(), dBot_.end(), -1);
}

void DropField::Blit(HDC dst, int dx, int dy) {
    int dirty = 0;
    for (int i = 0; i < cols_; i++) if (dBot_[i] >= dTop_[i]) dirty++;
    if (dirty > cols_ / 3) { BlitAll(dst, dx, dy); return; }                        // muchas columnas sucias: una sola copia sale mas barata
    for (int i = 0; i < cols_; i++) {
        if (dBot_[i] < dTop_[i]) continue;
        int x0 = i * p_.cell;
        BitBlt(dst, dx + x0, dy + dTop_[i], std::min(p_.cell, p_.w - x0), dBot_[i] - dTop_[i] + 1, dc_, x0, dTop_[i], SRCCOPY);
        dTop_[i] = INT_MAX; dBot_[i] = -1;
    }
}
