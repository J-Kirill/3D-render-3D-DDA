cmake_minimum_required(VERSION 3.16)
project(3D_render_3D_DDA C ASM_NASM)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(USE_ASM_RAYCAST "Использовать NASM для рендеринга" ON)

find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)

add_executable(3D_render_3D_DDA
        src/main.c
        src/arena.c
        src/include/arena.h
        src/world.c
        src/include/world.h
        src/raycast.c
        src/include/raycast.h
        src/render.c
        src/include/render.h
        src/include/player.h
        src/player.c
        src/include/texture.h
        src/texture.c
        src/include/worldgen.h
        src/worldgen.c
        src/include/interact.h
        src/interact.c
        src/include/hud.h
        src/hud.c
        src/include/blocks.h)
target_compile_options(3D_render_3D_DDA PRIVATE
        $<$<COMPILE_LANGUAGE:C>:-Wall;-Wextra;-ffp-contract=off>)

if(USE_ASM_RAYCAST)
    target_sources(3D_render_3D_DDA PRIVATE src/asm/raycast.asm)
    target_compile_definitions(3D_render_3D_DDA PRIVATE
            $<$<COMPILE_LANGUAGE:C>:USE_ASM_RAYCAST=1>)
endif()
target_link_libraries(3D_render_3D_DDA PRIVATE PkgConfig::SDL2 Threads::Threads m)

add_custom_command(TARGET 3D_render_3D_DDA POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:3D_render_3D_DDA>/assets)

find_package(Doxygen)

if(DOXYGEN_FOUND)
    set(DOXYGEN_PROJECT_NAME "3D-render-3D-DDA")
    set(DOXYGEN_OUTPUT_LANGUAGE Russian)

    set(DOXYGEN_OPTIMIZE_OUTPUT_FOR_C YES)
    set(DOXYGEN_EXTRACT_ALL YES)
    set(DOXYGEN_EXTRACT_STATIC YES)

    set(DOXYGEN_GENERATE_HTML YES)
    set(DOXYGEN_GENERATE_LATEX NO)

    set(DOXYGEN_SOURCE_BROWSER YES)
    set(DOXYGEN_CALL_GRAPH YES)
    set(DOXYGEN_CALLER_GRAPH YES)

    set(DOXYGEN_USE_MDFILE_AS_MAINPAGE README.md)

    set(DOXYGEN_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/docs")
    set(DOXYGEN_HTML_OUTPUT ".")

    doxygen_add_docs(
            docs
            src
            bench/raycast_bench.c
            README.md
            docs/documentation.md
            COMMENT "Генерация документации"
    )
endif()

add_executable(raycast_bench
        bench/raycast_bench.c
        src/arena.c
        src/world.c
        src/worldgen.c
        src/raycast.c
        src/asm/raycast.asm)
target_include_directories(raycast_bench PRIVATE src/include)
target_compile_options(raycast_bench PRIVATE
        $<$<COMPILE_LANGUAGE:C>:-O3;-Wall;-Wextra;-ffp-contract=off>)
target_link_libraries(raycast_bench PRIVATE m)
