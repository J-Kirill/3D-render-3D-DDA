#ifndef INC_3D_RENDER_3D_DDA_TEXTURE_H
#define INC_3D_RENDER_3D_DDA_TEXTURE_H

#include <stdbool.h>
#include <stdint.h>
#include "arena.h"

/** Текстура: массив пикселей ARGB8888, строки идут сверху вниз. */
typedef struct {
    int w, h;            /**< размеры в пикселях (не обязательно степени двойки) */
    uint32_t *pixels;    /**< w*h пикселей 0xAARRGGBB; память берётся из арены */
} Texture;

/** Какой стороной блок виден: у блока могут быть разные текстуры сверху, сбоку и снизу. */
typedef enum { FACE_TOP = 0, FACE_SIDE = 1, FACE_BOTTOM = 2 } Face;

#define TEXTURE_MAX 16

/** Набор загруженных текстур и таблица "тип блока + грань -> текстура". */
typedef struct {
    Texture textures[TEXTURE_MAX];   /**< загруженные текстуры */
    int count;                       /**< сколько загружено */
    int16_t face_texture[256][3];    /**< [id блока][грань] = индекс в textures или -1 (текстуры нет) */
} TextureSet;

/**
 * @brief Загружает BMP (несжатый, 24 или 32 бита на пиксель) в арену.
 * @param tex   [out] результат
 * @param arena арена, из которой берётся память под пиксели
 * @param path  путь к файлу
 * @return true при успехе; при ошибке в stderr пишется причина
 */
bool texture_load_bmp(Texture *tex, Arena *arena, const char *path);

/**
 * @brief Загружает все текстуры игры из папки и заполняет таблицу блоков.
 * @param set   [out] набор текстур
 * @param arena арена для пикселей
 * @param dir   папка с файлами .bmp (без завершающего слэша)
 * @return true, если загрузились все текстуры
 */
bool textures_init(TextureSet *set, Arena *arena, const char *dir);

/** @brief Текстура для грани блока или NULL, если для неё текстуры нет. */
static inline const Texture *texture_for(const TextureSet *set, uint8_t block, Face face) {
    int index = set->face_texture[block][face];
    return index < 0 ? NULL : &set->textures[index];
}

/**
 * @brief Цвет текстуры в точке (u, v), ближайший пиксель, без сглаживания.
 * @param u горизонталь, 0 = левый край, 1 = правый (значения вне 0..1 зажимаются)
 * @param v вертикаль, 0 = верхний край, 1 = нижний
 */
static inline uint32_t texture_sample(const Texture *tex, float u, float v) {
    int x = (int)(u * (float)tex->w);          /* столбец пикселя */
    int y = (int)(v * (float)tex->h);          /* строка пикселя */
    if (x < 0) x = 0; else if (x >= tex->w) x = tex->w - 1;
    if (y < 0) y = 0; else if (y >= tex->h) y = tex->h - 1;
    return tex->pixels[y * tex->w + x];
}

#endif //INC_3D_RENDER_3D_DDA_TEXTURE_H
