#ifndef INC_3D_RENDER_3D_DDA_RENDER_H
#define INC_3D_RENDER_3D_DDA_RENDER_H

#include <math.h>
#include <stdbool.h>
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

/** Блок под прицелом: подсвечивается при рендере. */
typedef struct {
    bool valid;   /**< true, если луч из центра экрана попал в блок */
    Hit hit;      /**< результат raycast: ячейка блока (x, y, z), грань (axis, sign), расстояние t */
} BlockTarget;

/** @brief Единичный вектор взгляда камеры (центр экрана). */
static inline Vec3 camera_forward(const Camera *c) {
    float cp = cosf(c->pitch);
    return (Vec3){cp * cosf(c->yaw), cp * sinf(c->yaw), sinf(c->pitch)};
}

/**
 * @brief Создаёт постоянный пул рабочих потоков (1 — последовательный режим).
 * @details Рабочие потоки создаются один раз и переиспользуются между кадрами.
 *          При count == 1 пул не создаётся, кадр рисует вызывающий поток.
 * @param count число потоков рендеринга, от 1 до 32
 * @return true при успехе
 * @note Вызывать из главного потока до render_frame.
 */
bool render_init(int count);

/**
 * @brief Останавливает пул и освобождает ресурсы.
 * @details Пробуждает ожидающие потоки, дожидается их завершения
 *          и уничтожает мьютекс и условные переменные.
 * @note Вызывать из главного потока между кадрами.
 */
void render_destroy(void);

/**
 * @brief Рисует кадр: пускает по лучу на каждый пиксель, накладывает текстуры, затенение граней и туман.
 * @details При наличии пула публикует задание на кадр и пробуждает работников.
 *          Строки распределяются динамически через атомарный счётчик
 *          (порциями по RENDER_CHUNK_ROWS). В последовательном режиме
 *          все строки рисуются вызывающим потоком.
 * @param fb       кадровый буфер W*H пикселей ARGB8888
 * @param W, H     размеры буфера
 * @param w        мир
 * @param c        камера
 * @param textures набор текстур (блоки без текстуры рисуются сплошным цветом)
 * @param target   блок под прицелом для подсветки или NULL
 * @note Вызывать из главного потока. Функция ждёт завершения всего кадра.
 *       Мир, камера, текстуры и цель не должны изменяться во время вызова;
 *       кадровый буфер нельзя читать или изменять извне до завершения.
 * @return суммарное число шагов DDA по всем лучам (для статистики)
 */
uint64_t render_frame(uint32_t *fb, int W, int H, const World *w, const Camera *c,
                      const TextureSet *textures, const BlockTarget *target);

#endif //INC_3D_RENDER_3D_DDA_RENDER_H
