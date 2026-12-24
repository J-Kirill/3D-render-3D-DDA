/** @file texture.c
*  @brief Загрузка текстур, выбор текстуры грани и получение цвета пикселя. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "include/texture.h"
#include "include/blocks.h"

/** Индексы текстур в наборе (порядок совпадает с массивом texture_files). */
enum {
    TEX_GRASS_TOP, TEX_GRASS_SIDE, TEX_DIRT, TEX_STONE, TEX_LOG_SIDE, TEX_LOG_TOP, TEX_PLANKS,
    TEX_LEAVES, TEX_SAND, TEX_COBBLE, TEX_BRICKS, TEX_BEDROCK, TEX_COUNT
};

static const char *const texture_files[TEX_COUNT] = {
    "grass_top.bmp", "grass_side.bmp", "dirt.bmp", "stone.bmp", "log_side.bmp", "log_top.bmp",
    "planks.bmp", "leaves.bmp", "sand.bmp", "cobblestone.bmp", "bricks.bmp", "bedrock.bmp"
};

/** @brief Задаёт текстуры граней блока: сверху, сбоку, снизу (номера из enum TEX_*). */
static void set_block_faces(TextureSet *set, int block, int top, int side, int bottom) {
    set->face_texture[block][FACE_TOP]    = (int16_t)top;
    set->face_texture[block][FACE_SIDE]   = (int16_t)side;
    set->face_texture[block][FACE_BOTTOM] = (int16_t)bottom;
}

/** @brief Читает 16-битное little-endian число по байтам без требований к выравниванию. */
static uint16_t read_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
/** @brief Читает 32-битное little-endian число по байтам без требований к выравниванию. */
static uint32_t read_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool texture_load_bmp(Texture *tex, Arena *arena, const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) { fprintf(stderr, "texture: не удалось открыть %s\n", path); return false; }

    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);
    if (file_size < 54 || file_size > (32L << 20)) {
        fprintf(stderr, "texture: %s: неподходящий размер файла\n", path);
        fclose(file);
        return false;
    }
    uint8_t *data = malloc((size_t)file_size);                 /* весь файл целиком, на время разбора */
    if (!data || fread(data, 1, (size_t)file_size, file) != (size_t)file_size) {
        fprintf(stderr, "texture: %s: ошибка чтения\n", path);
        free(data); fclose(file);
        return false;
    }
    fclose(file);

    /* Заголовок: 'BM', смещение пикселей (байт 10), размер заголовка (14), ширина (18),
       высота (22), бит на пиксель (28), тип сжатия (30). */
    bool ok = false;
    do {
        if (data[0] != 'B' || data[1] != 'M') { fprintf(stderr, "texture: %s: это не BMP\n", path); break; }
        uint32_t pixel_offset = read_u32(data + 10);
        uint32_t header_size  = read_u32(data + 14);
        int32_t  width        = (int32_t)read_u32(data + 18);
        int32_t  height       = (int32_t)read_u32(data + 22);
        uint16_t bits         = read_u16(data + 28);
        uint32_t compression  = read_u32(data + 30);
        bool top_down = height < 0;                            /* отрицательная высота: строки сверху вниз */
        if (top_down) height = -height;

        if (header_size < 40 || width <= 0 || height <= 0 || width > 4096 || height > 4096) {
            fprintf(stderr, "texture: %s: неподдерживаемый заголовок или размер\n", path); break;
        }
        if ((bits != 24 && bits != 32) || (compression != 0 && !(compression == 3 && bits == 32))) {
            fprintf(stderr, "texture: %s: нужен несжатый BMP, 24 или 32 бита\n", path); break;
        }
        size_t stride = ((size_t)width * bits + 31) / 32 * 4;  /* байт в строке файла (кратно 4) */
        if ((size_t)pixel_offset + stride * (size_t)height > (size_t)file_size) {
            fprintf(stderr, "texture: %s: файл обрезан\n", path); break;
        }
        uint32_t *pixels = arena_alloc(arena, (size_t)width * height * sizeof(uint32_t), 64);
        if (!pixels) { fprintf(stderr, "texture: %s: в арене нет места\n", path); break; }

        int bytes_per_pixel = bits / 8;
        for (int row = 0; row < height; row++) {
            int file_row = top_down ? row : (height - 1 - row);    /* обычный BMP хранит нижнюю строку первой */
            const uint8_t *p = data + pixel_offset + (size_t)file_row * stride;
            for (int x = 0; x < width; x++, p += bytes_per_pixel) {
                uint32_t blue = p[0], green = p[1], red = p[2];    /* порядок байт в BMP: B, G, R, [A] */
                pixels[(size_t)row * width + x] = 0xFF000000u | (red << 16) | (green << 8) | blue;
            }
        }
        tex->w = width;
        tex->h = height;
        tex->pixels = pixels;
        ok = true;
    } while (0);

    free(data);
    return ok;
}

bool textures_init(TextureSet *set, Arena *arena, const char *dir) {
    memset(set->face_texture, 0xFF, sizeof set->face_texture);     /* все -1: текстуры нет */
    set->count = 0;

    for (int i = 0; i < TEX_COUNT; i++) {
        char path[512];
        snprintf(path, sizeof path, "%s/%s", dir, texture_files[i]);
        if (!texture_load_bmp(&set->textures[i], arena, path)) return false;
        set->count++;
    }

    /* Таблица блоков: id из blocks.h -> текстуры граней (сверху, сбоку, снизу). */
    set_block_faces(set, BLOCK_GRASS,   TEX_GRASS_TOP, TEX_GRASS_SIDE, TEX_DIRT);
    set_block_faces(set, BLOCK_DIRT,    TEX_DIRT,      TEX_DIRT,       TEX_DIRT);
    set_block_faces(set, BLOCK_STONE,   TEX_STONE,     TEX_STONE,      TEX_STONE);
    set_block_faces(set, BLOCK_LOG,     TEX_LOG_TOP,   TEX_LOG_SIDE,   TEX_LOG_TOP);
    set_block_faces(set, BLOCK_PLANKS,  TEX_PLANKS,    TEX_PLANKS,     TEX_PLANKS);
    set_block_faces(set, BLOCK_LEAVES,  TEX_LEAVES,    TEX_LEAVES,     TEX_LEAVES);
    set_block_faces(set, BLOCK_SAND,    TEX_SAND,      TEX_SAND,       TEX_SAND);
    set_block_faces(set, BLOCK_COBBLE,  TEX_COBBLE,    TEX_COBBLE,     TEX_COBBLE);
    set_block_faces(set, BLOCK_BRICKS,  TEX_BRICKS,    TEX_BRICKS,     TEX_BRICKS);
    set_block_faces(set, BLOCK_BEDROCK, TEX_BEDROCK,   TEX_BEDROCK,    TEX_BEDROCK);
    return true;
}
