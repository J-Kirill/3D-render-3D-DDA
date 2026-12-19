#ifndef PLAYER_H
#define PLAYER_H

#include <stdbool.h>
#include "world.h"
#include "render.h"   /* Camera, Vec3 */

/** Игрок: тело в виде коробки. Положение pos - центр основания (ноги). */
typedef struct {
    Vec3 pos;        /**< положение ног (X, Y - центр тела, Z - низ тела) */
    Vec3 vel;        /**< скорость, блоков в секунду */
    bool on_ground;  /**< стоит на блоке (разрешает прыжок) */
    bool fly;        /**< true: режим полёта, гравитации нет */
} Player;

/**
 * @brief Проверяет пересечение ограничивающей коробки тела игрока с блоком.
 * @param player игрок
 * @param cx,cy,cz координаты единичной ячейки мира
 * @return true при пересечении объёмов; простое касание границ не считается пересечением
 */
bool player_overlaps_cell(const Player *player, int cx, int cy, int cz);

/** @brief Ставит игрока в точку feet, на земле не стоит, режим ходьбы. */
void player_init(Player *player, Vec3 feet);

/**
 * @brief Обновляет игрока и камеру: мышь, клавиши, гравитация, столкновения.
 * @param player игрок
 * @param cam    камера (меняются углы и положение глаз)
 * @param world  мир (для столкновений)
 * @param dt     время кадра в секундах
 */
void player_update(Player *player, Camera *cam, const World *world, float dt);

#endif
