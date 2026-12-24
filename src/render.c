/** @file render.c
*  @brief Формирование лучей, расчёт цветов пикселей и управление пулом потоков. */
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include "include/render.h"
#include "include/blocks.h"

/* Выбор реализации при сборке. */
#ifdef USE_ASM_RAYCAST
#define RENDER_RAYCAST raycast_asm
#else
#define RENDER_RAYCAST raycast
#endif

#define MAX_DIST   192.0f      /* дальность луча, блоков */
#define FOG_START  160.0f      /* с этого расстояния начинается туман; к MAX_DIST блок полностью тонет в нём */

#define SKY_R 135
#define SKY_G 206
#define SKY_B 235

/**
 * @brief Яркость грани в долях 1/256: верх светлее всего, низ темнее, боковые по-разному.
 * @param axis ось последнего шага DDA (0 = X, 1 = Y, 2 = Z)
 * @param sign направление шага по оси: +1 или -1
 */
static inline int face_light(int axis, int sign) {
    if (axis == 2) return (sign < 0) ? 256 : 128;     /* шаг вниз = видим верхнюю грань */
    return (axis == 0) ? 205 : 166;                   /* примерно 0.8 и 0.65 */
}

/**
 * @brief Применяет яркость грани и туман к цвету.
 * @param color    исходный цвет (текстура или сплошной)
 * @param light256 яркость, 0..256 (256 = без изменений)
 * @param fog256   доля тумана, 0..256 (0 = нет тумана, 256 = цвет неба)
 */
static inline uint32_t shade(uint32_t color, int light256, int fog256) {
    int r = (int)((color >> 16) & 0xFF) * light256 >> 8;
    int g = (int)((color >> 8) & 0xFF) * light256 >> 8;
    int b = (int)(color & 0xFF) * light256 >> 8;
    r = (r * (256 - fog256) + SKY_R * fog256) >> 8;
    g = (g * (256 - fog256) + SKY_G * fog256) >> 8;
    b = (b * (256 - fog256) + SKY_B * fog256) >> 8;
    return rgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
}

/** @brief Сплошной цвет блока без текстуры (запасной вариант, если файла текстуры нет). */
static uint32_t flat_color(uint8_t id) {
    switch (id) {
        case BLOCK_GRASS:   return rgb(90, 170, 60);
        case BLOCK_DIRT:    return rgb(130, 90, 50);
        case BLOCK_STONE:   return rgb(130, 130, 130);
        case BLOCK_LOG:     return rgb(100, 75, 45);
        case BLOCK_PLANKS:  return rgb(160, 128, 79);
        case BLOCK_LEAVES:  return rgb(48, 99, 26);
        case BLOCK_SAND:    return rgb(218, 207, 162);
        case BLOCK_COBBLE:  return rgb(115, 115, 115);
        case BLOCK_BRICKS:  return rgb(157, 102, 86);
        case BLOCK_BEDROCK: return rgb(84, 84, 84);
        default:            return rgb(255, 0, 255);      /* неизвестный блок: ярко-розовый */
    }
}

/** @brief Осветляет цвет: смешивает с белым, доля 77/256 (около 30%). */
static inline uint32_t highlight(uint32_t color) {
    int r = (int)((color >> 16) & 0xFF), g = (int)((color >> 8) & 0xFF), b = (int)(color & 0xFF);
    r += ((255 - r) * 77) >> 8;
    g += ((255 - g) * 77) >> 8;
    b += ((255 - b) * 77) >> 8;
    return rgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
}

/**
 * @brief Рисует строки [y_begin, y_end) общего кадрового буфера.
 * @details Формирует базис камеры и направление луча для каждого пикселя,
 *          трассирует луч, вычисляет текстурные координаты, освещение и туман.
 *          Разные потоки могут одновременно рисовать непересекающиеся строки.
 * @return Суммарное количество шагов DDA в обработанных строках.
 */
