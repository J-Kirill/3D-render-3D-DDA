#ifndef INC_3D_RENDER_3D_DDA_HUD_H
#define INC_3D_RENDER_3D_DDA_HUD_H

#include <stdint.h>
#include "texture.h"

/**
 * @brief Рисует интерфейс поверх кадра: прицел в центре и панель блоков внизу.
 * @param fb         кадровый буфер W*H пикселей ARGB8888
 * @param W, H       размеры буфера
 * @param textures   набор текстур (иконки блоков берутся из боковых граней)
 * @param hotbar     id блоков в панели по порядку
 * @param slot_count сколько блоков в панели
 * @param selected   номер выбранного слота (0..slot_count-1)
 */
void hud_draw(uint32_t *fb, int W, int H, const TextureSet *textures,
              const uint8_t *hotbar, int slot_count, int selected);

#endif //INC_3D_RENDER_3D_DDA_HUD_H
