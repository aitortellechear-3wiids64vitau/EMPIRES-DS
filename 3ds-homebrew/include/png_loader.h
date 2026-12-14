#ifndef EMPIRES_PNG_LOADER_H
#define EMPIRES_PNG_LOADER_H

#include "platform.h"
#include <stdint.h>

#define TEX_MAX_DIM 64

typedef struct {
    uint8_t loaded;
    uint16_t width;
    uint16_t height;
    uint16_t bottomTrim;
    u16 *pixels;     // RGB565 pixels
    uint8_t *alpha;  // 1 = opaque, 0 = transparent (avoids RGB565 0x0000 black ambiguity!)
} SDTexture;

typedef enum {
    TEX_BLD_TC = 0,
    TEX_BLD_HOUSE,
    TEX_BLD_BARRACKS,
    TEX_BLD_RANGE,
    TEX_BLD_STABLE,
    TEX_BLD_BLACKSMITH,
    TEX_BLD_SIEGE,
    TEX_BLD_DOCK,
    TEX_BLD_CASTLE,
    TEX_BLD_TOWER,
    TEX_BLD_WALL,
    TEX_BLD_MILL,
    TEX_BLD_FARM,
    TEX_BLD_LUMBER_CAMP,
    TEX_BLD_MINING_CAMP,
    TEX_BLD_CONSTRUCTION,
    TEX_UNIT_VILLAGER,
    TEX_UNIT_MILITIA,
    TEX_UNIT_SPEARMAN,
    TEX_UNIT_ARCHER,
    TEX_UNIT_SKIRMISHER,
    TEX_UNIT_SCOUT,
    TEX_UNIT_KNIGHT,
    TEX_UNIT_UNIQUE,
    TEX_UNIT_RAM,
    TEX_UNIT_MANGONEL,
    TEX_UNIT_FISHING,
    TEX_UNIT_GALLEY,
    TEX_ENV_TREE,
    TEX_ENV_ROCK,
    TEX_ENV_GOLD,
    TEX_ENV_STONE,
    TEX_ENV_BERRY,
    TEX_SLOT_COUNT
} TexSlot;

void textures_init(void);
void textures_free(void);
int textures_loaded_count(void);
uint8_t textures_fat_ok(void);
uint8_t textures_ensure_fat(void);
const SDTexture *textures_get(TexSlot slot);

#endif
