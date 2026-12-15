#ifndef INC_3D_RENDER_3D_DDA_RAYCAST_H
#define INC_3D_RENDER_3D_DDA_RAYCAST_H

#include <stdbool.h>
#include <stdint.h>
#include "world.h"

/** Трёхмерный вектор. */
typedef struct { float x, y, z; } Vec3;

/** Результат трассировки луча. */
typedef struct {
    uint8_t block;  /**< тип блока, в который попал луч */
    int axis;       /**< ось последнего шага: 0=X, 1=Y, 2=Z (определяет грань) */
    int sign;       /**< направление шага по оси: +1 или -1 */
    float t;        /**< расстояние от источника до точки входа в блок */
    int x, y, z;    /**< координаты найденного блока */
    int steps;      /**< сколько ячеек пройдено (для статистики), заполняется всегда */
} Hit;

/**
 * @brief Трассирует луч по воксельной сетке (алгоритм 3D DDA).
 * @param w     мир
 * @param o     источник луча; должен лежать внутри мира, в пустой ячейке
 * @param d     направление; длина 1, не нулевой вектор
 * @param max_t максимальная дальность
 * @param hit   результат (поле steps заполняется и при промахе)
 * @return true, если луч попал в непустой блок
 */
bool raycast(const World *w, Vec3 o, Vec3 d, float max_t, Hit *hit);

/** @brief Ассемблерная реализация raycast. */
bool raycast_asm(const World *w, Vec3 o, Vec3 d, float max_t, Hit *hit);

#endif //INC_3D_RENDER_3D_DDA_RAYCAST_H