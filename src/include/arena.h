#ifndef INC_3D_RENDER_3D_DDA_ARENA_H
#define INC_3D_RENDER_3D_DDA_ARENA_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/** Арена: один блок памяти, из которого куски выдаются сдвигом указателя. */
typedef struct { uint8_t *base; size_t size, used; } Arena;

bool arena_init(Arena *a, size_t size);

void *arena_alloc(Arena *a, size_t n, size_t align);

void arena_destroy(Arena *a);

#endif //INC_3D_RENDER_3D_DDA_ARENA_H
