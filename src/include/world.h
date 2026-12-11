#ifndef INC_3D_RENDER_3D_DDA_WORLD_H
#define INC_3D_RENDER_3D_DDA_WORLD_H

#include <stdint.h>
#include <stdbool.h>
#include "arena.h"

/** Сторона ячейки-"кирпича" (brick) в блоках. Кирпич 4x4x4 = 64 блока = 64 бита. */
#define BRICK_SIZE  4
#define BRICK_SHIFT 2   /**< log2(BRICK_SIZE): x >> BRICK_SHIFT = номер кирпича */

/** Воксельный мир: плоский массив блоков + маски занятости кирпичей. 0 = воздух. */
typedef struct {
    uint16_t sx, sy, sz;    /**< размеры мира по осям, в блоках (Z - вверх); кратны BRICK_SIZE */
    uint16_t bx, by, bz;    /**< размеры мира по осям, в кирпичах (sx / 4 и т.д.) */
    uint16_t top;           /**< все непустые блоки лежат ниже z = top (верхняя оценка, только растёт) */
    uint8_t *blocks;        /**< sx*sy*sz байт, индекс = (z*sy + y)*sx + x */
    uint64_t *bricks;       /**< bx*by*bz масок; бит i = блок внутри кирпича непустой, индекс кирпича = (bz_*by + by_)*bx + bx_ */
} World;

/**
 * @brief Выделяет память под мир в арене (всё нули: весь мир - воздух).
 * @param sx, sy, sz размеры в блоках; каждый должен быть кратен BRICK_SIZE и не равен нулю
 * @return true при успехе
 */
bool world_init(World *w, Arena *a, uint16_t sx, uint16_t sy, uint16_t sz);

/**
 * @brief Возвращает тип блока; вне границ мира - 0 (воздух).
 */
static inline uint8_t world_get(const World *w, int x, int y, int z) {
    if ((unsigned)x >= (unsigned)w->sx ||
        (unsigned)y >= (unsigned)w->sy ||
        (unsigned)z >= (unsigned)w->sz) return 0;
    return w->blocks[((size_t)z * w->sy + y) * w->sx + x];
}

/**
 * @brief Записывает блок (и обновляет маску его кирпича); вне границ мира ничего не делает.
 */
void world_set(World *w, int x, int y, int z, uint8_t block);

#endif //INC_3D_RENDER_3D_DDA_WORLD_H