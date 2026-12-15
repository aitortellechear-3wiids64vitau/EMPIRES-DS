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
    TEX_ANIMAL_SHEEP,
    TEX_ANIMAL_COW,
    TEX_ANIMAL_DEER,
    TEX_TERRAIN_WATER,
    TEX_TERRAIN_GRASS,
    TEX_TERRAIN_SAND,
    TEX_TERRAIN_SNOW,
    TEX_TERRAIN_DIRT,
    TEX_SLOT_COUNT
} TexSlot;

typedef enum {
    ICON_WOOD = 0,
    ICON_FOOD,
    ICON_GOLD,
    ICON_STONE,
    ICON_POP,
    ICON_AGE,
    ICON_ATK,
    ICON_ARM,
    ICON_BELL,
    ICON_EMERGENCY,
    ICON_IDLE_VIL,
    ICON_TC,
    ICON_BUILD,
    ICON_ECO,
    ICON_ATK_MODE,
    ICON_SMART_MODE,
    ICON_SCREEN,
    ICON_ZOOM,
    ICON_SLOT_COUNT
} IconSlot;

typedef struct {
    uint8_t ready;
    int16_t width;
    int16_t height;
    int16_t halfTw;
    int16_t halfTh;
    u16 *pixels;
} IsoTileData;

void textures_init(void);
void textures_free(void);
int textures_loaded_count(void);
int icons_loaded_count(void);
uint8_t textures_fat_ok(void);
uint8_t textures_ensure_fat(void);
const SDTexture *textures_get(TexSlot slot);
const SDTexture *icons_get(IconSlot slot);
const IsoTileData *textures_get_iso_tile(TexSlot terrainSlot, int halfTw, int halfTh, uint8_t fogState);

#endif