static uint64_t render_rows(uint32_t *fb, int W, int H, const World *w, const Camera *c,
                            const TextureSet *textures, const BlockTarget *target,
                            int y_begin, int y_end) {
    /* Базис камеры из yaw и pitch: вперёд, вправо, вверх. */
    float cp = cosf(c->pitch), sp = sinf(c->pitch);
    float cyaw = cosf(c->yaw), syaw = sinf(c->yaw);
    Vec3 fwd   = {cp * cyaw, cp * syaw, sp};
    Vec3 right = {syaw, -cyaw, 0.0f};
    Vec3 up    = {-sp * cyaw, -sp * syaw, cp};

    float tan_half = tanf(c->fov * 0.5f);
    float aspect = (float)W / (float)H;
    const float fog_scale = 256.0f / (MAX_DIST - FOG_START);   /* перевод расстояния в долю тумана */
    uint64_t total_steps = 0;
    const bool has_target = target && target->valid;           /* есть ли что подсвечивать */
    const int target_x = has_target ? target->hit.x : 0;       /* ячейка подсвечиваемого блока */
    const int target_y = has_target ? target->hit.y : 0;
    const int target_z = has_target ? target->hit.z : 0;

    for (int y = y_begin; y < y_end; y++) {
        float v = (1.0f - 2.0f * (y + 0.5f) / H) * tan_half;
        Vec3 row = {fwd.x + up.x * v,               /* общая часть луча для всей строки */
                    fwd.y + up.y * v,
                    fwd.z + up.z * v};
        for (int x = 0; x < W; x++) {
            float u = (2.0f * (x + 0.5f) / W - 1.0f) * aspect * tan_half;
            Vec3 d = {row.x + right.x * u, row.y + right.y * u, row.z + right.z * u};
            float inv_len = 1.0f / sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
            d.x *= inv_len;  d.y *= inv_len;  d.z *= inv_len;

            Hit h;
            if (!RENDER_RAYCAST(w, c->pos, d, MAX_DIST, &h)) {
                fb[y * W + x] = rgb(SKY_R, SKY_G, SKY_B);          /* небо */
                total_steps += (uint64_t)h.steps;
                continue;
            }
            total_steps += (uint64_t)h.steps;

            /* Точка попадания внутри блока: каждая координата от 0 до 1 (hit.x/y/z = ячейка блока). */
            float local_x = c->pos.x + d.x * h.t - (float)h.x;
            float local_y = c->pos.y + d.y * h.t - (float)h.y;
            float local_z = c->pos.z + d.z * h.t - (float)h.z;

            /* Координаты текстуры (u, v) и сторона блока. u идёт слева направо для зрителя,
               v сверху вниз; на боковых гранях v = 1 - local_z, чтобы верх текстуры был вверху. */
            float tex_u, tex_v;
            Face face;
            if (h.axis == 2) {                                     /* верхняя или нижняя грань */
                face = (h.sign < 0) ? FACE_TOP : FACE_BOTTOM;
                tex_u = local_x;
                tex_v = (face == FACE_TOP) ? 1.0f - local_y : local_y;   /* сверху и снизу v идёт в разные стороны, иначе узор зеркален */
            } else {
                face = FACE_SIDE;
                tex_v = 1.0f - local_z;
                if (h.axis == 0) tex_u = (h.sign > 0) ? 1.0f - local_y : local_y;   /* грани, перпендикулярные X */
                else             tex_u = (h.sign > 0) ? local_x : 1.0f - local_x;   /* грани, перпендикулярные Y */
            }

            const Texture *tex = texture_for(textures, h.block, face);
            uint32_t color = tex ? texture_sample(tex, tex_u, tex_v) : flat_color(h.block);

            int fog = (h.t > FOG_START) ? (int)((h.t - FOG_START) * fog_scale) : 0;
            if (fog > 256) fog = 256;
            uint32_t pixel = shade(color, face_light(h.axis, h.sign), fog);
            if (has_target && h.x == target_x && h.y == target_y && h.z == target_z) pixel = highlight(pixel);
            fb[y * W + x] = pixel;
        }
    }
    return total_steps;
}

#define RENDER_THREADS 32

#ifndef RENDER_CHUNK_ROWS
#define RENDER_CHUNK_ROWS 4
#endif
_Static_assert(RENDER_CHUNK_ROWS > 0, "RENDER_CHUNK_ROWS must be positive");

/** @brief Общие параметры кадра, неизменные до завершения всех потоков. */
typedef struct {
    uint32_t *fb;
    int W, H;
    const World *w;
    const Camera *c;
    const TextureSet *textures;
    const BlockTarget *target;
} RenderJob;

/** @brief Постоянный пул; mutex защищает состояние кадра,
 *         next_row — атомарный счётчик свободных строк. */
static struct {
    pthread_t threads[RENDER_THREADS];
    pthread_mutex_t mutex;
    pthread_cond_t start, done;
    RenderJob job;
    atomic_int next_row;
    uint64_t generation, total_steps;
    int count, remaining;
    bool stop;
} pool;

