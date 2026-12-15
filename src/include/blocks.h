#ifndef INC_3D_RENDER_3D_DDA_BLOCKS_H
#define INC_3D_RENDER_3D_DDA_BLOCKS_H

/** Типы блоков (значения в массиве мира). 0 = воздух. */
enum {
    BLOCK_AIR = 0,
    BLOCK_GRASS,     /**< трава: сверху трава, сбоку земля с травой, снизу земля */
    BLOCK_DIRT,      /**< земля */
    BLOCK_STONE,     /**< камень */
    BLOCK_LOG,       /**< ствол: сверху и снизу срез, по бокам кора */
    BLOCK_PLANKS,    /**< доски */
    BLOCK_LEAVES,    /**< листва (непрозрачная) */
    BLOCK_SAND,      /**< песок */
    BLOCK_COBBLE,    /**< булыжник */
    BLOCK_BRICKS,    /**< кирпич */
    BLOCK_BEDROCK,   /**< коренная порода: нижний слой мира */
    BLOCK_COUNT      /**< число типов (не блок) */
};

#endif //INC_3D_RENDER_3D_DDA_BLOCKS_H
