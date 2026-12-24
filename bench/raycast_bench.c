/**
 * @file raycast_bench.c
 * @brief Независимая проверка и измерение производительности алгоритма трассировки.
 */
#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <inttypes.h>
#include "../src/include/raycast.h"
#include "../src/include/worldgen.h"

/* Проверяем смещения полей, используемые в NASM. */
#define OFFSET(T, F, N) _Static_assert(offsetof(T, F) == N, #T "." #F)
OFFSET(World,sx,0); OFFSET(World,sy,2); OFFSET(World,sz,4);
OFFSET(World,bx,6); OFFSET(World,by,8); OFFSET(World,bz,10);
OFFSET(World,sbx,12); OFFSET(World,sby,14); OFFSET(World,sbz,16);
OFFSET(World,top,18); OFFSET(World,blocks,24); OFFSET(World,bricks,32);
OFFSET(World,superbricks,40);
OFFSET(Hit,block,0); OFFSET(Hit,axis,4); OFFSET(Hit,sign,8);
OFFSET(Hit,t,12); OFFSET(Hit,x,16); OFFSET(Hit,y,20); OFFSET(Hit,z,24);
OFFSET(Hit,steps,28);
_Static_assert(sizeof(Vec3)==12 && sizeof(Hit)==32, "ABI layout");
_Static_assert(BRICK_SIZE==4 && SUPERBRICK_SIZE==16, "DDA sizes");

/** Параметры одного тестового луча: источник, единичное направление и дальность. */
typedef struct { Vec3 o, d; float max_t; } Ray;
/** Тип указателя на любую из двух реализаций трассировки. */
typedef bool (*Cast)(const World *, Vec3, Vec3, float, Hit *);
#define N 200000       /**< количество лучей в одном наборе */
#define REPEATS 1000   /**< количество измерений для каждой реализации */
static uint32_t rng = 12345u;
/**
 * @brief Генерирует псевдослучайное число из диапазона [0, 1).
 * @details Использует Xorshift32 с фиксированным начальным состоянием rng
 *          для воспроизводимости набора лучей.
 * @return Число от 0 включительно до 1 исключительно
 */
static float random01(void) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (float)(rng >> 8) * (1.0f / 16777216.0f);
}
/** @brief Возвращает монотонное время в секундах для измерения длительности. */
static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
/**
 * @brief Измеряет время обработки одного набора лучей выбранной реализацией.
 * @param cast функция трассировки (raycast или raycast_asm)
 * @param w мир
 * @param r массив из N тестовых лучей
 * @param sum [out] контрольная сумма шагов DDA и типов найденных блоков
 * @return Время обработки всего набора в секундах.
 */
static double run(Cast cast, const World *w, const Ray *r, uint64_t *sum) {
    uint64_t checksum = 0;
    double start = now();
    for (size_t i = 0; i < N; ++i) {
        Hit h;
        bool ok = cast(w, r[i].o, r[i].d, r[i].max_t, &h);
        checksum += (uint64_t)h.steps + (ok ? h.block : 0u);
    }
    double elapsed = now() - start;
    *sum = checksum;
    return elapsed;
}
/**
 * @brief Сравнивает два значения double для сортировки замеров посредством qsort.
 * @return Отрицательное число, ноль или положительное число по результату сравнения.
 */
static int compare_double(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}
/**
 * @brief Генерирует мир и набор лучей, проверяет совпадение C и NASM, затем измеряет их скорость.
 * @details Сначала сравнивает наличие попадания и число шагов, а при попадании —
 *          координаты блока, его тип, грань и расстояние. Затем выполняет REPEATS
 *          измерений на одном и том же наборе, чередуя порядок вызовов реализаций.
 *          Для итоговой статистики использует центральный элемент упорядоченных замеров
 *          (при чётном количестве — верхнюю медиану).
 * @return 0 при успехе, 1 при ошибке выделения памяти или инициализации,
 *         2 при несовпадении результатов трассировки.
 */
int main(void) {
    Arena a;
    World w;
    if (!arena_init(&a, 256u * 1024u * 1024u)) return 1;
    if (!world_init(&w, &a, 1024, 1024, 192)) { arena_destroy(&a); return 1; }
    worldgen_terrain(&w, 12345u);
    Ray *r = malloc(N * sizeof(*r));
    if (!r) { arena_destroy(&a); return 1; }
    for (size_t i = 0; i < N; ++i) {
        Vec3 o;
        do {
            o = (Vec3){random01()*w.sx, random01()*w.sy, random01()*w.sz};
        } while (world_get(&w,(int)o.x,(int)o.y,(int)o.z));
        Vec3 d = {2*random01()-1, 2*random01()-1, 2*random01()-1};
        if (i % 16 == 0) d = (Vec3){1,0,0};
        if (i % 16 == 1) d = (Vec3){0,-1,0};
        if (i % 16 == 2) d = (Vec3){0,0,1};
        if (i % 16 == 3) d = (Vec3){0,0,-1};
        float len = sqrtf(d.x*d.x+d.y*d.y+d.z*d.z);
        if (len == 0) { d = (Vec3){1,0,0}; len = 1; }
        d = (Vec3){d.x/len,d.y/len,d.z/len};
        r[i] = (Ray){o,d, i%8 == 0 ? 8.0f : 1500.0f};
    }
    size_t errors = 0;
    for (size_t i = 0; i < N; ++i) {
        Hit c = {0}, s = {0};
        bool x = raycast(&w,r[i].o,r[i].d,r[i].max_t,&c);
        bool y = raycast_asm(&w,r[i].o,r[i].d,r[i].max_t,&s);
        if (x != y || c.steps != s.steps || (x && (c.block != s.block ||
            c.axis != s.axis || c.sign != s.sign || c.x != s.x || c.y != s.y ||
            c.z != s.z || c.t != s.t))) {
            if (errors < 5) fprintf(stderr,"Mismatch ray %zu: C=%d ASM=%d steps=%d/%d t=%g/%g\n",i,x,y,c.steps,s.steps,c.t,s.t);
            ++errors;
        }
    }
    printf("Correctness: %zu / %d mismatches\n",errors,N);
    if (errors) { free(r); arena_destroy(&a); return 2; }
    double c[REPEATS], s[REPEATS];
    uint64_t cs, ss;
    for (int i = 0; i < REPEATS; ++i) {
        if (i & 1) { s[i]=run(raycast_asm,&w,r,&ss); c[i]=run(raycast,&w,r,&cs); }
        else { c[i]=run(raycast,&w,r,&cs); s[i]=run(raycast_asm,&w,r,&ss); }
        printf("Run %d: C %.3f ms, ASM %.3f ms, checksums %" PRIu64 "/%" PRIu64 "\n",i+1,c[i]*1e3,s[i]*1e3,cs,ss);
    }
    qsort(c,REPEATS,sizeof(double),compare_double);
    qsort(s,REPEATS,sizeof(double),compare_double);
    double tc=c[REPEATS/2], ts=s[REPEATS/2];
    printf("Median C: %.2f ns/ray, %.0f rays/s\n",tc*1e9/N,N/tc);
    printf("Median ASM: %.2f ns/ray, %.0f rays/s\n",ts*1e9/N,N/ts);
    printf("Speedup C/ASM: %.3fx\n",tc/ts);
    free(r); arena_destroy(&a);
    return 0;
}

