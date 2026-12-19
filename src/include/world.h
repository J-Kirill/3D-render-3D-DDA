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
 * @brief Выделяет память под мир и маски заполненности в арене, инициализирует их нулями.
 * @param w [out] структура мира
 * @param a арена, в которой выделяется память
 * @param sx,sy,sz размеры в блоках; каждый должен быть кратен SUPERBRICK_SIZE и не равен нулю
 * @note Память мира принадлежит арене и действительна до её освобождения.
 * @return true при успехе
 */
bool world_init(World *w, Arena *a, uint16_t sx, uint16_t sy, uint16_t sz);

/**
 * @brief Локальный индекс в группе 4³ элементов; Z изменяется быстрее всего.
 * @details Два младших бита каждой координаты задают положение внутри группы:
 *          16 * (x & 3) + 4 * (y & 3) + (z & 3).
 * @return Индекс от 0 до 63 (блока в кирпиче или кирпича в секции).
 */
static inline size_t world_local_index(int x, int y, int z) {
    return ((size_t)(x & 3) << 4) | ((size_t)(y & 3) << 2) | (size_t)(z & 3);
}

/**
 * @brief Индекс секции по координатам секции (в пределах мира).
 * @details Секции расположены в порядке Z, затем Y, затем X;
 *          индекс равен (x * sby + y) * sbz + z.
 */
static inline size_t world_section_index(const World *w, int x, int y, int z) {
    return ((size_t)x * w->sby + (size_t)y) * w->sbz + (size_t)z;
}

/**
 * @brief Индекс кирпича по координатам кирпича (в пределах мира).
 * @details Координаты секции получаются делением координат кирпича на 4 (сдвиг на 2).
 *          Каждая секция содержит 64 кирпича: её индекс умножается на 64
 *          (сдвиг на 6), затем добавляется локальный индекс кирпича.
 * @return Индекс в массиве World.bricks.
 */
static inline size_t world_brick_index(const World *w, int x, int y, int z) {
    return (world_section_index(w, x >> 2, y >> 2, z >> 2) << 6) |
           world_local_index(x, y, z);
}

/**
 * @brief Индекс блока по координатам блока (в пределах мира).
 * @details Индекс родительского кирпича умножается на 64, затем добавляется
 *          локальный индекс блока. Таким образом, блоки одного кирпича
 *          лежат подряд в памяти.
 * @return Индекс в массиве World.blocks.
 */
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
 * @brief Записывает блок и поддерживает согласованность масок заполненности.
 * @details Устанавливает или сбрасывает бит блока в маске кирпича.
 *          Бит кирпича в маске секции меняется только при переходе кирпича
 *          из пустого в непустой или обратно.
 *          World.top увеличивается при добавлении более высокого блока;
 *          при удалении блоков верхняя оценка не уменьшается.
 * @param w мир
 * @param x,y,z координаты блока; вне мира функция ничего не делает
 * @param block тип блока (0 — воздух)
 * @note Вызывать, когда трассировка и многопоточная прорисовка не выполняются.
 */
void world_set(World *w, int x, int y, int z, uint8_t block);

#endif //INC_3D_RENDER_3D_DDA_WORLD_H
