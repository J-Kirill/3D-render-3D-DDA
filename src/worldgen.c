/** @file worldgen.c
*  @brief Процедурная генерация рельефа и растительности. */
#include <math.h>
#include "include/worldgen.h"
#include "include/blocks.h"

#ifndef HILL_SCALE
#define HILL_SCALE     256.0f  /* размер холмов в блоках: больше число = шире и положе */
#endif
#ifndef OCTAVES
#define OCTAVES        8       /* слоёв шума: каждый вдвое мельче предыдущего */
#endif
#ifndef PERSISTENCE
#define PERSISTENCE    0.25f    /* во сколько раз каждый следующий слой слабее предыдущего: меньше = глаже */
#endif
#ifndef HEIGHT_MIN_FRAC
#define HEIGHT_MIN_FRAC 0.15f  /* самая низкая поверхность, доля высоты мира */
#endif
#ifndef HEIGHT_MAX_FRAC
#define HEIGHT_MAX_FRAC 0.70f  /* самая высокая поверхность, доля высоты мира */
#endif
#ifndef ROCK_T
#define ROCK_T         0.82f   /* выше этой доли диапазона высот (0..1) вершины каменные */
#endif
#ifndef NOISE_GAIN
#define NOISE_GAIN     1.5f    /* растяжение шума перед сжатием в 0..1: больше = выразительнее перепады */
#endif
#ifndef DESERT_SCALE
#define DESERT_SCALE   280.0f  /* размер пустынь и лесов (масштаб второго шума) */
#endif
#ifndef DESERT_LEVEL
#define DESERT_LEVEL   0.42f   /* порог шума, выше которого поверхность песчаная */
#endif
#ifndef TREE_CELL
#define TREE_CELL      6       /* лес делится на клетки TREE_CELL x TREE_CELL, в каждой не больше одного дерева */
#endif

/** @brief Перемешивает координаты узла и зерно в псевдослучайное 32-битное число. */
static uint32_t hash_node(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u + 0x9E3779B9u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* Восемь направлений градиентов в вершинах треугольников. */
static const float GRADIENT[8][2] = {
    {1, 1}, {-1, 1}, {1, -1}, {-1, -1}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}
};

/**
 * @brief Вклад одной вершины треугольника в значение шума.
 * @param dx, dy вектор от вершины до точки
 * @param vx, vy целочисленные координаты вершины (по ним выбирается градиент)
 * @return градиент вершины, умноженный на вектор до точки и на затухание с расстоянием
 */
static float corner_contribution(float dx, float dy, int vx, int vy, uint32_t seed) {
    float falloff = 0.5f - dx * dx - dy * dy;           /* вершина влияет только в радиусе sqrt(0.5) */
    if (falloff < 0.0f) return 0.0f;
    falloff *= falloff;
    const float *g = GRADIENT[hash_node(vx, vy, seed) & 7u];
    return falloff * falloff * (g[0] * dx + g[1] * dy);
}

/**
 * @brief Двумерный симплекс-шум. Плоскость делится на равносторонние треугольники, в каждой вершине
 *        свой случайный градиент, значение в точке это сумма вкладов трёх вершин её треугольника.
 * @return число примерно от -1 до 1
 */
