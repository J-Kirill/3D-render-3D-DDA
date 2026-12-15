#include "include/world.h"

bool world_init(World *w, Arena *a, uint16_t sx, uint16_t sy, uint16_t sz) {
    if (sx == 0 || sy == 0 || sz == 0) return false;
    if (sx % BRICK_SIZE || sy % BRICK_SIZE || sz % BRICK_SIZE) return false;

    size_t block_count = (size_t)sx * sy * sz;
    uint16_t bx = (uint16_t)(sx / BRICK_SIZE);
    uint16_t by = (uint16_t)(sy / BRICK_SIZE);
    uint16_t bz = (uint16_t)(sz / BRICK_SIZE);
    size_t brick_count = (size_t)bx * by * bz;

    uint16_t sbx = (uint16_t)(sx / SUPERBRICK_SIZE);
    uint16_t sby = (uint16_t)(sy / SUPERBRICK_SIZE);
    uint16_t sbz = (uint16_t)(sz / SUPERBRICK_SIZE);
    size_t superbrick_count = (size_t)sbx * sby * sbz;

    uint8_t *blocks = arena_alloc(a, block_count, 64);
    uint64_t *bricks = arena_alloc(a, brick_count * sizeof(uint64_t), 64);
    uint64_t *superbricks = arena_alloc(a, superbrick_count * sizeof(uint64_t), 64);
    if (!blocks || !bricks || !superbricks) return false;

    for (size_t i = 0; i < block_count; i++) blocks[i] = 0;
    for (size_t i = 0; i < brick_count; i++) bricks[i] = 0;
    for (size_t i = 0; i < superbrick_count; i++) superbricks[i] = 0;

    w->sx = sx;  w->sy = sy;  w->sz = sz;
    w->bx = bx;  w->by = by;  w->bz = bz;
    w->sbx = sbx; w->sby = sby; w->sbz = sbz;
    w->top = 0;
    w->blocks = blocks;
    w->bricks = bricks;
    w->superbricks = superbricks;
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

    uint64_t old_mask = w->bricks[brick_index];
    uint64_t new_mask = block != 0 ? old_mask | bit_mask : old_mask & ~bit_mask;
    w->bricks[brick_index] = new_mask;

    /* Большой кирпич меняется только при переходе малого из пустого в непустой или обратно. */
    if ((old_mask == 0) == (new_mask == 0)) return;

    size_t superbrick_index = ((size_t)(z >> SUPERBRICK_SHIFT) * w->sby
                             + (size_t)(y >> SUPERBRICK_SHIFT)) * w->sbx
                             + (size_t)(x >> SUPERBRICK_SHIFT);

    /* Координаты малого кирпича внутри большого (0..3 по каждой оси). */
    int lx = (x >> BRICK_SHIFT) & 3;
    int ly = (y >> BRICK_SHIFT) & 3;
    int lz = (z >> BRICK_SHIFT) & 3;
    int superbit = (lz * 4 + ly) * 4 + lx;
    uint64_t superbit_mask = (uint64_t)1 << superbit;

    if (new_mask != 0) w->superbricks[superbrick_index] |= superbit_mask;
    else               w->superbricks[superbrick_index] &= ~superbit_mask;
}
