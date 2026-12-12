#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "include/arena.h"
#include "include/player.h"
#include "include/world.h"
#include "include/render.h"
#include "include/texture.h"

#define W 640
#define H 400
#define SCALE 4

extern void fill_row_asm(uint32_t *dst, uint32_t color, int count);

static double diff_ms(struct timespec start, struct timespec end) {
    return (end.tv_sec - start.tv_sec) * 1000.0 +
           (end.tv_nsec - start.tv_nsec) / 1e6;
}
/** @file main.c
 *  @brief Точка входа: окно SDL2, кадровый буфер и главный цикл. */
int main() {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *win = SDL_CreateWindow("voxel", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                   W * 4, H * 4, SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN_DESKTOP);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1,
                          SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                          SDL_TEXTUREACCESS_STREAMING, W, H) : NULL;
    if (!tex) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }

    SDL_RenderSetLogicalSize(ren, W, H);   /* кадр W x H растягивается с сохранением пропорций (чёрные полосы) */

    Arena arena;
    if (!arena_init(&arena, 16u << 20)) return 1;            // 16 МБ под всё
    uint32_t *fb = arena_alloc(&arena, W * H * sizeof(uint32_t), 64);

    World world;
    if (!world_init(&world, &arena, 64, 64, 32)) return 1;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            for (int z = 0; z < 3; z++) world_set(&world, x, y, z, 2);   /* земля */
            world_set(&world, x, y, 3, 1);                               /* трава */
        }
    for (int z = 4; z < 9; z++) world_set(&world, 36, 32, z, 3);         /* колонна */
    for (int x = 30; x < 41; x++) world_set(&world, x, 40, 4, 3);        /* низкая стена */

    Camera cam = {{32.0f, 32.0f, 6.0f}, 0.0f, -0.2f, 1.2f};
    SDL_SetRelativeMouseMode(SDL_TRUE);          /* захват мыши, курсор скрыт */
    SDL_GetRelativeMouseState(NULL, NULL);       /* сбросить накопленный сдвиг, чтобы камера не дёрнулась */
    SDL_StopTextInput();
    Player player;
    player_init(&player, (Vec3){32.0f, 32.0f, 4.5f});   /* ноги на 0.5 над травой */

    TextureSet textures;
    char *base_path = SDL_GetBasePath();                  /* папка с исполняемым файлом, со слэшем на конце */
    char assets_dir[512];
    snprintf(assets_dir, sizeof assets_dir, "%sassets", base_path ? base_path : "./");
    SDL_free(base_path);
    if (!textures_init(&textures, &arena, assets_dir)) return 1;

    float dt = 0.0f; uint64_t total_steps = 0;

    uint64_t freq = SDL_GetPerformanceFrequency(), last = SDL_GetPerformanceCounter();
    double acc = 0; int frames = 0, running = 1;

    double sum_full = 0.0, sum_render = 0.0;

    while (running) {
        struct timespec start, end, before, after;

        clock_gettime(CLOCK_MONOTONIC, &start);
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) running = 0;
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                if (e.key.keysym.scancode == SDL_SCANCODE_F) { player.fly = !player.fly; player.vel.z = 0.0f; }
                if (e.key.keysym.sym == SDLK_TAB)
                    SDL_SetRelativeMouseMode(SDL_GetRelativeMouseMode() ? SDL_FALSE : SDL_TRUE);
                if (e.key.keysym.scancode == SDL_SCANCODE_F11) {
                    Uint32 flags = SDL_GetWindowFlags(win);
                    SDL_SetWindowFullscreen(win, (flags & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                }
            }
        }

        player_update(&player, &cam, &world, dt);
        clock_gettime(CLOCK_MONOTONIC, &before);
        total_steps += render_frame(fb, W, H, &world, &cam, &textures);
        clock_gettime(CLOCK_MONOTONIC, &after);

        SDL_UpdateTexture(tex, NULL, fb, W * (int)sizeof(uint32_t));
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);

        uint64_t now = SDL_GetPerformanceCounter();
        dt = (float)((double)(now - last) / freq);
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

    arena_destroy(&arena);
    SDL_DestroyTexture(tex); SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win); SDL_Quit();
    return 0;
}
