#ifndef INC_3D_RENDER_3D_DDA_RENDER_H
#define INC_3D_RENDER_3D_DDA_RENDER_H

#include <stdint.h>
#include "world.h"
#include "raycast.h"
#include "texture.h"

/**
 * @brief Упаковывает компоненты в 32-битный цвет формата ARGB8888 (альфа 0xFF, непрозрачный).
 * @param r красный, 0-255
 * @param g зелёный, 0-255
 * @param b синий, 0-255
 * @return цвет 0xAARRGGBB
 */
static inline uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

/** Камера. Ось Z смотрит вверх. */
typedef struct {
    Vec3 pos;     /**< положение, внутри мира и в воздухе */
    float yaw;    /**< поворот вокруг Z, радианы (0 = взгляд вдоль +X) */
    float pitch;  /**< наклон вверх/вниз, радианы (ограничьте примерно ±1.5) */
    float fov;    /**< вертикальный угол обзора, радианы */
} Camera;

/**
 * @brief Рисует кадр: пускает по лучу на каждый пиксель, накладывает текстуры, затенение граней и туман.
 * @param fb       кадровый буфер W*H пикселей ARGB8888
 * @param W, H     размеры буфера
 * @param w        мир
 * @param c        камера
 * @param textures набор текстур (блоки без текстуры рисуются сплошным цветом)
 * @return суммарное число шагов DDA по всем лучам (для статистики)
 */
uint64_t render_frame(uint32_t *fb, int W, int H, const World *w, const Camera *c,
                      const TextureSet *textures);

#endif //INC_3D_RENDER_3D_DDA_RENDER_H