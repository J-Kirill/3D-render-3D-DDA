#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "arena.h"
#include "world.h"
#include "render.h"

#define W 320
#define H 200
#define SCALE 8

extern void fill_row_asm(uint32_t *dst, uint32_t color, int count);
/** @file main.c
 *  @brief Точка входа: окно SDL2, кадровый буфер и главный цикл. */

int main() {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *win = SDL_CreateWindow("voxel", SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, W * SCALE, H * SCALE,
                                       SDL_WINDOW_SHOWN);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1,
                          SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                          SDL_TEXTUREACCESS_STREAMING, W, H) : NULL;
    if (!tex) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }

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
    float dt = 0.0f; uint64_t total_steps = 0;

    uint64_t freq = SDL_GetPerformanceFrequency(), last = SDL_GetPerformanceCounter();
    double acc = 0; int frames = 0, running = 1;

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) running = 0;
        }

        cam.yaw += 0.5f * dt;                                  /* камера медленно вращается */
        total_steps += render_frame(fb, W, H, &world, &cam);

        SDL_UpdateTexture(tex, NULL, fb, W * (int)sizeof(uint32_t));
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);

        uint64_t now = SDL_GetPerformanceCounter();
        dt = (float)((double)(now - last) / freq);
        acc += dt; last = now; frames++;
        if (acc >= 1.0) {
            printf("%d FPS, %.1f шагов DDA на луч\n", frames,
                   (double)total_steps / ((double)frames * W * H));
            frames = 0; acc = 0; total_steps = 0;
        }
    }

    arena_destroy(&arena);
    SDL_DestroyTexture(tex); SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win); SDL_Quit();
    return 0;
}
