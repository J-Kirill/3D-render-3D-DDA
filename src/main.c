/** @file main.c
 *  @brief Инициализация приложения, главный цикл, обработка событий SDL2 и вывод кадров. */
#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "include/arena.h"
#include "include/player.h"
#include "include/world.h"
#include "include/worldgen.h"
#include "include/render.h"
#include "include/texture.h"
#include "include/interact.h"
#include "include/hud.h"
#include "include/blocks.h"

#define W 1280                 /* размеры кадрового буфера, пикселей */
#define H 800
#define WORLD_SIZE_XY 1024     /* размеры мира в блоках: кратны 16 */
#define WORLD_SIZE_Z  192
#define WORLD_SEED    12345u  /* зерно генератора рельефа */
#define HOTBAR_SIZE   9
#define RENDER_WORKERS 8

/** @brief Возвращает прошедшее между start и end время в миллисекундах. */
static double diff_ms(struct timespec start, struct timespec end) {
    return (end.tv_sec - start.tv_sec) * 1000.0 +
           (end.tv_nsec - start.tv_nsec) / 1e6;
}

/**
 * @brief Инициализирует SDL2, память, мир, игрока и пул потоков.
 * @details В главном цикле обрабатывает ввод, обновляет игрока и мир,
 *          формирует кадр и выводит его через SDL2.
 *          После выхода из цикла освобождает ресурсы.
 * @return 0 при нормальном завершении, 1 при ошибке инициализации
 */
