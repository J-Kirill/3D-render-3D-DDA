/** @file interact.c
*  @brief Определение блока под прицелом, установка и удаление блоков. */
#include "include/interact.h"

BlockTarget interact_pick(const World *w, const Camera *cam) {
    BlockTarget target;
    Vec3 forward = camera_forward(cam);                          /* направление взгляда, длина 1 */
    target.valid = raycast(w, cam->pos, forward, REACH_DISTANCE, &target.hit);
    return target;
}

bool interact_break(World *w, const BlockTarget *target) {
    if (!target->valid) return false;
    if (target->hit.z == 0) return false;                        /* нижний слой не трогаем: под ним пустота */
    world_set(w, target->hit.x, target->hit.y, target->hit.z, 0);
    return true;
}

bool interact_place(World *w, const BlockTarget *target, uint8_t block, const Player *player) {
    if (!target->valid || block == 0) return false;

    /* Луч вошёл в блок через грань на оси hit.axis, шагая в сторону hit.sign.
       Значит, пустая ячейка перед этой гранью лежит на один шаг назад. */
    int cell[3] = {target->hit.x, target->hit.y, target->hit.z};
    cell[target->hit.axis] -= target->hit.sign;

    if ((unsigned)cell[0] >= (unsigned)w->sx || (unsigned)cell[1] >= (unsigned)w->sy ||
        (unsigned)cell[2] >= (unsigned)w->sz) return false;      /* за границами мира */
    if (world_get(w, cell[0], cell[1], cell[2]) != 0) return false;
    if (player_overlaps_cell(player, cell[0], cell[1], cell[2])) return false;

    world_set(w, cell[0], cell[1], cell[2], block);
    return true;
}
