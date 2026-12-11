#include "include/world.h"

bool world_init(World *w, Arena *a, uint16_t sx, uint16_t sy, uint16_t sz) {
    if (sx == 0 || sy == 0 || sz == 0) return false;
    if (sx % BRICK_SIZE || sy % BRICK_SIZE || sz % BRICK_SIZE) return false;

    size_t block_count = (size_t)sx * sy * sz;
    uint16_t bx = (uint16_t)(sx / BRICK_SIZE);
    uint16_t by = (uint16_t)(sy / BRICK_SIZE);
    uint16_t bz = (uint16_t)(sz / BRICK_SIZE);
    size_t brick_count = (size_t)bx * by * bz;

    uint8_t *blocks = arena_alloc(a, block_count, 64);
    uint64_t *bricks = arena_alloc(a, brick_count * sizeof(uint64_t), 64);
    if (!blocks || !bricks) return false;

    for (size_t i = 0; i < block_count; i++) blocks[i] = 0;
    for (size_t i = 0; i < brick_count; i++) bricks[i] = 0;

    w->sx = sx;  w->sy = sy;  w->sz = sz;
    w->bx = bx;  w->by = by;  w->bz = bz;
    w->top = 0;
    w->blocks = blocks;
    w->bricks = bricks;
    return true;
}

void world_set(World *w, int x, int y, int z, uint8_t block) {
    if ((unsigned)x >= (unsigned)w->sx ||
        (unsigned)y >= (unsigned)w->sy ||
        (unsigned)z >= (unsigned)w->sz) return;
    if (block != 0 && (uint16_t)(z + 1) > w->top) w->top = (uint16_t)(z + 1);
    w->blocks[((size_t)z * w->sy + y) * w->sx + x] = block;

    /* Маска кирпича: бит с номером (lz*4 + ly)*4 + lx, где l = координата внутри кирпича (0..3). */
    size_t brick_index = ((size_t)(z >> BRICK_SHIFT) * w->by + (size_t)(y >> BRICK_SHIFT)) * w->bx
                       + (size_t)(x >> BRICK_SHIFT);
    int bit = ((z & 3) * 4 + (y & 3)) * 4 + (x & 3);
    uint64_t bit_mask = (uint64_t)1 << bit;
    if (block != 0) w->bricks[brick_index] |= bit_mask;
    else            w->bricks[brick_index] &= ~bit_mask;
}