#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include "raycast.h"
#include "world.h"


bool raycast(const World *w, Vec3 o, Vec3 d, float max_t, Hit *hit) {
    const float pos[3]  = {o.x, o.y, o.z};
    const float dir[3]  = {d.x, d.y, d.z};
    const uint16_t   size[3] = {w->sx, w->sy, w->sz};
    int16_t   cell[3], step[3];
    float t_delta[3], t_max[3];

    /* Подготовка: для каждой оси найти стартовую ячейку, направление шага,
       t_delta и t_max (когда луч впервые пересечёт границу ячейки). */
    for (int i = 0; i < 3; i++) {
        cell[i] = (int16_t)floorf(pos[i]);              /* ячейка, где лежит источник */
        if (dir[i] > 0.0f) {
            step[i]    = 1;
            t_delta[i] = 1.0f / dir[i];
            t_max[i]   = (cell[i] + 1 - pos[i]) * t_delta[i];  /* до правой границы */
        } else if (dir[i] < 0.0f) {
            step[i]    = -1;
            t_delta[i] = -1.0f / dir[i];
            t_max[i]   = (pos[i] - cell[i]) * t_delta[i];      /* до левой границы */
        } else {                                    /* луч параллелен оси: граница не пересекается */
            step[i]    = 0;
            t_delta[i] = INFINITY;
            t_max[i]   = INFINITY;
        }
    }

    hit->steps = 0;
    for (;;) {
        uint8_t a = 0;                                  /* ось с ближайшей границей */
        if (t_max[1] < t_max[a]) a = 1;
        if (t_max[2] < t_max[a]) a = 2;

        float t = t_max[a];                         /* расстояние до этой границы */
        if (t > max_t) return false;                /* дальше предела видимости */

        cell[a]  += step[a];                        /* шаг в соседнюю ячейку */
        t_max[a] += t_delta[a];                     /* следующая граница по этой оси */
        hit->steps++;

        if ((unsigned)cell[a] >= (unsigned)size[a]) return false;   /* вышли из мира */

        uint8_t b = world_get(w, cell[0], cell[1], cell[2]);
        if (b != 0) {
            hit->block = b;
            hit->axis  = a;
            hit->sign  = step[a];
            hit->t     = t;
            hit->x = cell[0]; hit->y = cell[1]; hit->z = cell[2];
            return true;
        }
    }
}