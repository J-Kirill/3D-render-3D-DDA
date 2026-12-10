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
    size_t p = (a->used + align - 1) & ~(align - 1);
    if (p + n > a->size) return NULL;
    a->used = p + n;
    return a->base + p;
}

/**
 * @brief Освобождает блок памяти арены (все выданные из неё указатели становятся недействительными).
 * @param a арена
 */
void arena_destroy(Arena *a) { free(a->base); }
