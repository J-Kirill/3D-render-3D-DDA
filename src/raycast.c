/** @file raycast.c
*  @brief Реализация алгоритма трассировки лучей на C. */
#include <math.h>
#include <stddef.h>
#include "include/raycast.h"

/**
 * @brief Подготовка одной оси: направление шага и обратная величина компоненты направления.
 * @param dir     компонента направления луча по этой оси
 * @param step    [out] +1, -1 или 0 (луч параллелен оси)
 * @param inv_dir [out] 1 / dir (для параллельной оси INFINITY, не используется)
 */
static inline void axis_setup(float dir, int *step, float *inv_dir) {
    if (dir > 0.0f)      { *step =  1; *inv_dir = 1.0f / dir; }
    else if (dir < 0.0f) { *step = -1; *inv_dir = 1.0f / dir; }
    else                 { *step =  0; *inv_dir = INFINITY; }
}

/**
 * @brief Момент t, когда луч пересечёт ближайшую границу ячейки по одной оси.
 * @param step    направление шага по оси: +1, -1 или 0
 * @param index   номер текущей ячейки по этой оси (блока или кирпича)
 * @param unit    размер ячейки в блоках (1, BRICK_SIZE или SUPERBRICK_SIZE)
 * @param origin  координата источника луча по этой оси
 * @param inv_dir 1 / (компонента направления по этой оси)
 * @return t до границы или INFINITY, если луч параллелен оси
 */
static inline float boundary_time(int step, int index, int unit, float origin, float inv_dir) {
    if (step == 0) return INFINITY;
    int boundary = (step > 0 ? index + 1 : index) * unit;   /* координата плоскости границы */
    return ((float)boundary - origin) * inv_dir;
}

/**
 * @brief Блок входа в кирпич по одной оси.
 * @param is_entry_axis true, если луч вошёл в кирпич именно через эту ось
 * @param step          направление шага по оси
 * @param brick         номер кирпича по оси
 * @param origin, dir   источник и направление луча по оси
 * @param t             момент входа в кирпич
 */
static inline int entry_cell(bool is_entry_axis, int step, int brick, float origin, float dir, float t) {
    int low = brick * BRICK_SIZE;                 /* первый блок кирпича по оси */
    int high = low + BRICK_SIZE - 1;              /* последний блок кирпича по оси */
    if (is_entry_axis) return (step > 0) ? low : high;
    int c = (int)floorf(origin + dir * t);        /* блок, где луч в момент t; зажимаем в границы кирпича */
    return (c < low) ? low : (c > high ? high : c);
}

