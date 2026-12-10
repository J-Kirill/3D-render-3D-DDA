#include "include/world.h"


/**
 * @brief Выделяет память под мир в арене (обнулена, т.е. весь мир - воздух).
 * @return true при успехе
 */
bool world_init(World *w, Arena *a, uint16_t sx, uint16_t sy, uint16_t sz) {
    size_t size = sx * sy * sz;
    uint8_t *mem = arena_alloc(a, size, 64);
    if (!mem) {
        return false;
    }
    for (size_t i = 0; i < size; i++) {
        mem[i] = 0;
    }
    w->sx = sx;
    w->sy = sy;
    w->sz = sz;
    w->blocks = mem;
    return true;
}


/** @brief Записывает блок; вне границ мира ничего не делает. */
void world_set(World *w, int16_t x, int16_t y, int16_t z, uint8_t block) {
    if ((unsigned)x >= (unsigned)w->sx ||
        (unsigned)y >= (unsigned)w->sy ||
        (unsigned)z >= (unsigned)w->sz) return;
    w->blocks[((size_t)z * w->sy + y) * w->sx + x] = block;
}