int main(void) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *win = SDL_CreateWindow("voxel", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       W * 2, H * 2, SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN_DESKTOP);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1,
                          SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                          SDL_TEXTUREACCESS_STREAMING, W, H) : NULL;
    if (!tex) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_RenderSetLogicalSize(ren, W, H);                     /* кадр растягивается на экран с сохранением пропорций */

    Arena arena;
    if (!arena_init(&arena, 256u << 20)) return 1;            /* 64 МБ: мир 1024x1024x192 занимает около 216 МБ, остальное запас */
    uint32_t *fb = arena_alloc(&arena, W * H * sizeof(uint32_t), 64);
    if (!fb) return 1;

    World world;
    if (!world_init(&world, &arena, WORLD_SIZE_XY, WORLD_SIZE_XY, WORLD_SIZE_Z)) return 1;
    worldgen_terrain(&world, WORLD_SEED);

    TextureSet textures;
    char *base_path = SDL_GetBasePath();                     /* папка с исполняемым файлом, со слэшем на конце */
    char assets_dir[512];
    snprintf(assets_dir, sizeof assets_dir, "%sassets", base_path ? base_path : "./");
    SDL_free(base_path);
    if (!textures_init(&textures, &arena, assets_dir)) return 1;

    /* Игрок появляется в центре мира, на поверхности. */
    int spawn_x = world.sx / 2, spawn_y = world.sy / 2;
    float spawn_z = (float)worldgen_surface_z(&world, spawn_x, spawn_y);
    Player player;
    player_init(&player, (Vec3){spawn_x + 0.5f, spawn_y + 0.5f, spawn_z});
    Camera cam = {{spawn_x + 0.5f, spawn_y + 0.5f, spawn_z + 1.62f}, 0.0f, 0.0f, 1.2f};

    static const uint8_t hotbar[HOTBAR_SIZE] = {             /* блоки панели, клавиши 1..9 */
        BLOCK_PLANKS, BLOCK_LOG, BLOCK_LEAVES, BLOCK_COBBLE, BLOCK_BRICKS,
        BLOCK_STONE, BLOCK_DIRT, BLOCK_GRASS, BLOCK_SAND
    };
    int selected_slot = 0;

    SDL_SetRelativeMouseMode(SDL_TRUE);                      /* захват мыши, курсор скрыт */
    SDL_GetRelativeMouseState(NULL, NULL);                   /* сбросить накопленный сдвиг */

    if (!render_init(RENDER_WORKERS)) {
        fprintf(stderr, "render_init failed\n");
        arena_destroy(&arena);
        SDL_DestroyTexture(tex); SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win); SDL_Quit();
        return 1;
    }

    double sum_full = 0.0, sum_render = 0.0;
    float dt = 0.0f;
    uint64_t freq = SDL_GetPerformanceFrequency(), last = SDL_GetPerformanceCounter();
    double acc = 0.0;
    uint64_t total_steps = 0;
    int frames = 0, running = 1;

    while (running) {
        struct timespec start, end, before, after;
        bool want_break = false, want_place = false;         /* клики за этот кадр */
        clock_gettime(CLOCK_MONOTONIC, &start);

        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                int key = e.key.keysym.scancode;             /* код по положению клавиши, не зависит от раскладки */
                if (key == SDL_SCANCODE_ESCAPE) running = 0;
                if (key == SDL_SCANCODE_F) { player.fly = !player.fly; player.vel.z = 0.0f; }
                if (key == SDL_SCANCODE_TAB)
                    SDL_SetRelativeMouseMode(SDL_GetRelativeMouseMode() ? SDL_FALSE : SDL_TRUE);
                if (key >= SDL_SCANCODE_1 && key < SDL_SCANCODE_1 + HOTBAR_SIZE)
                    selected_slot = key - SDL_SCANCODE_1;    /* клавиши 1, 2, 3 выбирают слот */
                if (key == SDL_SCANCODE_F11) {
                    Uint32 flags = SDL_GetWindowFlags(win);
                    SDL_SetWindowFullscreen(win, (flags & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                }
            }
            if (e.type == SDL_MOUSEBUTTONDOWN) {
                if (!SDL_GetRelativeMouseMode()) SDL_SetRelativeMouseMode(SDL_TRUE);   /* первый клик возвращает захват */
                else if (e.button.button == SDL_BUTTON_LEFT)  want_break = true;
                else if (e.button.button == SDL_BUTTON_RIGHT) want_place = true;
            }
            if (e.type == SDL_MOUSEWHEEL)                    /* колесо листает слоты */
                selected_slot = ((selected_slot - (int)e.wheel.y) % HOTBAR_SIZE + HOTBAR_SIZE) % HOTBAR_SIZE;
        }

        player_update(&player, &cam, &world, dt);

        BlockTarget target = interact_pick(&world, &cam);    /* блок под прицелом */
        if (want_break && interact_break(&world, &target)) target = interact_pick(&world, &cam);
        if (want_place && interact_place(&world, &target, hotbar[selected_slot], &player))
            target = interact_pick(&world, &cam);

        clock_gettime(CLOCK_MONOTONIC, &before);
        total_steps += render_frame(fb, W, H, &world, &cam, &textures, &target);
        hud_draw(fb, W, H, &textures, hotbar, HOTBAR_SIZE, selected_slot);
        clock_gettime(CLOCK_MONOTONIC, &after);

        SDL_UpdateTexture(tex, NULL, fb, W * (int)sizeof(uint32_t));
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);

        uint64_t now = SDL_GetPerformanceCounter();
        dt = (float)((double)(now - last) / (double)freq);
        acc += dt; last = now; frames++;
        clock_gettime(CLOCK_MONOTONIC, &end);
        sum_full += diff_ms(start, end);
        sum_render += diff_ms(before, after);
        if (acc >= 1.0) {
            printf("%d FPS, %.1f шагов DDA на луч; full: %.3f render: %.3f\n", frames,
                   (double)total_steps / ((double)frames * W * H), sum_full / frames, sum_render / frames);
            frames = 0; acc = 0; total_steps = 0;
            sum_full = 0.0; sum_render = 0.0;
        }
    }

    render_destroy();
    arena_destroy(&arena);
    SDL_DestroyTexture(tex); SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win); SDL_Quit();
    return 0;
}