bool raycast(const World *w, Vec3 o, Vec3 d, float max_t, Hit *hit) {
    const int bricks_x = w->bx, bricks_y = w->by, bricks_z = w->bz;

    int step_x, step_y, step_z;                   /* направление шага по осям: +1, -1, 0 */
    float inv_x, inv_y, inv_z;                    /* 1 / компонента направления */
    axis_setup(d.x, &step_x, &inv_x);
    axis_setup(d.y, &step_y, &inv_y);
    axis_setup(d.z, &step_z, &inv_z);

    int cell_x = (int)o.x, cell_y = (int)o.y, cell_z = (int)o.z;       /* текущий блок */
    int brick_x = cell_x >> BRICK_SHIFT, brick_y = cell_y >> BRICK_SHIFT, brick_z = cell_z >> BRICK_SHIFT;

    /* Границы блоков нужны только внутри непустого кирпича. */
    float tc_x, tc_y, tc_z;
    float tb_x = boundary_time(step_x, brick_x, BRICK_SIZE, o.x, inv_x);
    float tb_y = boundary_time(step_y, brick_y, BRICK_SIZE, o.y, inv_y);
    float tb_z = boundary_time(step_z, brick_z, BRICK_SIZE, o.z, inv_z);

    /* Выше z = top блоков нет: луч, идущий вверх, дальше этой плоскости ничего не встретит. */
    if (step_z > 0) {
        float t_top = ((float)w->top - o.z) * inv_z;   /* t, когда луч достигнет плоскости z = top */
        if (t_top < max_t) max_t = t_top;              /* дальше этого t искать бессмысленно */
    }

    /* индекс блока в массиве blocks и его изменение при шаге по осям */
    ptrdiff_t idx;
    const ptrdiff_t idx_step_x = step_x * 16;
    const ptrdiff_t idx_step_y = step_y * 4;
    const ptrdiff_t idx_step_z = step_z;

    ptrdiff_t brick_idx = world_brick_index(w, brick_x, brick_y, brick_z);
    uint64_t section_mask = w->superbricks[brick_idx >> 6];
    uint64_t mask = (section_mask & (UINT64_C(1) << (brick_idx & 63)))
                    ? w->bricks[brick_idx] : 0;
    bool in_brick = (mask != 0);  /* true: идём по блокам; false: прыгаем по кирпичам */

    int axis = 0, sign = 0;                       /* ось и знак последнего шага */
    float t = 0.0f;                               /* расстояние до последней пересечённой границы */
    int steps = 0;

    if (!in_brick) goto check_superbrick;
    idx = (brick_idx << 6) | world_local_index(cell_x, cell_y, cell_z);
    tc_x = boundary_time(step_x, cell_x, 1, o.x, inv_x);
    tc_y = boundary_time(step_y, cell_y, 1, o.y, inv_y);
    tc_z = boundary_time(step_z, cell_z, 1, o.z, inv_z);

    for (;;) {
        if (in_brick) {
            /* мелкий шаг по блокам внутри непустого кирпича */
            if (tc_x < tc_y) axis = (tc_x < tc_z) ? 0 : 2;
            else             axis = (tc_y < tc_z) ? 1 : 2;
            switch (axis) {
            case 0:
                t = tc_x;  if (t > max_t) goto miss;
                cell_x += step_x;  idx += idx_step_x;  sign = step_x;  steps++;
                if ((cell_x >> BRICK_SHIFT) != brick_x) {              /* вышли из кирпича */
                    brick_x += step_x;
                    if ((unsigned)brick_x >= (unsigned)bricks_x) goto miss;
                    tb_x = boundary_time(step_x, brick_x, BRICK_SIZE, o.x, inv_x);
                    if ((brick_x & 3) == (step_x > 0 ? 0 : 3)) {
                        brick_idx = world_brick_index(w, brick_x, brick_y, brick_z);
                        section_mask = w->superbricks[brick_idx >> 6];
                    }
                    else brick_idx += idx_step_x;
                    if ((mask = (section_mask & (UINT64_C(1) << (brick_idx & 63))) ? w->bricks[brick_idx] : 0) == 0) { in_brick = false; goto check_superbrick; }
                    idx = (brick_idx << 6) | world_local_index(cell_x, cell_y, cell_z);
                }
                tc_x = boundary_time(step_x, cell_x, 1, o.x, inv_x);
                break;
            case 1:
                t = tc_y;  if (t > max_t) goto miss;
                cell_y += step_y;  idx += idx_step_y;  sign = step_y;  steps++;
                if ((cell_y >> BRICK_SHIFT) != brick_y) {
                    brick_y += step_y;
                    if ((unsigned)brick_y >= (unsigned)bricks_y) goto miss;
                    tb_y = boundary_time(step_y, brick_y, BRICK_SIZE, o.y, inv_y);
                    if ((brick_y & 3) == (step_y > 0 ? 0 : 3)) {
                        brick_idx = world_brick_index(w, brick_x, brick_y, brick_z);
                        section_mask = w->superbricks[brick_idx >> 6];
                    }
                    else brick_idx += idx_step_y;
                    if ((mask = (section_mask & (UINT64_C(1) << (brick_idx & 63))) ? w->bricks[brick_idx] : 0) == 0) { in_brick = false; goto check_superbrick; }
                    idx = (brick_idx << 6) | world_local_index(cell_x, cell_y, cell_z);
                }
                tc_y = boundary_time(step_y, cell_y, 1, o.y, inv_y);
                break;
            default:
                t = tc_z;  if (t > max_t) goto miss;
                cell_z += step_z;  idx += idx_step_z;  sign = step_z;  steps++;
                if ((cell_z >> BRICK_SHIFT) != brick_z) {
                    brick_z += step_z;
                    if ((unsigned)brick_z >= (unsigned)bricks_z) goto miss;
                    tb_z = boundary_time(step_z, brick_z, BRICK_SIZE, o.z, inv_z);
                    if ((brick_z & 3) == (step_z > 0 ? 0 : 3)) {
                        brick_idx = world_brick_index(w, brick_x, brick_y, brick_z);
                        section_mask = w->superbricks[brick_idx >> 6];
                    }
                    else brick_idx += idx_step_z;
                    if ((mask = (section_mask & (UINT64_C(1) << (brick_idx & 63))) ? w->bricks[brick_idx] : 0) == 0) { in_brick = false; goto check_superbrick; }
                    idx = (brick_idx << 6) | world_local_index(cell_x, cell_y, cell_z);
                }
                tc_z = boundary_time(step_z, cell_z, 1, o.z, inv_z);
                break;
            }
            if (mask & (UINT64_C(1) << (idx & 63))) goto found;
        } else {
step_brick:
            /* крупный шаг по кирпичам, пока они пусты */
            if (tb_x < tb_y) axis = (tb_x < tb_z) ? 0 : 2;
            else             axis = (tb_y < tb_z) ? 1 : 2;
            switch (axis) {
            case 0:
                t = tb_x;  if (t > max_t) goto miss;
                brick_x += step_x;  sign = step_x;  steps++;
                if ((unsigned)brick_x >= (unsigned)bricks_x) goto miss;
                tb_x = boundary_time(step_x, brick_x, BRICK_SIZE, o.x, inv_x);
                if ((brick_x & 3) == (step_x > 0 ? 0 : 3)) {
                    brick_idx = world_brick_index(w, brick_x, brick_y, brick_z);
                    section_mask = w->superbricks[brick_idx >> 6];
                }
                else brick_idx += idx_step_x;
                break;
            case 1:
                t = tb_y;  if (t > max_t) goto miss;
                brick_y += step_y;  sign = step_y;  steps++;
                if ((unsigned)brick_y >= (unsigned)bricks_y) goto miss;
                tb_y = boundary_time(step_y, brick_y, BRICK_SIZE, o.y, inv_y);
                if ((brick_y & 3) == (step_y > 0 ? 0 : 3)) {
                    brick_idx = world_brick_index(w, brick_x, brick_y, brick_z);
                    section_mask = w->superbricks[brick_idx >> 6];
                }
                else brick_idx += idx_step_y;
                break;
            default:
                t = tb_z;  if (t > max_t) goto miss;
                brick_z += step_z;  sign = step_z;  steps++;
                if ((unsigned)brick_z >= (unsigned)bricks_z) goto miss;
                tb_z = boundary_time(step_z, brick_z, BRICK_SIZE, o.z, inv_z);
                if ((brick_z & 3) == (step_z > 0 ? 0 : 3)) {
                    brick_idx = world_brick_index(w, brick_x, brick_y, brick_z);
                    section_mask = w->superbricks[brick_idx >> 6];
                }
                else brick_idx += idx_step_z;
                break;
            }
            if ((mask = (section_mask & (UINT64_C(1) << (brick_idx & 63))) ? w->bricks[brick_idx] : 0) == 0) {
                /* Проверяем новый суперкирпич только при пересечении его границы. */
                int b = axis == 0 ? brick_x : (axis == 1 ? brick_y : brick_z);
                if ((b & 3) == (sign > 0 ? 0 : 3)) goto check_superbrick;
                continue;
            }

enter_brick:

            /* Вошли в непустой кирпич: найти блок входа и t до границ его блоков. */
            cell_x = entry_cell(axis == 0, step_x, brick_x, o.x, d.x, t);
            cell_y = entry_cell(axis == 1, step_y, brick_y, o.y, d.y, t);
            cell_z = entry_cell(axis == 2, step_z, brick_z, o.z, d.z, t);
            idx = (brick_idx << 6) | world_local_index(cell_x, cell_y, cell_z);
            tc_x = boundary_time(step_x, cell_x, 1, o.x, inv_x);
            tc_y = boundary_time(step_y, cell_y, 1, o.y, inv_y);
            tc_z = boundary_time(step_z, cell_z, 1, o.z, inv_z);
            in_brick = true;
            if (mask & (UINT64_C(1) << (idx & 63))) goto found;
        }
    }

check_superbrick:
    /* Координаты суперкирпича в сетке 16x16x16. */
    int super_x = brick_x >> (SUPERBRICK_SHIFT - BRICK_SHIFT);
    int super_y = brick_y >> (SUPERBRICK_SHIFT - BRICK_SHIFT);
    int super_z = brick_z >> (SUPERBRICK_SHIFT - BRICK_SHIFT);
    ptrdiff_t super_idx = brick_idx >> 6;
    if (section_mask != 0) goto step_brick;

    /* t до границ суперкирпича; вычисляются только при подъёме на этот уровень. */
    float ts_x = boundary_time(step_x, super_x, SUPERBRICK_SIZE, o.x, inv_x);
    float ts_y = boundary_time(step_y, super_y, SUPERBRICK_SIZE, o.y, inv_y);
    float ts_z = boundary_time(step_z, super_z, SUPERBRICK_SIZE, o.z, inv_z);
    const ptrdiff_t super_step_y = (ptrdiff_t)step_y * w->sbz;
    const ptrdiff_t super_step_x = (ptrdiff_t)step_x * w->sbz * w->sby;

    do {
        if (ts_x < ts_y) axis = (ts_x < ts_z) ? 0 : 2;
        else             axis = (ts_y < ts_z) ? 1 : 2;
        switch (axis) {
        case 0:
            t = ts_x;  if (t > max_t) goto miss;
            super_x += step_x;  super_idx += super_step_x;  sign = step_x;  steps++;
            if ((unsigned)super_x >= (unsigned)w->sbx) goto miss;
            ts_x = boundary_time(step_x, super_x, SUPERBRICK_SIZE, o.x, inv_x);
            break;
        case 1:
            t = ts_y;  if (t > max_t) goto miss;
            super_y += step_y;  super_idx += super_step_y;  sign = step_y;  steps++;
            if ((unsigned)super_y >= (unsigned)w->sby) goto miss;
            ts_y = boundary_time(step_y, super_y, SUPERBRICK_SIZE, o.y, inv_y);
            break;
        default:
            t = ts_z;  if (t > max_t) goto miss;
            super_z += step_z;  super_idx += step_z;  sign = step_z;  steps++;
            if ((unsigned)super_z >= (unsigned)w->sbz) goto miss;
            ts_z = boundary_time(step_z, super_z, SUPERBRICK_SIZE, o.z, inv_z);
            break;
        }
    } while ((section_mask = w->superbricks[super_idx]) == 0);

    /* Вход в непустой суперкирпич: та же entry_cell, но в единицах малых кирпичей. */
    brick_x = entry_cell(axis == 0, step_x, super_x, o.x / BRICK_SIZE, d.x / BRICK_SIZE, t);
    brick_y = entry_cell(axis == 1, step_y, super_y, o.y / BRICK_SIZE, d.y / BRICK_SIZE, t);
    brick_z = entry_cell(axis == 2, step_z, super_z, o.z / BRICK_SIZE, d.z / BRICK_SIZE, t);
    tb_x = boundary_time(step_x, brick_x, BRICK_SIZE, o.x, inv_x);
    tb_y = boundary_time(step_y, brick_y, BRICK_SIZE, o.y, inv_y);
    tb_z = boundary_time(step_z, brick_z, BRICK_SIZE, o.z, inv_z);
    brick_idx = world_brick_index(w, brick_x, brick_y, brick_z);
    if ((mask = (section_mask & (UINT64_C(1) << (brick_idx & 63))) ? w->bricks[brick_idx] : 0) != 0) goto enter_brick;
    goto step_brick;

found:
    hit->block = w->blocks[idx];
    hit->axis  = axis;
    hit->sign  = sign;
    hit->t     = t;
    hit->x = cell_x;  hit->y = cell_y;  hit->z = cell_z;
    hit->steps = steps;
    return true;
miss:
    hit->steps = steps;
    return false;
}
