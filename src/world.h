#ifndef INC_3D_RENDER_3D_DDA_WORLD_H
#define INC_3D_RENDER_3D_DDA_WORLD_H

#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include "arena.h"

/** Воксельный мир: плоский массив блоков. 0 = воздух. */
typedef struct {
    uint16_t sx, sy, sz;    /**< размеры по осям, в блоках (Z - вверх) */
    uint8_t *blocks;   /**< sx*sy*sz байт, индекс = (z*sy + y)*sx + x */
} World;

bool world_init(World *w, Arena *a, uint16_t sx, uint16_t sy, uint16_t sz);

/**
 * @brief Возвращает тип блока; вне границ мира - 0 (воздух).
 */
static inline uint8_t world_get(const World *w, int16_t x, int16_t y, int16_t z) {
    if ((unsigned)x >= (unsigned)w->sx ||
        (unsigned)y >= (unsigned)w->sy ||
        (unsigned)z >= (unsigned)w->sz) return 0;
    return w->blocks[((size_t)z * w->sy + y) * w->sx + x];
}

void world_set(World *w, int16_t x, int16_t y, int16_t z, uint8_t block);

#endif //INC_3D_RENDER_3D_DDA_WORLD_H