static float simplex_noise(float x, float y, uint32_t seed) {
    const float skew = 0.3660254f;       /* (sqrt(3) - 1) / 2: перевод квадратной сетки в треугольную */
    const float unskew = 0.2113249f;     /* (3 - sqrt(3)) / 6: обратный перевод */

    float s = (x + y) * skew;
    int cell_i = (int)floorf(x + s);     /* ромб (две клетки-треугольника) в перекошенной сетке */
    int cell_j = (int)floorf(y + s);
    float t = (float)(cell_i + cell_j) * unskew;
    float x0 = x - ((float)cell_i - t);  /* вектор от первой вершины до точки */
    float y0 = y - ((float)cell_j - t);

    int step_i = (x0 > y0) ? 1 : 0;      /* какой из двух треугольников ромба: нижний или верхний */
    int step_j = 1 - step_i;
    float x1 = x0 - (float)step_i + unskew;           /* вектор от второй вершины */
    float y1 = y0 - (float)step_j + unskew;
    float x2 = x0 - 1.0f + 2.0f * unskew;             /* вектор от третьей вершины */
    float y2 = y0 - 1.0f + 2.0f * unskew;

    float sum = corner_contribution(x0, y0, cell_i, cell_j, seed)
              + corner_contribution(x1, y1, cell_i + step_i, cell_j + step_j, seed)
              + corner_contribution(x2, y2, cell_i + 1, cell_j + 1, seed);
    return 70.0f * sum;                  /* масштаб, чтобы результат укладывался в [-1; 1] */
}

/** @brief Несколько слоёв симплекс-шума: крупные холмы плюс мелкие неровности. Результат около -1..1. */
static float fractal_noise(float x, float y, uint32_t seed) {
    float sum = 0.0f, amplitude = 1.0f, total = 0.0f, frequency = 1.0f;
    for (int octave = 0; octave < OCTAVES; octave++) {
        sum += amplitude * simplex_noise(x * frequency, y * frequency, seed + (uint32_t)octave * 1013u);
        total += amplitude;
        amplitude *= PERSISTENCE;
        frequency *= 2.0f;
    }
    return sum / total;
}

/** @brief Ограничивает значение диапазоном [0, 1]. */
static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
/**
 * @brief Плавное преобразование t из [0, 1] с нулевой производной на концах.
 * @details Полином t² * (3 - 2 * t) используется для плавного изменения
 *          вероятности появления деревьев.
 */
static float smooth_step(float t) { return t * t * (3.0f - 2.0f * t); }

/** @brief Ставит блок, только если ячейка пуста (листва не должна затирать стволы и землю). */
static void put_if_air(World *w, int x, int y, int z, uint8_t block) {
    if (world_get(w, x, y, z) == BLOCK_AIR) world_set(w, x, y, z, block);
}

/**
 * @brief Сажает дерево: ствол из блоков бревна и шапка из листвы.
 * @param base_z номер первой ячейки над землёй (там встанет нижний блок ствола)
 */
static void plant_tree(World *w, int x, int y, int base_z, uint32_t random_bits) {
    int trunk = 4 + (int)(random_bits % 3u);                        /* высота ствола 4..6 */
    int top_z = base_z + trunk - 1;                                 /* верхний блок ствола */
    for (int z = base_z; z <= top_z; z++) world_set(w, x, y, z, BLOCK_LOG);

    /* Шапка: два нижних слоя радиуса 2, два верхних радиуса 1. Углы слоёв радиуса 2 иногда срезаются. */
    for (int layer = -2; layer <= 1; layer++) {
        int radius = (layer <= -1) ? 2 : 1;
        for (int dy = -radius; dy <= radius; dy++) {
            for (int dx = -radius; dx <= radius; dx++) {
                bool corner = (dx == radius || dx == -radius) && (dy == radius || dy == -radius);
                if (corner && (radius == 2 || layer == 1)) {
                    uint32_t bit = (random_bits >> (4 + (uint32_t)((dx + 2) * 5 + (dy + 2) + layer + 2) % 20u)) & 1u;
                    if (bit) continue;                              /* срезанный угол */
                }
                put_if_air(w, x + dx, y + dy, top_z + layer, BLOCK_LEAVES);
            }
        }
    }
}

