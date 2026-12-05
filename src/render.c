#include <math.h>
#include "render.h"

#define MAX_DIST 64.0f

static uint32_t shade_block(uint8_t id, int axis, int sign) {
    int r, g, b;
    switch (id) {
        case 1:  r = 90;  g = 170; b = 60;  break;   /* трава */
        case 2:  r = 130; g = 90;  b = 50;  break;   /* земля */
        case 3:  r = 130; g = 130; b = 130; break;   /* камень */
        default: r = 255; g = 0;   b = 255; break;   /* неизвестный блок: ярко-розовый */
    }
    /* Яркость по грани: верх светлее всего, низ темнее всего.
       Шаг вниз по Z (sign < 0) означает, что мы видим верхнюю грань. */
    float k = (axis == 2) ? (sign < 0 ? 1.0f : 0.5f)
            : (axis == 0) ? 0.8f : 0.65f;
    return rgb((uint8_t)(r * k), (uint8_t)(g * k), (uint8_t)(b * k));
}

uint64_t render_frame(uint32_t *fb, int W, int H, const World *w, const Camera *c) {
    /* Базис камеры из yaw и pitch: вперёд, вправо, вверх. */
    float cp = cosf(c->pitch), sp = sinf(c->pitch);
    float cyaw = cosf(c->yaw), syaw = sinf(c->yaw);
    Vec3 fwd   = {cp * cyaw, cp * syaw, sp};
    Vec3 right = {syaw, -cyaw, 0.0f};
    Vec3 up    = {-sp * cyaw, -sp * syaw, cp};

    float tan_half = tanf(c->fov * 0.5f);
    float aspect = (float)W / (float)H;
    uint64_t total_steps = 0;

    for (int y = 0; y < H; y++) {
        float v = (1.0f - 2.0f * (y + 0.5f) / H) * tan_half;       /* от +tan до -tan */
        for (int x = 0; x < W; x++) {
            float u = (2.0f * (x + 0.5f) / W - 1.0f) * aspect * tan_half;

            Vec3 d = {fwd.x + right.x * u + up.x * v,
                      fwd.y + right.y * u + up.y * v,
                      fwd.z + right.z * u + up.z * v};
            float len = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
            d.x /= len; d.y /= len; d.z /= len;

            Hit h;
            fb[y * W + x] = raycast(w, c->pos, d, MAX_DIST, &h)
                          ? shade_block(h.block, h.axis, h.sign)
                          : rgb(135, 206, 235);                    /* небо */
            total_steps += (uint64_t)h.steps;
        }
    }
    return total_steps;
}