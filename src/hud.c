/** @file hud.c
*  @brief Отрисовка прицела и панели выбора блоков. */
#include "include/hud.h"
#include "include/render.h"   /* rgb() */

/** @brief Заливает прямоугольник; части за границами буфера отбрасываются. */
static void fill_rect(uint32_t *fb, int W, int H, int x0, int y0, int w, int h, uint32_t color) {
    for (int y = y0; y < y0 + h; y++) {
        if (y < 0 || y >= H) continue;
        for (int x = x0; x < x0 + w; x++) {
            if (x < 0 || x >= W) continue;
            fb[y * W + x] = color;
        }
    }
}

/** @brief Рисует текстуру в квадрат side x side пикселей (ближайший пиксель). */
static void draw_texture(uint32_t *fb, int W, int H, const Texture *tex, int x0, int y0, int side) {
    for (int y = 0; y < side; y++) {
        int py = y0 + y;
        if (py < 0 || py >= H) continue;
        for (int x = 0; x < side; x++) {
            int px = x0 + x;
            if (px < 0 || px >= W) continue;
            fb[py * W + px] = texture_sample(tex, ((float)x + 0.5f) / (float)side,
                                                  ((float)y + 0.5f) / (float)side);
        }
    }
}

void hud_draw(uint32_t *fb, int W, int H, const TextureSet *textures,
              const uint8_t *hotbar, int slot_count, int selected) {
    const uint32_t white = rgb(255, 255, 255), dark = rgb(20, 20, 20), grey = rgb(70, 70, 70);
    int unit = H / 400;                         /* масштаб интерфейса: 1 при высоте 400 */
    if (unit < 1) unit = 1;

    /* Прицел */
    int cx = W / 2, cy = H / 2;
    int arm = 4 * unit, gap = 2 * unit;         /* длина луча и зазор у центра */
    fill_rect(fb, W, H, cx - gap - arm, cy,            arm, unit * 2, grey);   /* лево */
    fill_rect(fb, W, H, cx + gap,       cy,            arm, unit * 2, grey);   /* право */
    fill_rect(fb, W, H, cx - unit, cy - gap + 2 - arm, unit * 2,arm,  grey);   /* верх */
    fill_rect(fb, W, H, cx - unit, cy + gap + 1,       unit * 2,arm,  grey);   /* низ */

    /* Панель блоков: ряд квадратов по центру внизу, иконка = боковая текстура блока. */
    int icon = 16 * unit;                       /* размер иконки */
    int border = 2 * unit;                      /* толщина рамки слота */
    int slot = icon + 2 * border;               /* полный размер слота */
    int gap_slots = unit * 2;                   /* промежуток между слотами */
    int total = slot_count * slot + (slot_count - 1) * gap_slots;
    int x0 = (W - total) / 2;
    int y0 = H - slot - 4 * unit;
    for (int i = 0; i < slot_count; i++) {
        int sx = x0 + i * (slot + gap_slots);
        fill_rect(fb, W, H, sx, y0, slot, slot, i == selected ? white : grey);       /* рамка */
        fill_rect(fb, W, H, sx + border, y0 + border, icon, icon, dark);             /* фон под иконкой */
        const Texture *tex = texture_for(textures, hotbar[i], FACE_SIDE);
        if (tex) draw_texture(fb, W, H, tex, sx + border, y0 + border, icon);
    }
}
