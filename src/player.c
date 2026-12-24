/** @file player.c
*  @brief Перемещение игрока, физика, столкновения и управление камерой. */
#include <math.h>
#include <SDL2/SDL.h>
#include "include/player.h"

#define PLAYER_RADIUS  0.3f    /* половина ширины тела по X и Y, блоков */
#define PLAYER_HEIGHT  1.8f    /* высота тела */
#define EYE_HEIGHT     1.62f   /* высота глаз над ногами */
#define WALK_SPEED     5.5f    /* блоков в секунду */
#define SPRINT_SPEED   9.5f    /* с зажатым Ctrl */
#define FLY_SPEED      60.0f
#define GRAVITY        25.0f   /* ускорение вниз, блоков/с^2 */
#define JUMP_SPEED     7.5f    /* начальная скорость прыжка */
#define MAX_FALL_SPEED 40.0f
#define MAX_DT         0.05f   /* больше этого кадр не считаем (защита от "телепорта" через стены) */
#define SKIN           0.001f  /* маленький зазор, чтобы касание грани не считалось пересечением */
#define MOUSE_SENS     0.0025f /* радиан на один пиксель сдвига мыши */
#define PITCH_LIMIT    1.5707f /* предел наклона камеры вверх/вниз, радианы (Pi/2)*/

/**
 * @brief true, если ячейка твёрдая. Боковые границы, пол и потолок мира считаются твёрдыми.
 */
static bool is_solid(const World *world, int cell_x, int cell_y, int cell_z) {
    if (cell_x < 0 || cell_y < 0 || cell_z < 0) return true;
    if (cell_x >= world->sx || cell_y >= world->sy || cell_z >= world->sz) return true;
    return world_get(world, cell_x, cell_y, cell_z) != 0;
}

/**
 * @brief true, если коробка тела с ногами в точке feet пересекается с твёрдым блоком.
 *        Перебираются все ячейки, которых коробка касается.
 */
static bool body_collides(const World *world, Vec3 feet) {
    int min_x = (int)floorf(feet.x - PLAYER_RADIUS);
    int max_x = (int)floorf(feet.x + PLAYER_RADIUS - SKIN);
    int min_y = (int)floorf(feet.y - PLAYER_RADIUS);
    int max_y = (int)floorf(feet.y + PLAYER_RADIUS - SKIN);
    int min_z = (int)floorf(feet.z);
    int max_z = (int)floorf(feet.z + PLAYER_HEIGHT - SKIN);
    for (int cell_z = min_z; cell_z <= max_z; cell_z++)
        for (int cell_y = min_y; cell_y <= max_y; cell_y++)
            for (int cell_x = min_x; cell_x <= max_x; cell_x++)
                if (is_solid(world, cell_x, cell_y, cell_z)) return true;
    return false;
}

bool player_overlaps_cell(const Player *player, int cx, int cy, int cz) {
    return player->pos.x + PLAYER_RADIUS > (float)cx && player->pos.x - PLAYER_RADIUS < (float)(cx + 1) &&
           player->pos.y + PLAYER_RADIUS > (float)cy && player->pos.y - PLAYER_RADIUS < (float)(cy + 1) &&
           player->pos.z + PLAYER_HEIGHT > (float)cz && player->pos.z < (float)(cz + 1);
}

void player_init(Player *player, Vec3 feet) {
    player->pos = feet;
    player->vel = (Vec3){0.0f, 0.0f, 0.0f};
    player->on_ground = false;
    player->fly = false;
}

void player_update(Player *player, Camera *cam, const World *world, float dt) {
    if (dt > MAX_DT) dt = MAX_DT;

    /* 1. Поворот камеры мышью (только пока мышь захвачена). */
    if (SDL_GetRelativeMouseMode()) {
        int mouse_dx, mouse_dy;                       /* сдвиг мыши с прошлого вызова, пиксели */
        SDL_GetRelativeMouseState(&mouse_dx, &mouse_dy);
        cam->yaw   -= mouse_dx * MOUSE_SENS;          /* вправо = по часовой = yaw уменьшается */
        cam->pitch -= mouse_dy * MOUSE_SENS;          /* вниз (dy > 0) = взгляд вниз */
        if (cam->pitch >  PITCH_LIMIT) cam->pitch =  PITCH_LIMIT;
        if (cam->pitch < -PITCH_LIMIT) cam->pitch = -PITCH_LIMIT;
    }

    /* 2. Желаемое горизонтальное движение*/
    const Uint8 *keys = SDL_GetKeyboardState(NULL);   /* keys[код] != 0: клавиша зажата */
    float forward_x = cosf(cam->yaw), forward_y = sinf(cam->yaw);    /* "вперёд" по земле */
    float right_x   = sinf(cam->yaw), right_y   = -cosf(cam->yaw);   /* "вправо" по земле */
    float wish_x = 0.0f, wish_y = 0.0f;
    if (keys[SDL_SCANCODE_W]) { wish_x += forward_x; wish_y += forward_y; }
    if (keys[SDL_SCANCODE_S]) { wish_x -= forward_x; wish_y -= forward_y; }
    if (keys[SDL_SCANCODE_D]) { wish_x += right_x;   wish_y += right_y;   }
    if (keys[SDL_SCANCODE_A]) { wish_x -= right_x;   wish_y -= right_y;   }
    float wish_len = sqrtf(wish_x * wish_x + wish_y * wish_y);
    if (wish_len > 0.0f) { wish_x /= wish_len; wish_y /= wish_len; }  /* длина 1 при диагонали */

    float speed = player->fly ? FLY_SPEED
                : keys[SDL_SCANCODE_LCTRL] ? SPRINT_SPEED : WALK_SPEED;
    player->vel.x = wish_x * speed;
    player->vel.y = wish_y * speed;

    /* 3. Вертикальная скорость. */
    if (player->fly) {
        float vertical = 0.0f;
        if (keys[SDL_SCANCODE_SPACE])  vertical += 1.0f;
        if (keys[SDL_SCANCODE_LSHIFT]) vertical -= 1.0f;
        player->vel.z = vertical * speed;
    } else {
        player->vel.z -= GRAVITY * dt;
        if (player->vel.z < -MAX_FALL_SPEED) player->vel.z = -MAX_FALL_SPEED;
        if (player->on_ground && keys[SDL_SCANCODE_SPACE]) player->vel.z = JUMP_SPEED;
    }

    /* 4. Перемещение по каждой оси отдельно, при столкновении откатываем
          только эту ось, поэтому вдоль стены можно скользить. */
    Vec3 p = player->pos;
    float move_x = player->vel.x * dt;
    float move_y = player->vel.y * dt;
    float move_z = player->vel.z * dt;
    player->on_ground = false;

    p.x += move_x;
    if (body_collides(world, p)) { p.x -= move_x; player->vel.x = 0.0f; }
    p.y += move_y;
    if (body_collides(world, p)) { p.y -= move_y; player->vel.y = 0.0f; }
    p.z += move_z;
    if (body_collides(world, p)) {
        p.z -= move_z;
        if (player->vel.z < 0.0f) player->on_ground = true;   /* упёрлись вниз = стоим на земле */
        player->vel.z = 0.0f;                                 /* упёрлись вверх = ударились головой */
    }
    player->pos = p;

    cam->pos = (Vec3){p.x, p.y, p.z + EYE_HEIGHT};            /* камера в глазах */
}