/**
 * @brief Рабочая функция постоянного пула потоков рендерера.
 * @details Ждёт изменения pool.generation посредством условной переменной start.
 *          Локальная переменная seen не позволяет одному потоку повторно
 *          обработать уже завершённое задание на кадр.
 *          Через атомарный next_row забирает непересекающиеся порции строк,
 *          пока не исчерпаны все задачи. Последний завершивший поток
 *          уведомляет главный поток посредством условной переменной done.
 * @param arg не используется; требуется сигнатурой pthread_create
 * @return NULL после остановки пула
 */
static void *render_worker(void *arg) {
    (void)arg;
    uint64_t seen = 0;
    pthread_mutex_lock(&pool.mutex);
    for (;;) {
        while (!pool.stop && seen == pool.generation)
            pthread_cond_wait(&pool.start, &pool.mutex);
        if (pool.stop) break;
        seen = pool.generation;
        RenderJob job = pool.job;
        pthread_mutex_unlock(&pool.mutex);

        uint64_t steps = 0;
        for (;;) {
            /* Атомарно резервируем очередной непересекающийся диапазон строк.
               relaxed достаточно: параметры кадра передаются под мьютексом,
               next_row служит только для распределения диапазонов. */
            int y_begin = atomic_fetch_add_explicit(&pool.next_row,
                                                   RENDER_CHUNK_ROWS,
                                                   memory_order_relaxed);
            if (y_begin >= job.H) break;

            /* Последняя задача может содержать меньше строк. */
            int y_end = job.H - y_begin < RENDER_CHUNK_ROWS
                        ? job.H : y_begin + RENDER_CHUNK_ROWS;
            steps += render_rows(job.fb, job.W, job.H, job.w, job.c,
                                 job.textures, job.target, y_begin, y_end);
        }

        pthread_mutex_lock(&pool.mutex);
        pool.total_steps += steps;
        if (--pool.remaining == 0) pthread_cond_signal(&pool.done);
    }
    pthread_mutex_unlock(&pool.mutex);
    return NULL;
}

bool render_init(int count) {
    if (pool.count || count < 1 || count > RENDER_THREADS) return false;
    if (count == 1) return true; /* последовательный режим для замеров */
    if (pthread_mutex_init(&pool.mutex, NULL)) return false;
    if (pthread_cond_init(&pool.start, NULL)) {
        pthread_mutex_destroy(&pool.mutex);
        return false;
    }
    if (pthread_cond_init(&pool.done, NULL)) {
        pthread_cond_destroy(&pool.start);
        pthread_mutex_destroy(&pool.mutex);
        return false;
    }
    pool.stop = false;
    pool.generation = 0;
    atomic_init(&pool.next_row, 0);
    for (int i = 0; i < count; i++) {
        if (pthread_create(&pool.threads[i], NULL, render_worker, NULL)) {
            if (pool.count) render_destroy();
            else {
                pthread_cond_destroy(&pool.done);
                pthread_cond_destroy(&pool.start);
                pthread_mutex_destroy(&pool.mutex);
            }
            return false;
        }
        pool.count++;
    }
    return true;
}

void render_destroy(void) {
    if (!pool.count) return;
    pthread_mutex_lock(&pool.mutex);
    pool.stop = true;
    pthread_cond_broadcast(&pool.start);
    pthread_mutex_unlock(&pool.mutex);
    for (int i = 0; i < pool.count; i++) pthread_join(pool.threads[i], NULL);
    pthread_cond_destroy(&pool.done);
    pthread_cond_destroy(&pool.start);
    pthread_mutex_destroy(&pool.mutex);
    pool.count = 0;
}

uint64_t render_frame(uint32_t *fb, int W, int H, const World *w, const Camera *c,
                      const TextureSet *textures, const BlockTarget *target) {
    if (!pool.count) return render_rows(fb, W, H, w, c, textures, target, 0, H);

    pthread_mutex_lock(&pool.mutex);
    pool.job = (RenderJob){fb, W, H, w, c, textures, target};
    pool.total_steps = 0;
    pool.remaining = pool.count;

    /* Сбрасываем очередь задач до пробуждения работников. */
    atomic_store_explicit(&pool.next_row, 0, memory_order_relaxed);
    pool.generation++;
    pthread_cond_broadcast(&pool.start);
    while (pool.remaining != 0) pthread_cond_wait(&pool.done, &pool.mutex);
    uint64_t steps = pool.total_steps;
    pthread_mutex_unlock(&pool.mutex);
    return steps;
}
