#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include "include/arena.h"

/**
 * @brief Создаёт Arena структуру, инициализированную 0.
 * @param a     указатель
 * @param size  размер
 * @return true если успешно
 */
bool arena_init(Arena *a, size_t size) {
    a->base = calloc(size, sizeof(uint8_t));
    a->size = size;
    a->used = 0;
    return a->base != NULL;
}
/**
 * @brief Выделяет n байт из арены с заданным выравниванием.
 * @param a     арена
 * @param n     размер в байтах
 * @param align выравнивание, степень двойки
 * @return указатель на блок или NULL, если место в арене закончилось
 */
void *arena_alloc(Arena *a, size_t n, size_t align) {
    if (!a->base || !align || (align & (align - 1)) || a->used > a->size) return NULL;
    uintptr_t address = (uintptr_t)(a->base + a->used);
    size_t padding = (size_t)(-address & (align - 1));
    if (padding > a->size - a->used) return NULL;
    size_t p = a->used + padding;
    if (n > a->size - p) return NULL;
    a->used = p + n;
    return a->base + p;
}

/**
 * @brief Освобождает блок памяти арены (все выданные из неё указатели становятся недействительными).
 * @param a арена
 */
void arena_destroy(Arena *a) { free(a->base); }