/** @brief Расставляет деревья: по одному на клетку TREE_CELL x TREE_CELL с вероятностью, зависящей от "лесистости". */
static void plant_forests(World *w, uint32_t seed) {
    const int margin = 3;                                           /* у края мира не сажаем: шапка не должна выходить за границу */
    for (int cell_y = 0; cell_y < w->sy / TREE_CELL; cell_y++) {
        for (int cell_x = 0; cell_x < w->sx / TREE_CELL; cell_x++) {
            uint32_t bits = hash_node(cell_x, cell_y, seed + 9001u);
            int x = cell_x * TREE_CELL + 1 + (int)(bits % 4u);      /* положение дерева в клетке: отступ 1..4 */
            int y = cell_y * TREE_CELL + 1 + (int)((bits >> 3) % 4u);
            if (x < margin || y < margin || x >= w->sx - margin || y >= w->sy - margin) continue;

            /* Лесистость: свой шум с другим зерном. Выше порога появляются рощи, ниже - поляны. */
            float forest = 0.5f + 0.5f * fractal_noise((float)x / DESERT_SCALE * 1.6f, (float)y / DESERT_SCALE * 1.6f, seed + 700u);
            float chance = smooth_step(clamp01((forest - 0.45f) / 0.25f)) * 0.85f;   /* вероятность дерева в клетке */
            if ((float)((bits >> 8) & 0xFFFFu) / 65535.0f >= chance) continue;

            int ground_z = worldgen_surface_z(w, x, y);             /* первая свободная ячейка над землёй */
            if (ground_z < 1 || ground_z + 10 >= w->sz) continue;
            if (world_get(w, x, y, ground_z - 1) != BLOCK_GRASS) continue;          /* только на траве */
            plant_tree(w, x, y, ground_z, bits >> 11);
        }
    }
}

void worldgen_terrain(World *w, uint32_t seed) {
    const int sx = w->sx, sy = w->sy, sz = w->sz;
    const int min_height = (int)((float)sz * HEIGHT_MIN_FRAC);      /* самая низкая поверхность */
    const int max_height = (int)((float)sz * HEIGHT_MAX_FRAC);      /* самая высокая */

    for (int y = 0; y < sy; y++) {
        for (int x = 0; x < sx; x++) {
            /* Симплекс-шум лежит около 0. Функция v / (1 + |v|) плавно сжимает его в диапазон 0..1:
               середина почти линейна, а у краёв кривая выполаживается и вершины не упираются в потолок. */
            float n = fractal_noise((float)x / HILL_SCALE, (float)y / HILL_SCALE, seed);
            float stretched = n * NOISE_GAIN;
            float t = 0.5f + 0.5f * stretched / (1.0f + fabsf(stretched)); /* 0..1: относительная высота холма */
            int height = min_height + (int)(t * (float)(max_height - min_height));   /* z верхнего блока */

            float desert = fractal_noise((float)x / DESERT_SCALE, (float)y / DESERT_SCALE, seed + 500u);
            bool sandy = desert > DESERT_LEVEL;                                       /* пустынный участок */
            bool rocky = t > ROCK_T;                                                  /* скалистая вершина */
            int dirt_depth = 3 + (int)(hash_node(x, y, seed + 77u) & 1u);             /* 3 или 4 слоя под поверхностью */

            for (int z = 0; z <= height; z++) {
                uint8_t block;
                if (z == 0)                              block = BLOCK_BEDROCK;       /* нижний слой */
                else if (z == height && rocky)           block = BLOCK_STONE;
                else if (z >= height - dirt_depth && rocky) block = BLOCK_STONE;
                else if (sandy && z >= height - 2)       block = BLOCK_SAND;          /* три слоя песка */
                else if (z == height)                    block = BLOCK_GRASS;
                else if (z >= height - dirt_depth)       block = BLOCK_DIRT;
                else                                     block = BLOCK_STONE;
                world_set(w, x, y, z, block);
            }
        }
    }
    plant_forests(w, seed);
}

int worldgen_surface_z(const World *w, int x, int y) {
    for (int z = w->sz - 1; z >= 0; z--)
        if (world_get(w, x, y, z) != 0) return z + 1;
    return 0;
}
