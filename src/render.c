#include <math.h>
#include "include/render.h"

#define MAX_DIST   64.0f      /* дальность луча, блоков */
#define FOG_START  40.0f      /* с этого расстояния начинается туман; к MAX_DIST блок полностью тонет в нём */

#define SKY_R 135
#define SKY_G 206
#define SKY_B 235

/**
 * @brief Яркость грани в долях 1/256: верх светлее всего, низ темнее, боковые по-разному.
 * @param axis ось последнего шага DDA (0 = X, 1 = Y, 2 = Z)
 * @param sign направление шага по оси: +1 или -1
 */
static inline int face_light(int axis, int sign) {
    if (axis == 2) return (sign < 0) ? 256 : 128;     /* шаг вниз = видим верхнюю грань */
    return (axis == 0) ? 205 : 166;                   /* примерно 0.8 и 0.65 */
}

/**
 * @brief Применяет яркость грани и туман к цвету.
 * @param color    исходный цвет (текстура или сплошной)
 * @param light256 яркость, 0..256 (256 = без изменений)
 * @param fog256   доля тумана, 0..256 (0 = нет тумана, 256 = цвет неба)
 */
static inline uint32_t shade(uint32_t color, int light256, int fog256) {
    int r = (int)((color >> 16) & 0xFF) * light256 >> 8;
    int g = (int)((color >> 8) & 0xFF) * light256 >> 8;
    int b = (int)(color & 0xFF) * light256 >> 8;
    r = (r * (256 - fog256) + SKY_R * fog256) >> 8;
    g = (g * (256 - fog256) + SKY_G * fog256) >> 8;
    b = (b * (256 - fog256) + SKY_B * fog256) >> 8;
    return rgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
}

/** @brief Сплошной цвет блока без текстуры (запасной вариант). */
static uint32_t flat_color(uint8_t id) {
    switch (id) {
        case 1:  return rgb(90, 170, 60);      /* трава */
        case 2:  return rgb(130, 90, 50);      /* земля */
        case 3:  return rgb(130, 130, 130);    /* камень */
        default: return rgb(255, 0, 255);      /* неизвестный блок: ярко-розовый */
    }
}

uint64_t render_frame(uint32_t *fb, int W, int H, const World *w, const Camera *c,
                      const TextureSet *textures) {
    /* Базис камеры из yaw и pitch: вперёд, вправо, вверх. */
    float cp = cosf(c->pitch), sp = sinf(c->pitch);
    float cyaw = cosf(c->yaw), syaw = sinf(c->yaw);
    Vec3 fwd   = {cp * cyaw, cp * syaw, sp};
    Vec3 right = {syaw, -cyaw, 0.0f};
    Vec3 up    = {-sp * cyaw, -sp * syaw, cp};

    float tan_half = tanf(c->fov * 0.5f);
    float aspect = (float)W / (float)H;
    const float fog_scale = 256.0f / (MAX_DIST - FOG_START);   /* перевод расстояния в долю тумана */
    uint64_t total_steps = 0;

    for (int y = 0; y < H; y++) {
        float v = (1.0f - 2.0f * (y + 0.5f) / H) * tan_half;
        Vec3 row = {fwd.x + up.x * v,               /* общая часть луча для всей строки */
                    fwd.y + up.y * v,
                    fwd.z + up.z * v};
        for (int x = 0; x < W; x++) {
            float u = (2.0f * (x + 0.5f) / W - 1.0f) * aspect * tan_half;
            Vec3 d = {row.x + right.x * u, row.y + right.y * u, row.z + right.z * u};
            float inv_len = 1.0f / sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
            d.x *= inv_len;  d.y *= inv_len;  d.z *= inv_len;

            Hit h;
            if (!raycast(w, c->pos, d, MAX_DIST, &h)) {
                fb[y * W + x] = rgb(SKY_R, SKY_G, SKY_B);          /* небо */
                total_steps += (uint64_t)h.steps;
                continue;
            }
            total_steps += (uint64_t)h.steps;

            /* Точка попадания внутри блока: каждая координата от 0 до 1 (hit.x/y/z = ячейка блока). */
            float local_x = c->pos.x + d.x * h.t - (float)h.x;
            float local_y = c->pos.y + d.y * h.t - (float)h.y;
            float local_z = c->pos.z + d.z * h.t - (float)h.z;

            /* Координаты текстуры (u, v) и сторона блока. u идёт слева направо для зрителя,
               v сверху вниз; на боковых гранях v = 1 - local_z, чтобы верх текстуры был вверху. */
            float tex_u, tex_v;
            Face face;
            if (h.axis == 2) {                                     /* верхняя или нижняя грань */
                face = (h.sign < 0) ? FACE_TOP : FACE_BOTTOM;
                tex_u = local_x;
                tex_v = (face == FACE_TOP) ? 1.0f - local_y : local_y;   /* сверху и снизу v идёт в разные стороны, иначе узор зеркален */
            } else {
                face = FACE_SIDE;
                tex_v = 1.0f - local_z;
                if (h.axis == 0) tex_u = (h.sign > 0) ? 1.0f - local_y : local_y;   /* грани, перпендикулярные X */
                else             tex_u = (h.sign > 0) ? local_x : 1.0f - local_x;   /* грани, перпендикулярные Y */
            }

            const Texture *tex = texture_for(textures, h.block, face);
            uint32_t color = tex ? texture_sample(tex, tex_u, tex_v) : flat_color(h.block);

            int fog = (h.t > FOG_START) ? (int)((h.t - FOG_START) * fog_scale) : 0;
            if (fog > 256) fog = 256;
            fb[y * W + x] = shade(color, face_light(h.axis, h.sign), fog);
        }
    }
    return total_steps;
}