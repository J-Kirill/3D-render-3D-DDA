#ifndef INC_3D_RENDER_3D_DDA_WORLD_H
#define INC_3D_RENDER_3D_DDA_WORLD_H

#include <stdint.h>
#include <stdbool.h>
#include "arena.h"

/** Сторона ячейки-"кирпича" (brick) в блоках. Кирпич 4x4x4 = 64 блока = 64 бита. */
#define BRICK_SIZE  4
#define BRICK_SHIFT 2   /**< log2(BRICK_SIZE): x >> BRICK_SHIFT = номер кирпича */

/** Сторона большого кирпича в блоках: 16x16x16 = 64 малых кирпича. */
#define SUPERBRICK_SIZE  16
#define SUPERBRICK_SHIFT 4   /**< log2(SUPERBRICK_SIZE) */

/** Воксельный мир: плоский массив блоков + маски занятости кирпичей. 0 = воздух. */
typedef struct {
    uint16_t sx, sy, sz;    /**< размеры мира по осям, в блоках (Z - вверх); кратны SUPERBRICK_SIZE */
    uint16_t bx, by, bz;    /**< размеры мира по осям, в кирпичах (sx / 4 и т.д.) */
    uint16_t sbx, sby, sbz; /**< размеры сетки больших кирпичей */
    uint16_t top;           /**< все непустые блоки лежат ниже z = top (верхняя оценка, только растёт) */
    uint8_t *blocks;        /**< sx*sy*sz байт, секции → кирпичи → блоки, Z первым */
    uint64_t *bricks;       /**< bx*by*bz масок; бит i = блок внутри кирпича непустой, порядок секций и кирпичей совпадает с blocks */
    uint64_t *superbricks;  /**< sbx*sby*sbz масок; бит i = малый кирпич непустой */
} World;

/**
 * @brief Выделяет память под мир в арене (всё нули: весь мир - воздух).
 * @param sx, sy, sz размеры в блоках; каждый должен быть кратен SUPERBRICK_SIZE и не равен нулю
 * @return true при успехе
 */
bool world_init(World *w, Arena *a, uint16_t sx, uint16_t sy, uint16_t sz);

/** @brief Локальный индекс в ячейке 4³; Z изменяется быстрее всего. */
static inline size_t world_local_index(int x, int y, int z) {
    return ((size_t)(x & 3) << 4) | ((size_t)(y & 3) << 2) | (size_t)(z & 3);
}

/** @brief Индекс секции по координатам секции (в пределах мира). */
static inline size_t world_section_index(const World *w, int x, int y, int z) {
    return ((size_t)x * w->sby + (size_t)y) * w->sbz + (size_t)z;
}

/** @brief Индекс кирпича по координатам кирпича (в пределах мира). */
static inline size_t world_brick_index(const World *w, int x, int y, int z) {
    return (world_section_index(w, x >> 2, y >> 2, z >> 2) << 6) |
           world_local_index(x, y, z);
}

/** @brief Индекс блока по координатам блока (в пределах мира). */
static inline size_t world_block_index(const World *w, int x, int y, int z) {
    return (world_brick_index(w, x >> 2, y >> 2, z >> 2) << 6) |
           world_local_index(x, y, z);
}

/**
 * @brief Возвращает тип блока; вне границ мира - 0 (воздух).
 */
static inline uint8_t world_get(const World *w, int x, int y, int z) {
    if ((unsigned)x >= (unsigned)w->sx ||
        (unsigned)y >= (unsigned)w->sy ||
        (unsigned)z >= (unsigned)w->sz) return 0;
    return w->blocks[world_block_index(w, x, y, z)];
}

/**
 * @brief Записывает блок (и обновляет маски обоих уровней кирпичей); вне границ мира ничего не делает.
 */
void world_set(World *w, int x, int y, int z, uint8_t block);

#endif //INC_3D_RENDER_3D_DDA_WORLD_H
