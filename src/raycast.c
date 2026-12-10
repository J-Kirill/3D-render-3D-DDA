#include <math.h>
#include <stddef.h>
#include "include/raycast.h"

/**
 * @brief Подготовка одной оси: направление шага, t_delta, t_max.
 * @param pos     координата источника по этой оси
 * @param dir     компонента направления луча по этой оси
 * @param cell    ячейка источника по этой оси
 * @param step    [out] +1, -1 или 0 (луч параллелен оси)
 * @param t_delta [out] прирост t на одну ячейку по этой оси
 * @param t_max   [out] t, при котором луч пересечёт ближайшую границу
 */
static inline void axis_setup(float pos, float dir, int cell,
                              int *step, float *t_delta, float *t_max) {
    if (dir > 0.0f) {
        *step    = 1;
        *t_delta = 1.0f / dir;
        *t_max   = ((float)(cell + 1) - pos) * *t_delta;
    } else if (dir < 0.0f) {
        *step    = -1;
        *t_delta = -1.0f / dir;
        *t_max   = (pos - (float)cell) * *t_delta;
    } else {
        *step    = 0;
        *t_delta = INFINITY;
        *t_max   = INFINITY;
    }
}

bool raycast(const World *w, Vec3 o, Vec3 d, float max_t, Hit *hit) {
    const int size_x = w->sx, size_y = w->sy, size_z = w->sz;

    /* Источник внутри мира, координаты не отрицательные, поэтому (int) = floor. */
    int cell_x = (int)o.x, cell_y = (int)o.y, cell_z = (int)o.z;

    int step_x, step_y, step_z;
    float t_delta_x, t_delta_y, t_delta_z;
    float t_max_x, t_max_y, t_max_z;
    axis_setup(o.x, d.x, cell_x, &step_x, &t_delta_x, &t_max_x);
    axis_setup(o.y, d.y, cell_y, &step_y, &t_delta_y, &t_max_y);
    axis_setup(o.z, d.z, cell_z, &step_z, &t_delta_z, &t_max_z);

    /* Индекс блока в плоском массиве и его изменение при шаге по каждой оси. */
    ptrdiff_t idx = ((ptrdiff_t)cell_z * size_y + cell_y) * size_x + cell_x;
    const ptrdiff_t idx_step_x = step_x;
    const ptrdiff_t idx_step_y = (ptrdiff_t)step_y * size_x;
    const ptrdiff_t idx_step_z = (ptrdiff_t)step_z * size_x * size_y;

    int steps = 0;
    for (;;) {
        int axis;                                   /* ось ближайшей границы */
        if (t_max_x < t_max_y) axis = (t_max_x < t_max_z) ? 0 : 2;
        else                   axis = (t_max_y < t_max_z) ? 1 : 2;

        float t;                                    /* расстояние до этой границы */
        int sign;                                   /* знак шага по этой оси */
        switch (axis) {
        case 0:
            t = t_max_x;
            if (t > max_t) goto miss;
            cell_x += step_x;
            if ((unsigned)cell_x >= (unsigned)size_x) goto miss;
            idx += idx_step_x;  t_max_x += t_delta_x;  sign = step_x;
            break;
        case 1:
            t = t_max_y;
            if (t > max_t) goto miss;
            cell_y += step_y;
            if ((unsigned)cell_y >= (unsigned)size_y) goto miss;
            idx += idx_step_y;  t_max_y += t_delta_y;  sign = step_y;
            break;
        default:
            t = t_max_z;
            if (t > max_t) goto miss;
            cell_z += step_z;
            if ((unsigned)cell_z >= (unsigned)size_z) goto miss;
            idx += idx_step_z;  t_max_z += t_delta_z;  sign = step_z;
            break;
        }
        steps++;

        uint8_t block = w->blocks[idx];             /* границы уже проверены выше */
        if (block != 0) {
            hit->block = block;  hit->axis = axis;  hit->sign = sign;  hit->t = t;
            hit->x = cell_x;  hit->y = cell_y;  hit->z = cell_z;
            hit->steps = steps;
            return true;
        }
    }
miss:
    hit->steps = steps;
    return false;
}