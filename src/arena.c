/** @file arena.c
*  @brief Выделение выровненных участков памяти из арены. */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include "include/arena.h"

/**
 * @brief Создаёт арену: выделяет один обнулённый блок памяти.
 * @param a [out] структура арены
 * @param size ёмкость арены в байтах
 * @return true при успешном выделении памяти
 */
bool arena_init(Arena *a, size_t size) {
    a->base = calloc(size, sizeof(uint8_t));
    a->size = size;
    a->used = 0;
    return a->base != NULL;
}
/**
 * @brief Выделяет n байт из арены с заданным выравниванием.
 * @details Вычисляет отступ до ближайшего адреса, кратного align, затем
 *          увеличивает used на размер отступа и запрошенного участка.
 *          Индивидуальное освобождение участков не поддерживается.
 * @param a     арена
 * @param n     размер в байтах
 * @param align ненулевая степень двойки, выравнивание в байтах
 * @return Указатель на участок или NULL при неверных параметрах либо нехватке памяти.
 * @note Выданный участок действителен до arena_destroy.
 *       Одновременное выделение из одной арены разными потоками не поддерживается.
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
