#ifndef INC_3D_RENDER_3D_DDA_WORLDGEN_H
#define INC_3D_RENDER_3D_DDA_WORLDGEN_H

#include <stdint.h>
#include "world.h"

/**
 * @brief Генерирует мир: плавные холмы (симплекс-шум), коренная порода внизу, камень, земля,
 *        трава, песчаные пустоши, скалы на вершинах и леса. Мир должен быть пустым (после world_init).
 *        Один seed даёт один и тот же мир.
 * @param w    мир (высота sz должна быть не меньше 32)
 * @param seed зерно генератора
 */
void worldgen_terrain(World *w, uint32_t seed);

/**
 * @brief Высота поверхности в колонке (x, y).
 * @return номер первой свободной ячейки над самым верхним блоком (0, если колонка пуста)
 */
int worldgen_surface_z(const World *w, int x, int y);

#endif //INC_3D_RENDER_3D_DDA_WORLDGEN_H
