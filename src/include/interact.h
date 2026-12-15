#ifndef INC_3D_RENDER_3D_DDA_INTERACT_H
#define INC_3D_RENDER_3D_DDA_INTERACT_H

#include <stdbool.h>
#include <stdint.h>
#include "world.h"
#include "render.h"
#include "player.h"

/** Дальность, на которой можно ломать и ставить блоки, в блоках. */
#define REACH_DISTANCE 6.0f

/**
 * @brief Ищет блок под прицелом: луч из глаз камеры строго по центру экрана.
 * @param w   мир
 * @param cam камера (положение глаз и направление взгляда)
 * @return цель; valid = false, если в пределах REACH_DISTANCE блока нет
 */
BlockTarget interact_pick(const World *w, const Camera *cam);

/**
 * @brief Ломает блок под прицелом. Нижний слой мира (z = 0) не ломается.
 * @return true, если блок удалён
 */
bool interact_break(World *w, const BlockTarget *target);

/**
 * @brief Ставит блок на ту грань целевого блока, в которую смотрит игрок.
 * @param block   тип ставимого блока (не 0)
 * @param player  игрок: поставить блок внутрь его тела нельзя
 * @return true, если блок поставлен
 */
bool interact_place(World *w, const BlockTarget *target, uint8_t block, const Player *player);

#endif //INC_3D_RENDER_3D_DDA_INTERACT_H
