#include "game.h"
#include "png_loader.h"
#include "music.h"
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

const CivDef CIV_DEFS[CIV_COUNT] = {
    {"BORGONA",    "COUSTILLIER", "ECON. RAPIDA",   10,  0,  0,  0,  0},
    {"FRANCOS",    "LANZAHACHAS", "CAB. +20% HP",    0, 20,  0,  0,  0},
    {"EGIPCIOS",   "CARRO GUER.", "OBRA +25% VEL",   0,  0,  0, 25,  0},
    {"MAYAS",      "ARQ. PLUMAS", "ARQ. BARATOS",   15,  0, 20,  0,  0},
    {"TURCOS",     "JENIZARO",    "ORO +20% VEL",   20,  0,  0,  0,  0},
    {"JAPONESES",  "SAMURAI",     "INF. VELOZ",     10,  0,  0,  0,  0},
    {"GERMANICOS", "CAB. TEUTON", "ARMADURA EXTRA", 10,  0,  0,  0,  0},
    {"PORTUGUES.", "CARABELA",    "-15% ORO UNID.",  0,  0,  0,  0, 15},
    {"ITALIANOS",  "BALLESTERO",  "EDAD BARATA",     0,  0, 15,  0,  0},
    {"RUSOS",      "BOYARDO",     "MADERA/CAZA +",  15,  0,  0,  0,  0}
};

const UnitStats UNIT_STATS[UNIT_TYPE_COUNT] = {
    {"ALDEANO",     30,  3, FP_ONE,      12,  50,  0,  0, 160, 0},
    {"MILICIA",     55,  7, FP_ONE,      13,  60,  0, 20, 190, 0},
    {"LANCERO",     50,  6, FP_ONE,      14,  35, 25,  0, 180, 0},
    {"ARQUERO",     36,  6, 5 * FP_ONE,  13,   0, 25, 45, 200, 0},
    {"GUERRILLERO", 38,  5, 4 * FP_ONE,  13,  25, 35,  0, 190, 0},
    {"EXPLORADOR",  55,  4, FP_ONE,      14,  80,  0,  0, 200, 0},
    {"CABALLERO",  110, 12, FP_ONE,      12,  60,  0, 75, 250, 0},
    {"UNICA",      135, 16, 2 * FP_ONE,  12,  70,  0, 65, 270, 0},
    {"ARIETE",     190, 28, FP_ONE,       9,   0,160, 75, 320, 0},
    {"MANGONEL",    65, 24, 6 * FP_ONE,   9,   0,160,135, 340, 0},
    {"PESQUERO",    75,  0, FP_ONE,      15,   0, 75,  0, 220, 1},
    {"GALERA",     130, 11, 5 * FP_ONE,  17,   0, 90, 30, 260, 1}
};

const BuildingStats BLD_STATS[BLD_TYPE_COUNT] = {
    {"CENTRO URB", 900, 2, 275, 100, 5, 6, 6 * FP_ONE, 0},
    {"CASA",       280, 1,  25,   0, 5, 0, 0,          0},
    {"CUARTEL",    500, 2, 175,   0, 0, 0, 0,          0},
    {"GALERIA",    480, 2, 175,   0, 0, 0, 0,          0},
    {"ESTABLO",    520, 2, 175,   0, 0, 0, 0,          0},
    {"HERRERIA",   460, 2, 150,   0, 0, 0, 0,          0},
    {"TALLER",     520, 2, 200,   0, 0, 0, 0,          0},
    {"MUELLE",     550, 2, 150,   0, 0, 0, 0,          1},
    {"CASTILLO",  1400, 2,   0, 450,10,12, 7 * FP_ONE, 0},
    {"TORRE",      420, 1,  35,  90, 0, 8, 6 * FP_ONE, 0},
    {"MURO",       320, 1,   0,   5, 0, 0, 0,          0},
    {"MOLINO",     360, 1, 100,   0, 0, 0, 0,          0},
    {"GRANJA",     260, 1,  25,   0, 0, 0, 0,          0},
    {"MADERERO",   340, 1, 100,   0, 0, 0, 0,          0},
    {"MINERO",     340, 1, 100,   0, 0, 0, 0,          0}
};

static uint32_t rngState = 0x13579BDFu;
static uint32_t nextRand(void) {
    rngState = rngState * 1664525u + 1013904223u;
    return rngState;
}

static int absI(int v) { return v < 0 ? -v : v; }

static uint8_t unit_is_military(uint8_t type) {
    return (type != UNIT_VILLAGER && type != UNIT_FISHING) ? 1 : 0;
}

static int distSqFp(int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    int32_t dx = (x2 - x1) >> 4;
    int32_t dy = (y2 - y1) >> 4;
    return dx * dx + dy * dy;
}

void game_set_status(GameState *g, const char *msg) {
    strncpy(g->statusMsg, msg, sizeof(g->statusMsg) - 1);
    g->statusMsg[sizeof(g->statusMsg) - 1] = '\0';
    g->statusTimer = 150;
}

void game_reroll_seed(GameState *g) {
    uint32_t mix = (uint32_t)g->frameCount * 2654435761u ^ (uint32_t)svcGetSystemTick() ^ nextRand() ^ 0x9E3779B9u;
    if (mix == 0 || mix == g->mapSeed) mix ^= 0xA5A55A5Au;
    g->mapSeed = mix;
    g->menuBiome = (MapBiome)(mix % BIOME_COUNT);
}

static void get_zoom_ratio(const GameState *g, int *num, int *den) {
    if (g->zoomLevel == 0) { *num = 7; *den = 10; }
    else if (g->zoomLevel == 2) { *num = 3; *den = 2; }
    else { *num = 1; *den = 1; }
}

void game_tile_to_screen(const GameState *g, int32_t txFp, int32_t tyFp, int *sx, int *sy) {
    int vw = game_view_w(g);
    int vh = game_view_h(g);
    int zNum = 1, zDen = 1;
    get_zoom_ratio(g, &zNum, &zDen);
    int32_t isoX = ((txFp - tyFp) * (ISO_TW / 2)) >> FP_SHIFT;
    int32_t isoY = ((txFp + tyFp) * (ISO_TH / 2)) >> FP_SHIFT;
    *sx = ((isoX - g->camX) * zNum) / zDen + (vw >> 1);
    *sy = ((isoY - g->camY) * zNum) / zDen + (vh >> 1);
}

void game_screen_to_tile(const GameState *g, int sx, int sy, int32_t *txFp, int32_t *tyFp) {
    int vw = game_view_w(g);
    int vh = game_view_h(g);
    int zNum = 1, zDen = 1;
    get_zoom_ratio(g, &zNum, &zDen);
    int wx = ((sx - (vw >> 1)) * zDen) / zNum + g->camX;
    int wy = ((sy - (vh >> 1)) * zDen) / zNum + g->camY;
    int32_t sumFp = (wy * FP_ONE) / 6;
    int32_t diffFp = (wx * FP_ONE) / 12;
    int32_t tx = (sumFp + diffFp) / 2;
    int32_t ty = (sumFp - diffFp) / 2;
    if (tx < 0) tx = 0;
    if (ty < 0) ty = 0;
    if (tx >= (MAP_SIZE - 1) * FP_ONE) tx = (MAP_SIZE - 1) * FP_ONE;
    if (ty >= (MAP_SIZE - 1) * FP_ONE) ty = (MAP_SIZE - 1) * FP_ONE;
    *txFp = tx;
    *tyFp = ty;
}

static int spawn_unit(GameState *g, uint8_t owner, UnitType type, int32_t xFp, int32_t yFp) {
    for (int i = 0; i < MAX_UNITS; i++) {
        if (!g->units[i].active) {
            Unit *u = &g->units[i];
            memset(u, 0, sizeof(Unit));
            u->active = 1;
            u->owner = owner;
            u->type = (uint8_t)type;
            u->state = USTATE_IDLE;
            u->xFp = xFp;
            u->yFp = yFp;
            u->targetXFp = xFp;
            u->targetYFp = yFp;
            u->targetEntity = -1;
            int hp = UNIT_STATS[type].maxHp;
            if (type == UNIT_KNIGHT) {
                hp += (hp * CIV_DEFS[g->factions[owner].civ].cavHpPct) / 100;
            }
            u->maxHp = (int16_t)hp;
            u->hp = (int16_t)hp;
            return i;
        }
    }
    return -1;
}

static int spawn_building(GameState *g, uint8_t owner, BuildingType type, int tx, int ty, uint8_t preBuilt) {
    if (tx < 1 || ty < 1 || tx >= MAP_SIZE - 2 || ty >= MAP_SIZE - 2) return -1;
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (!g->buildings[i].active) {
            Building *b = &g->buildings[i];
            memset(b, 0, sizeof(Building));
            b->active = 1;
            b->owner = owner;
            b->type = (uint8_t)type;
            b->built = preBuilt;
            b->tx = (int16_t)tx;
            b->ty = (int16_t)ty;
            b->maxHp = (int16_t)BLD_STATS[type].maxHp;
            b->hp = preBuilt ? b->maxHp : (b->maxHp / 4);
            b->buildProg = preBuilt ? 100 : 10;
            b->queueType = -1;
            b->foodLeft = (type == BLD_FARM) ? 240 : 0;
            int sz = BLD_STATS[type].size;
            for (int dy = 0; dy < sz; dy++) {
                for (int dx = 0; dx < sz; dx++) {
                    if (g->tiles[ty + dy][tx + dx] != TILE_WATER) {
                        g->tiles[ty + dy][tx + dx] = TILE_DIRT;
                    }
                    g->resLeft[ty + dy][tx + dx] = 0;
                }
            }
            return i;
        }
    }
    return -1;
}

static void spawn_projectile(GameState *g, uint8_t owner, int32_t xFp, int32_t yFp, int targetUnit, int dmg, uint8_t isStone) {
    if (targetUnit < 0 || targetUnit >= MAX_UNITS || !g->units[targetUnit].active) return;
    for (int i = 0; i < MAX_PROJ; i++) {
        if (!g->proj[i].active) {
            Projectile *p = &g->proj[i];
            p->active = 1;
            p->owner = owner;
            p->isStone = isStone;
            p->xFp = xFp;
            p->yFp = yFp;
            int32_t dx = g->units[targetUnit].xFp - xFp;
            int32_t dy = g->units[targetUnit].yFp - yFp;
            p->vxFp = dx / 12;
            p->vyFp = dy / 12;
            if (p->vxFp == 0 && p->vyFp == 0) p->vxFp = 8;
            p->life = 12;
            p->dmg = (int16_t)dmg;
            p->targetUnit = (int16_t)targetUnit;
            return;
        }
    }
}

static void reveal_fog(GameState *g, int cx, int cy, int rad) {
    for (int y = cy - rad; y <= cy + rad; y++) {
        if (y < 0 || y >= MAP_SIZE) continue;
        for (int x = cx - rad; x <= cx + rad; x++) {
            if (x < 0 || x >= MAP_SIZE) continue;
            int dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy <= rad * rad) g->fog[y][x] = 2;
        }
    }
}

static void reveal_all_map(GameState *g) {
    for (int y = 0; y < MAP_SIZE; y++) {
        for (int x = 0; x < MAP_SIZE; x++) {
            g->fog[y][x] = 2;
        }
    }
}

static void update_fog_and_pop(GameState *g) {
    if (g->spectateWorld) {
        reveal_all_map(g);
    } else {
        for (int y = 0; y < MAP_SIZE; y++) {
            for (int x = 0; x < MAP_SIZE; x++) {
                if (g->fog[y][x] == 2) g->fog[y][x] = 1;
            }
        }
    }
    for (int f = 0; f < 3; f++) {
        g->factions[f].pop = 0;
        g->factions[f].popCap = 0;
    }
    for (int i = 0; i < MAX_UNITS; i++) {
        if (!g->units[i].active) continue;
        uint8_t ow = g->units[i].owner;
        g->factions[ow].pop++;
        if (g->units[i].state == USTATE_GARRISON && g->units[i].targetEntity >= 1000) continue;
        if (!g->spectateWorld && ow == g->localFaction) {
            int rad = (g->units[i].type == UNIT_SCOUT) ? 9 : 6;
            reveal_fog(g, g->units[i].xFp >> FP_SHIFT, g->units[i].yFp >> FP_SHIFT, rad);
        }
    }
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (!g->buildings[i].active) continue;
        uint8_t ow = g->buildings[i].owner;
        if (g->buildings[i].built) g->factions[ow].popCap += BLD_STATS[g->buildings[i].type].popBonus;
        if (!g->spectateWorld && ow == g->localFaction) reveal_fog(g, g->buildings[i].tx, g->buildings[i].ty, 8);
    }
}

void game_center_on_tc(GameState *g) {
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (g->buildings[i].active && g->buildings[i].owner == g->localFaction && g->buildings[i].type == BLD_TC) {
            int32_t txFp = (g->buildings[i].tx + 1) * FP_ONE;
            int32_t tyFp = (g->buildings[i].ty + 1) * FP_ONE;
            g->camX = ((txFp - tyFp) * (ISO_TW / 2)) >> FP_SHIFT;
            g->camY = ((txFp + tyFp) * (ISO_TH / 2)) >> FP_SHIFT;
            g->selectedBuilding = i;
            for (int u = 0; u < MAX_UNITS; u++) g->units[u].selected = 0;
            return;
        }
    }
}

void game_select_idle_villager(GameState *g) {
    for (int i = 0; i < MAX_UNITS; i++) {
        if (g->units[i].active && g->units[i].owner == g->localFaction &&
            g->units[i].type == UNIT_VILLAGER && g->units[i].state == USTATE_IDLE) {
            for (int j = 0; j < MAX_UNITS; j++) g->units[j].selected = 0;
            g->units[i].selected = 1;
            g->selectedBuilding = -1;
            g->camX = ((g->units[i].xFp - g->units[i].yFp) * (ISO_TW / 2)) >> FP_SHIFT;
            g->camY = ((g->units[i].xFp + g->units[i].yFp) * (ISO_TH / 2)) >> FP_SHIFT;
            game_set_status(g, "ALDEANO INACTIVO");
            return;
        }
    }
    game_set_status(g, "SIN ALDEANOS INACTIVOS");
}

static void clamp_camera(GameState *g) {
    if (g->camX < -780) g->camX = -780;
    if (g->camX > 780)  g->camX = 780;
    if (g->camY < -20)  g->camY = -20;
    if (g->camY > 790)  g->camY = 790;
}

static void notify_under_attack(GameState *g) {
    if (g->attackSfxCd == 0) {
        music_play_sfx(SFX_ATTACK);
        g->attackSfxCd = 180;
        game_set_status(g, "!TE ATACAN!");
    }
}

void game_init_menu(GameState *g) {
    uint8_t isNew = g->isNew3ds;
    uint8_t onBot = g->gameOnBottom;
    uint8_t introDone = g->introDone;
    uint8_t savedZoom = (!g->stateInited || g->zoomLevel > 2) ? 1 : g->zoomLevel;
    uint8_t savedAutoFarms = g->stateInited ? g->autoFarms : 1;
    MapType savedMap = g->menuMap < MAP_COUNT ? g->menuMap : MAP_PLAINS;
    CivId savedCiv = g->menuCiv < CIV_COUNT ? g->menuCiv : CIV_FRANKS;
    CivId ai1 = g->aiCiv[1] < CIV_COUNT ? g->aiCiv[1] : (CivId)((savedCiv + 3) % CIV_COUNT);
    CivId ai2 = g->aiCiv[2] < CIV_COUNT ? g->aiCiv[2] : (CivId)((savedCiv + 6) % CIV_COUNT);
    DifficultyId diff = g->difficulty < DIFF_COUNT ? g->difficulty : DIFF_NORMAL;
    uint8_t rivals = g->rivalCount <= 2 ? g->rivalCount : 1;
    uint32_t seed = g->mapSeed ? g->mapSeed : 0x2468ACE1u;
    MapBiome savedBiome = g->menuBiome < BIOME_COUNT ? g->menuBiome : BIOME_GRASS;
    uint8_t onlineOn = g->onlineEnabled;
    uint8_t onlineHost = g->onlineHostMode;
    LanSession savedLan = g->lan;

    memset(g, 0, sizeof(GameState));
    g->stateInited = 1;
    g->isNew3ds = isNew;
    g->gameOnBottom = onBot;
    g->zoomLevel = savedZoom;
    g->autoFarms = savedAutoFarms;
    g->introDone = introDone;
    g->screen = introDone ? SCREEN_MENU : SCREEN_INTRO;
    g->introTimer = 0;
    g->menuTab = MENU_TAB_MAPA;
    g->menuRow = 0;
    g->lan = savedLan;
    g->inMenu = 1;
    g->rivalCount = rivals;
    g->difficulty = diff;
    g->menuCiv = savedCiv;
    g->aiCiv[0] = savedCiv;
    g->aiCiv[1] = ai1;
    g->aiCiv[2] = ai2;
    g->menuMap = savedMap;
    g->menuBiome = savedBiome;
    g->mapSeed = seed;
    g->onlineEnabled = onlineOn;
    g->onlineIsWifi = 1;
    g->onlineHostMode = onlineHost;
    g->touchActionMode = 1;
    g->buildPlaceType = -1;
    g->selectedBuilding = -1;
    g->cursorX = game_view_w(g) >> 1;
    g->cursorY = game_view_h(g) >> 1;
    g->hasSaveFile = game_check_save_exists();
    music_set_mode(MUSIC_MODE_MENU);
}

static void setup_base(GameState *g, uint8_t owner, CivId civ, int bx, int by) {
    g->factions[owner].civ = civ;
    g->factions[owner].age = AGE_DARK;
    g->factions[owner].wood = 220;
    g->factions[owner].food = 220;
    g->factions[owner].gold = 120;
    g->factions[owner].stone = 150;
    spawn_building(g, owner, BLD_TC, bx, by, 1);
    spawn_unit(g, owner, UNIT_VILLAGER, (bx - 1) * FP_ONE, (by + 2) * FP_ONE);
    spawn_unit(g, owner, UNIT_VILLAGER, (bx + 2) * FP_ONE, (by + 2) * FP_ONE);
    spawn_unit(g, owner, UNIT_VILLAGER, (bx + 3) * FP_ONE, (by + 1) * FP_ONE);
    spawn_unit(g, owner, UNIT_MILITIA,  (bx + 2) * FP_ONE, (by - 1) * FP_ONE);
    spawn_unit(g, owner, UNIT_SCOUT,    (bx - 2) * FP_ONE, (by + 1) * FP_ONE);

    for (int k = 0; k < 4; k++) {
        int gx = bx - 4 + k, gy = by - 3;
        if (gx > 1 && gy > 1) {
            g->tiles[gy][gx] = TILE_GOLD;
            g->resLeft[gy][gx] = (uint16_t)(100 + (nextRand() % 51));
        }
        int sx = bx + 4, sy = by - 2 + k;
        if (sx < MAP_SIZE - 2 && sy > 1) {
            g->tiles[sy][sx] = TILE_STONE;
            g->resLeft[sy][sx] = (uint16_t)(200 + (nextRand() % 51));
        }
        int fx = bx - 3 + k, fy = by + 4;
        if (fx > 1 && fy < MAP_SIZE - 2) {
            g->tiles[fy][fx] = TILE_BERRY;
            g->resLeft[fy][fx] = 220;
        }
    }
}

static void clear_base_zone(GameState *g, int bx, int by, uint8_t groundTile) {
    for (int dy = -6; dy <= 6; dy++) {
        for (int dx = -6; dx <= 6; dx++) {
            int x = bx + dx, y = by + dy;
            if (x > 1 && y > 1 && x < MAP_SIZE - 2 && y < MAP_SIZE - 2) {
                g->tiles[y][x] = groundTile;
                g->resLeft[y][x] = 0;
            }
        }
    }
}

void game_start_match_full(GameState *g, CivId p1Civ, CivId p2Civ, MapType mapType, uint32_t seed) {
    uint8_t rivals = g->rivalCount;
    uint8_t onBot = g->gameOnBottom;
    uint8_t localFac = g->localFaction;
    uint8_t isNew = g->isNew3ds;
    uint8_t savedZoom = (!g->stateInited || g->zoomLevel > 2) ? 1 : g->zoomLevel;
    uint8_t savedAutoFarms = g->stateInited ? g->autoFarms : 1;
    CivId chosen = g->menuCiv;
    CivId ai1 = p2Civ < CIV_COUNT ? p2Civ : g->aiCiv[1];
    CivId ai2 = g->aiCiv[2] < CIV_COUNT ? g->aiCiv[2] : (CivId)((p1Civ + 6) % CIV_COUNT);
    DifficultyId diff = g->difficulty < DIFF_COUNT ? g->difficulty : DIFF_NORMAL;
    MapType mtype = (mapType < MAP_COUNT) ? mapType : MAP_PLAINS;
    uint8_t onlineOn = g->onlineEnabled;
    uint8_t onlineHost = g->onlineHostMode;
    LanSession savedLan = g->lan;

    memset(g, 0, sizeof(GameState));
    g->stateInited = 1;
    g->inMenu = 0;
    g->introDone = 1;
    g->screen = SCREEN_GAME;
    g->rivalCount = rivals;
    g->difficulty = diff;
    g->gameOnBottom = onBot;
    g->zoomLevel = savedZoom;
    g->autoFarms = savedAutoFarms;
    g->localFaction = localFac;
    g->isNew3ds = isNew;
    g->menuCiv = chosen;
    g->aiCiv[0] = p1Civ;
    g->aiCiv[1] = ai1;
    g->aiCiv[2] = ai2;
    g->menuMap = mtype;
    g->mapSeed = seed;
    g->onlineEnabled = onlineOn;
    g->onlineIsWifi = 1;
    g->onlineHostMode = onlineHost;
    g->touchActionMode = 1;
    g->lan = savedLan;
    g->buildPlaceType = -1;
    g->selectedBuilding = -1;
    g->cursorX = game_view_w(g) >> 1;
    g->cursorY = game_view_h(g) >> 1;

    if (mtype == MAP_SNOW) g->activeBiome = BIOME_SNOW;
    else if (mtype == MAP_SEED) g->activeBiome = (MapBiome)(seed % BIOME_COUNT);
    else g->activeBiome = BIOME_GRASS;
    g->menuBiome = g->activeBiome;

    rngState = seed ? seed : 0x2468ACE1u;
    uint8_t baseTile = (g->activeBiome == BIOME_SNOW) ? TILE_SNOW :
                       (g->activeBiome == BIOME_DESERT ? TILE_SAND : TILE_GRASS);

    int seedStyle = (int)(seed % 3u);
    int lakeX = 24 + (int)((seed >> 4) % 17u);
    int lakeY = 24 + (int)((seed >> 9) % 17u);
    int lakeR2 = 30 + (int)((seed >> 13) % 24u);

    for (int y = 0; y < MAP_SIZE; y++) {
        for (int x = 0; x < MAP_SIZE; x++) {
            g->tiles[y][x] = baseTile;
            uint32_t r = nextRand() % 100;
            int sum = x + y;
            int diffCoord = x - y;

            if (x <= 1 || y <= 1 || x >= MAP_SIZE - 2 || y >= MAP_SIZE - 2) {
                g->tiles[y][x] = TILE_WATER;
            } else if (mtype == MAP_SEED) {
                int inWater = 0;
                int isRock = 0;
                if (seedStyle == 0) {
                    int dx = x - lakeX, dy = y - lakeY;
                    if (dx * dx + dy * dy <= lakeR2) inWater = 1;
                } else if (seedStyle == 1) {
                    int riverOff = (int)((seed >> 6) % 9u) - 4;
                    int band = sum - (64 + riverOff);
                    if (absI(band) <= 2 && absI(diffCoord - 14) > 3 && absI(diffCoord + 14) > 3) {
                        inWater = 1;
                    }
                } else {
                    int ridgeBand = sum - 63;
                    if (absI(ridgeBand) <= 2 && absI(diffCoord) > 4 && absI(diffCoord - 20) > 3 && absI(diffCoord + 20) > 3) {
                        isRock = 1;
                    }
                }
                if (inWater) {
                    g->tiles[y][x] = TILE_WATER;
                } else if (isRock) {
                    g->tiles[y][x] = TILE_ROCK;
                } else if (r < 13) {
                    g->tiles[y][x] = TILE_FOREST; g->resLeft[y][x] = (uint16_t)(150 + (nextRand() % 31));
                } else if (r < 15) {
                    g->tiles[y][x] = TILE_GOLD;   g->resLeft[y][x] = (uint16_t)(100 + (nextRand() % 51));
                } else if (r < 18) {
                    g->tiles[y][x] = TILE_STONE;  g->resLeft[y][x] = (uint16_t)(200 + (nextRand() % 51));
                } else if (r < 20) {
                    g->tiles[y][x] = TILE_BERRY;  g->resLeft[y][x] = 220;
                } else if (r < 23) {
                    g->tiles[y][x] = TILE_ROCK;
                }
            } else if (mtype == MAP_ISLANDS) {
                int inChannel = (sum >= 55 && sum <= 71);
                int cross1 = absI(diffCoord - 16) <= 2;
                int cross2 = absI(diffCoord + 16) <= 2;
                if (x <= 3 || y <= 3 || x >= MAP_SIZE - 4 || y >= MAP_SIZE - 4) {
                    g->tiles[y][x] = TILE_WATER;
                } else if (inChannel && !cross1 && !cross2) {
                    g->tiles[y][x] = TILE_WATER;
                } else if (inChannel && (cross1 || cross2)) {
                    g->tiles[y][x] = TILE_DIRT;
                } else if (r < 12) {
                    g->tiles[y][x] = TILE_FOREST; g->resLeft[y][x] = (uint16_t)(150 + (nextRand() % 31));
                } else if (r < 14) {
                    g->tiles[y][x] = TILE_GOLD;   g->resLeft[y][x] = (uint16_t)(100 + (nextRand() % 51));
                } else if (r < 16) {
                    g->tiles[y][x] = TILE_STONE;  g->resLeft[y][x] = (uint16_t)(200 + (nextRand() % 51));
                } else if (r < 18) {
                    g->tiles[y][x] = TILE_BERRY;  g->resLeft[y][x] = 220;
                }
            } else if (mtype == MAP_PASS) {
                int onRidge = (sum >= 59 && sum <= 65);
                int pass1 = absI(diffCoord) <= 3;
                int pass2 = (absI(diffCoord - 22) <= 2 || absI(diffCoord + 22) <= 2);
                if (onRidge && !pass1 && !pass2) {
                    g->tiles[y][x] = TILE_ROCK;
                } else if ((x <= 6 && y >= MAP_SIZE - 11) || (y <= 6 && x >= MAP_SIZE - 11)) {
                    g->tiles[y][x] = TILE_WATER;
                } else if (r < 13) {
                    g->tiles[y][x] = TILE_FOREST; g->resLeft[y][x] = (uint16_t)(150 + (nextRand() % 31));
                } else if (r < 15) {
                    g->tiles[y][x] = TILE_GOLD;   g->resLeft[y][x] = (uint16_t)(100 + (nextRand() % 51));
                } else if (r < 18) {
                    g->tiles[y][x] = TILE_STONE;  g->resLeft[y][x] = (uint16_t)(200 + (nextRand() % 51));
                } else if (r < 20) {
                    g->tiles[y][x] = TILE_BERRY;  g->resLeft[y][x] = 220;
                }
            } else if (mtype == MAP_SNOW) {
                int dx1 = x - 14, dy1 = y - 14;
                int dx2 = x - 50, dy2 = y - 50;
                int dxc = x - 32, dyc = y - 32;
                if (dxc * dxc + dyc * dyc <= 30 || dx1 * dx1 + dy1 * dy1 <= 20 || dx2 * dx2 + dy2 * dy2 <= 20) {
                    g->tiles[y][x] = TILE_WATER;
                } else if (r < 14) {
                    g->tiles[y][x] = TILE_FOREST; g->resLeft[y][x] = (uint16_t)(150 + (nextRand() % 31));
                } else if (r < 16) {
                    g->tiles[y][x] = TILE_GOLD;   g->resLeft[y][x] = (uint16_t)(100 + (nextRand() % 51));
                } else if (r < 19) {
                    g->tiles[y][x] = TILE_STONE;  g->resLeft[y][x] = (uint16_t)(200 + (nextRand() % 51));
                } else if (r < 21) {
                    g->tiles[y][x] = TILE_BERRY;  g->resLeft[y][x] = 220;
                } else if (r < 26) {
                    g->tiles[y][x] = TILE_ROCK;
                }
            } else {
                if (x > 26 && x < 38 && y > 26 && y < 38) {
                    g->tiles[y][x] = TILE_WATER;
                } else if (r < 13) {
                    g->tiles[y][x] = TILE_FOREST; g->resLeft[y][x] = (uint16_t)(150 + (nextRand() % 31));
                } else if (r < 15) {
                    g->tiles[y][x] = TILE_GOLD;   g->resLeft[y][x] = (uint16_t)(100 + (nextRand() % 51));
                } else if (r < 17) {
                    g->tiles[y][x] = TILE_STONE;  g->resLeft[y][x] = (uint16_t)(200 + (nextRand() % 51));
                } else if (r < 19) {
                    g->tiles[y][x] = TILE_BERRY;  g->resLeft[y][x] = 220;
                }
            }
        }
    }

    if (g->activeBiome == BIOME_GRASS) {
        for (int y = 2; y < MAP_SIZE - 2; y++) {
            for (int x = 2; x < MAP_SIZE - 2; x++) {
                if (g->tiles[y][x] == TILE_GRASS) {
                    if (g->tiles[y - 1][x] == TILE_WATER || g->tiles[y + 1][x] == TILE_WATER ||
                        g->tiles[y][x - 1] == TILE_WATER || g->tiles[y][x + 1] == TILE_WATER) {
                        g->tiles[y][x] = TILE_SAND;
                    }
                }
            }
        }
    }

    clear_base_zone(g, 10, 50, baseTile);
    setup_base(g, FACTION_PLAYER, p1Civ, 10, 50);
    if (rivals >= 1) {
        clear_base_zone(g, 50, 10, baseTile);
        setup_base(g, FACTION_AI1, ai1, 50, 10);
    }
    if (rivals >= 2) {
        clear_base_zone(g, 50, 50, baseTile);
        setup_base(g, FACTION_AI2, ai2, 50, 50);
    }

    for (int f = 0; f <= rivals && f < 3; f++) {
        int bx = (f == 0) ? 10 : 50;
        int by = (f == 1) ? 10 : 50;
        int sOff[4][2] = {{-3, -1}, {-2, -4}, {4, 3}, {1, -4}};
        for (int k = 0; k < 4; k++) {
            int ax = bx + sOff[k][0], ay = by + sOff[k][1];
            if (ax > 1 && ay > 1 && ax < MAP_SIZE - 2 && ay < MAP_SIZE - 2 &&
                g->tiles[ay][ax] != TILE_WATER && g->tiles[ay][ax] != TILE_ROCK) {
                for (int i = 0; i < MAX_ANIMALS; i++) {
                    if (!g->animals[i].active) {
                        Animal *an = &g->animals[i];
                        memset(an, 0, sizeof(Animal));
                        an->active = 1;
                        an->type = (k == 3) ? ANIMAL_COW : ANIMAL_SHEEP;
                        an->foodLeft = (an->type == ANIMAL_COW) ? 150 : 100;
                        an->xFp = ax * FP_ONE + (FP_ONE / 2);
                        an->yFp = ay * FP_ONE + (FP_ONE / 2);
                        an->targetXFp = an->xFp;
                        an->targetYFp = an->yFp;
                        an->wanderTimer = (uint8_t)(40 + (nextRand() % 90));
                        break;
                    }
                }
            }
        }
    }
    for (int tries = 0; tries < 140; tries++) {
        int cnt = 0;
        for (int i = 0; i < MAX_ANIMALS; i++) if (g->animals[i].active) cnt++;
        if (cnt >= MAX_ANIMALS) break;
        int hx = 6 + (int)(nextRand() % (MAP_SIZE - 12));
        int hy = 6 + (int)(nextRand() % (MAP_SIZE - 12));
        uint8_t t = g->tiles[hy][hx];
        if (t != TILE_GRASS && t != TILE_SAND && t != TILE_SNOW && t != TILE_DIRT) continue;
        AnimalType at = ((nextRand() % 5) == 0) ? ANIMAL_COW : (((nextRand() % 3) == 0) ? ANIMAL_SHEEP : ANIMAL_DEER);
        int herd = (at == ANIMAL_DEER) ? 2 : 1;
        for (int h = 0; h < herd; h++) {
            int ax = hx + (h == 1 ? 1 : 0), ay = hy + (h == 1 ? 1 : 0);
            uint8_t ht = g->tiles[ay][ax];
            if (ht != TILE_GRASS && ht != TILE_SAND && ht != TILE_SNOW && ht != TILE_DIRT) continue;
            for (int i = 0; i < MAX_ANIMALS; i++) {
                if (!g->animals[i].active) {
                    Animal *an = &g->animals[i];
                    memset(an, 0, sizeof(Animal));
                    an->active = 1;
                    an->type = (uint8_t)at;
                    an->foodLeft = (at == ANIMAL_COW) ? 150 : (at == ANIMAL_DEER ? 140 : 100);
                    an->xFp = ax * FP_ONE + (FP_ONE / 2);
                    an->yFp = ay * FP_ONE + (FP_ONE / 2);
                    an->targetXFp = an->xFp;
                    an->targetYFp = an->yFp;
                    an->wanderTimer = (uint8_t)(35 + (nextRand() % 110));
                    break;
                }
            }
        }
    }

    music_set_mode(MUSIC_MODE_START);
    render_invalidate_minimap();
    update_fog_and_pop(g);
    game_center_on_tc(g);
    clamp_camera(g);
    game_set_status(g, g->lan.state == LAN_PLAYING ? "MULTIJUGADOR OK!" :
                       (g->activeBiome == BIOME_SNOW ? "MAPA: NIEVE!" :
                       (g->activeBiome == BIOME_DESERT ? "MAPA: DESIERTO!" : "A CONQUISTAR!")));
}

void game_start_match_seeded(GameState *g, CivId p1Civ, CivId p2Civ, uint32_t seed) {
    game_start_match_full(g, p1Civ, p2Civ, g->menuMap, seed);
}

void game_start_match(GameState *g) {
    g->localFaction = FACTION_PLAYER;
    uint32_t seed = (g->menuMap == MAP_SEED) ? g->mapSeed : (0x2468ACE1u + (uint32_t)g->menuCiv * 97u);
    if (seed == 0) seed = 0x2468ACE1u;
    game_start_match_full(g, g->menuCiv, g->aiCiv[1], g->menuMap, seed);
}

static int find_nearest_tc(const GameState *g, uint8_t owner, int32_t xFp, int32_t yFp) {
    int best = -1, bestD = 0x7FFFFFFF;
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (g->buildings[i].active && g->buildings[i].owner == owner &&
            g->buildings[i].built && g->buildings[i].type == BLD_TC) {
            int d = distSqFp(xFp, yFp, g->buildings[i].tx * FP_ONE, g->buildings[i].ty * FP_ONE);
            if (d < bestD) { bestD = d; best = i; }
        }
    }
    return best;
}

static int find_nearest_dropoff(const GameState *g, uint8_t owner, uint8_t carryType, int32_t xFp, int32_t yFp) {
    int best = -1, bestD = 0x7FFFFFFF;
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        const Building *b = &g->buildings[i];
        if (!b->active || b->owner != owner || !b->built) continue;
        uint8_t valid = 0;
        if (b->type == BLD_TC) valid = 1;
        else if (carryType == 0 && b->type == BLD_LUMBER_CAMP) valid = 1;
        else if (carryType == 1 && b->type == BLD_MILL) valid = 1;
        else if ((carryType == 2 || carryType == 3) && b->type == BLD_MINING_CAMP) valid = 1;
        if (!valid) continue;
        int d = distSqFp(xFp, yFp, b->tx * FP_ONE, b->ty * FP_ONE);
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

static uint8_t has_mill_nearby(const GameState *g, uint8_t owner, int tx, int ty) {
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        const Building *b = &g->buildings[i];
        if (b->active && b->owner == owner && b->built && b->type == BLD_MILL) {
            int dx = b->tx - tx;
            int dy = b->ty - ty;
            if (dx * dx + dy * dy <= 36) return 1;
        }
    }
    return 0;
}

static int find_farm_at(const GameState *g, uint8_t owner, int tx, int ty) {
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        const Building *b = &g->buildings[i];
        if (b->active && b->owner == owner && b->built && b->type == BLD_FARM &&
            b->tx == tx && b->ty == ty && b->foodLeft > 0) {
            return i;
        }
    }
    return -1;
}

uint8_t game_building_min_age(BuildingType bt) {
    switch (bt) {
        case BLD_RANGE:
        case BLD_STABLE:
        case BLD_BLACKSMITH:
        case BLD_TOWER:
            return AGE_FEUDAL;
        case BLD_TC:
        case BLD_SIEGE:
        case BLD_CASTLE:
            return AGE_CASTLE;
        default:
            return AGE_DARK;
    }
}

uint8_t game_unit_min_age(UnitType ut) {
    switch (ut) {
        case UNIT_SPEARMAN:
        case UNIT_ARCHER:
        case UNIT_SKIRMISHER:
        case UNIT_SCOUT:
        case UNIT_GALLEY:
            return AGE_FEUDAL;
        case UNIT_KNIGHT:
        case UNIT_UNIQUE:
        case UNIT_RAM:
        case UNIT_MANGONEL:
            return AGE_CASTLE;
        default:
            return AGE_DARK;
    }
}

uint8_t game_can_advance_age(const GameState *g, uint8_t owner, int *outFood, int *outGold, int *outBldHave, int *outBldNeed) {
    if (owner >= 3) {
        if (outFood) *outFood = 0;
        if (outGold) *outGold = 0;
        if (outBldHave) *outBldHave = 0;
        if (outBldNeed) *outBldNeed = 0;
        return 0;
    }
    const FactionState *f = &g->factions[owner];
    if (f->age >= AGE_IMPERIAL) {
        if (outFood) *outFood = 0;
        if (outGold) *outGold = 0;
        if (outBldHave) *outBldHave = 0;
        if (outBldNeed) *outBldNeed = 0;
        return 0;
    }

    int foodNeed = 500, goldNeed = 0, needB = 2, haveB = 0;
    if (f->age == AGE_DARK) {
        foodNeed = 500;
        goldNeed = 0;
        for (int i = 0; i < MAX_BUILDINGS; i++) {
            const Building *b = &g->buildings[i];
            if (!b->active || b->owner != owner || !b->built) continue;
            if (b->type == BLD_HOUSE || b->type == BLD_MILL || b->type == BLD_FARM ||
                b->type == BLD_LUMBER_CAMP || b->type == BLD_MINING_CAMP ||
                b->type == BLD_BARRACKS || b->type == BLD_DOCK || b->type == BLD_WALL) {
                haveB++;
            }
        }
    } else if (f->age == AGE_FEUDAL) {
        foodNeed = 800;
        goldNeed = 200;
        for (int i = 0; i < MAX_BUILDINGS; i++) {
            const Building *b = &g->buildings[i];
            if (!b->active || b->owner != owner || !b->built) continue;
            if (b->type == BLD_RANGE || b->type == BLD_STABLE ||
                b->type == BLD_BLACKSMITH || b->type == BLD_TOWER) {
                haveB++;
            }
        }
    } else if (f->age == AGE_CASTLE) {
        foodNeed = 1000;
        goldNeed = 800;
        int tcCount = 0;
        for (int i = 0; i < MAX_BUILDINGS; i++) {
            const Building *b = &g->buildings[i];
            if (!b->active || b->owner != owner || !b->built) continue;
            if (b->type == BLD_CASTLE) haveB += 2;
            else if (b->type == BLD_SIEGE || b->type == BLD_TOWER) haveB++;
            else if (b->type == BLD_TC) tcCount++;
        }
        if (tcCount > 1) haveB += (tcCount - 1);
    }

    if (f->civ == CIV_ITALIANS) {
        foodNeed = (foodNeed * 85) / 100;
        goldNeed = (goldNeed * 85) / 100;
    }

    if (outFood) *outFood = foodNeed;
    if (outGold) *outGold = goldNeed;
    if (outBldHave) *outBldHave = haveB;
    if (outBldNeed) *outBldNeed = needB;
    return (haveB >= needB && f->food >= foodNeed && f->gold >= goldNeed) ? 1 : 0;
}

static const char *animal_name(uint8_t type) {
    if (type == ANIMAL_SHEEP) return "OVEJA";
    if (type == ANIMAL_COW) return "VACA";
    return "CIERVO";
}

static void step_animals(GameState *g) {
    for (int i = 0; i < MAX_ANIMALS; i++) {
        Animal *a = &g->animals[i];
        if (!a->active || a->foodLeft <= 0) {
            a->active = 0;
            continue;
        }
        a->animTick++;
        if (a->type == ANIMAL_DEER && ((g->frameCount + i) & 7) == 0) {
            for (int u = 0; u < MAX_UNITS; u++) {
                const Unit *un = &g->units[u];
                if (!un->active || un->type != UNIT_VILLAGER || un->state != USTATE_GATHER) continue;
                if (un->targetEntity == 3000 + i &&
                    distSqFp(a->xFp, a->yFp, un->xFp, un->yFp) < (38 * 38)) {
                    int32_t fx = a->xFp - un->xFp;
                    int32_t fy = a->yFp - un->yFp;
                    int32_t nx = a->xFp + (fx >= 0 ? 2 * FP_ONE : -2 * FP_ONE);
                    int32_t ny = a->yFp + (fy >= 0 ? 2 * FP_ONE : -2 * FP_ONE);
                    int tx = nx >> FP_SHIFT, ty = ny >> FP_SHIFT;
                    if (tx > 2 && ty > 2 && tx < MAP_SIZE - 3 && ty < MAP_SIZE - 3 &&
                        g->tiles[ty][tx] != TILE_WATER && g->tiles[ty][tx] != TILE_ROCK) {
                        a->targetXFp = nx;
                        a->targetYFp = ny;
                        a->wanderTimer = 90;
                    }
                    break;
                }
            }
        }
        if (a->wanderTimer > 0) a->wanderTimer--;
        else {
            a->wanderTimer = (uint8_t)(80 + (nextRand() % 110));
            int dx = (int)(nextRand() % 5) - 2;
            int dy = (int)(nextRand() % 5) - 2;
            int ntx = (a->xFp >> FP_SHIFT) + dx;
            int nty = (a->yFp >> FP_SHIFT) + dy;
            if (ntx > 2 && nty > 2 && ntx < MAP_SIZE - 3 && nty < MAP_SIZE - 3 &&
                g->tiles[nty][ntx] != TILE_WATER && g->tiles[nty][ntx] != TILE_ROCK) {
                a->targetXFp = ntx * FP_ONE + (FP_ONE / 2);
                a->targetYFp = nty * FP_ONE + (FP_ONE / 2);
            }
        }
        int32_t dx = a->targetXFp - a->xFp;
        int32_t dy = a->targetYFp - a->yFp;
        int spd = (a->type == ANIMAL_DEER) ? 6 : 3;
        if ((dx < -spd || dx > spd) || (dy < -spd || dy > spd)) {
            int32_t stepX = dx > spd ? spd : (dx < -spd ? -spd : dx);
            int32_t stepY = dy > spd ? spd : (dy < -spd ? -spd : dy);
            int nx = (a->xFp + stepX) >> FP_SHIFT;
            int ny = (a->yFp + stepY) >> FP_SHIFT;
            if (nx > 1 && ny > 1 && nx < MAP_SIZE - 2 && ny < MAP_SIZE - 2 &&
                g->tiles[ny][nx] != TILE_WATER && g->tiles[ny][nx] != TILE_ROCK) {
                int32_t isoDx = stepX - stepY;
                if (isoDx < -1) a->facingLeft = 1;
                else if (isoDx > 1) a->facingLeft = 0;
                a->xFp += stepX;
                a->yFp += stepY;
            } else {
                a->targetXFp = a->xFp;
                a->targetYFp = a->yFp;
            }
        }
    }
}

static void queue_unit_for(GameState *g, uint8_t actor, int bIdx, UnitType uType) {
    if (bIdx < 0 || bIdx >= MAX_BUILDINGS || !g->buildings[bIdx].active) return;
    Building *b = &g->buildings[bIdx];
    if (b->owner != actor) return;
    FactionState *f = &g->factions[b->owner];
    if ((uint8_t)f->age < game_unit_min_age(uType)) {
        if (actor == g->localFaction) game_set_status(g, "EDAD INSUFICIENTE!");
        return;
    }
    if (b->queueType >= 0) {
        if (actor == g->localFaction) game_set_status(g, "COLA OCUPADA");
        return;
    }
    if (f->pop >= f->popCap) {
        if (actor == g->localFaction) game_set_status(g, "CONSTRUYE CASAS!");
        return;
    }
    int cFood = UNIT_STATS[uType].costFood;
    int cWood = UNIT_STATS[uType].costWood;
    int cGold = UNIT_STATS[uType].costGold;
    if (uType == UNIT_ARCHER || uType == UNIT_SKIRMISHER) {
        cWood = (cWood * (100 - CIV_DEFS[f->civ].archDiscountPct)) / 100;
        cGold = (cGold * (100 - CIV_DEFS[f->civ].archDiscountPct)) / 100;
    }
    cGold = (cGold * (100 - CIV_DEFS[f->civ].goldDiscountPct)) / 100;

    if (f->food < cFood || f->wood < cWood || f->gold < cGold) {
        if (actor == g->localFaction) game_set_status(g, "FALTAN RECURSOS");
        return;
    }
    f->food -= cFood;
    f->wood -= cWood;
    f->gold -= cGold;
    b->queueType = (int16_t)uType;
    b->queueTimer = (int16_t)UNIT_STATS[uType].trainFrames;
    if (actor == g->localFaction) game_set_status(g, "ENTRENANDO...");
}

static uint8_t is_point_blocked_for(const GameState *g, const Unit *u, int32_t xFp, int32_t yFp, int allowBldIdx) {
    int tx = xFp >> FP_SHIFT;
    int ty = yFp >> FP_SHIFT;
    if (tx < 0 || ty < 0 || tx >= MAP_SIZE || ty >= MAP_SIZE) return 1;
    uint8_t t = g->tiles[ty][tx];
    if (UNIT_STATS[u->type].isNaval) {
        return (t == TILE_WATER) ? 0 : 1;
    }
    if (t == TILE_WATER || t == TILE_ROCK) return 1;
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (i == allowBldIdx) continue;
        const Building *b = &g->buildings[i];
        if (!b->active || b->type == BLD_FARM) continue;
        int sz = BLD_STATS[b->type].size;
        if (xFp >= b->tx * FP_ONE - 24 && xFp <= (b->tx + sz) * FP_ONE + 24 &&
            yFp >= b->ty * FP_ONE - 24 && yFp <= (b->ty + sz) * FP_ONE + 24) {
            return 1;
        }
    }
    return 0;
}

static uint8_t is_adjacent_to_building(const Building *b, int32_t xFp, int32_t yFp) {
    int sz = BLD_STATS[b->type].size;
    int32_t minX = b->tx * FP_ONE - 170;
    int32_t maxX = (b->tx + sz) * FP_ONE + 170;
    int32_t minY = b->ty * FP_ONE - 170;
    int32_t maxY = (b->ty + sz) * FP_ONE + 170;
    return (xFp >= minX && xFp <= maxX && yFp >= minY && yFp <= maxY) ? 1 : 0;
}

static void move_unit_with_collision(const GameState *g, Unit *u, int32_t destXFp, int32_t destYFp, int spd, int allowBldIdx) {
    int32_t dx = destXFp - u->xFp;
    int32_t dy = destYFp - u->yFp;
    int32_t adx = dx < 0 ? -dx : dx;
    int32_t ady = dy < 0 ? -dy : dy;
    int32_t stepX = (adx > spd) ? (dx > 0 ? spd : -spd) : dx;
    int32_t stepY = (ady > spd) ? (dy > 0 ? spd : -spd) : dy;
    if (stepX == 0 && stepY == 0) return;

    if (is_point_blocked_for(g, u, u->xFp, u->yFp, allowBldIdx)) {
        int32_t nx = u->xFp + stepX, ny = u->yFp + stepY;
        int ntx = nx >> FP_SHIFT, nty = ny >> FP_SHIFT;
        if (ntx >= 0 && nty >= 0 && ntx < MAP_SIZE && nty < MAP_SIZE) {
            uint8_t nt = g->tiles[nty][ntx];
            if (UNIT_STATS[u->type].isNaval ? (nt == TILE_WATER) : (nt != TILE_WATER && nt != TILE_ROCK)) {
                u->xFp = nx;
                u->yFp = ny;
                return;
            }
        }
    }

    if (!is_point_blocked_for(g, u, u->xFp + stepX, u->yFp + stepY, allowBldIdx)) {
        u->xFp += stepX;
        u->yFp += stepY;
        return;
    }
    if (stepX != 0 && !is_point_blocked_for(g, u, u->xFp + stepX, u->yFp, allowBldIdx)) {
        u->xFp += stepX;
        return;
    }
    if (stepY != 0 && !is_point_blocked_for(g, u, u->xFp, u->yFp + stepY, allowBldIdx)) {
        u->yFp += stepY;
        return;
    }
    int det = spd > 0 ? spd : 8;
    int32_t alt[4][2] = {{det, -det}, {-det, det}, {det, det}, {-det, -det}};
    int bestK = -1;
    int bestD = distSqFp(u->xFp, u->yFp, destXFp, destYFp) + 400;
    for (int k = 0; k < 4; k++) {
        int32_t cx = u->xFp + alt[k][0];
        int32_t cy = u->yFp + alt[k][1];
        if (!is_point_blocked_for(g, u, cx, cy, allowBldIdx)) {
            int d = distSqFp(cx, cy, destXFp, destYFp);
            if (d < bestD) { bestD = d; bestK = k; }
        }
    }
    if (bestK >= 0) {
        u->xFp += alt[bestK][0];
        u->yFp += alt[bestK][1];
    }
}

static void find_safe_unit_spawn(const GameState *g, int bIdx, UnitType ut, int32_t *outXFp, int32_t *outYFp) {
    const Building *b = &g->buildings[bIdx];
    int sz = BLD_STATS[b->type].size;
    Unit tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.type = (uint8_t)ut;
    int32_t defX = (b->tx + 1) * FP_ONE;
    int32_t defY = (b->ty + sz) * FP_ONE + 64;
    if (!is_point_blocked_for(g, &tmp, defX, defY, -1)) {
        *outXFp = defX;
        *outYFp = defY;
        return;
    }
    for (int r = 1; r <= 4; r++) {
        for (int dy = -r; dy <= sz + r; dy++) {
            for (int dx = -r; dx <= sz + r; dx++) {
                int wx = b->tx + dx, wy = b->ty + dy;
                if (wx < 1 || wy < 1 || wx >= MAP_SIZE - 1 || wy >= MAP_SIZE - 1) continue;
                int32_t cx = wx * FP_ONE + (FP_ONE / 2);
                int32_t cy = wy * FP_ONE + (FP_ONE / 2);
                if (!is_point_blocked_for(g, &tmp, cx, cy, -1)) {
                    *outXFp = cx;
                    *outYFp = cy;
                    return;
                }
            }
        }
    }
    *outXFp = defX;
    *outYFp = defY;
}

static void ungarrison_tc_units(GameState *g, int tcIdx) {
    if (tcIdx < 0 || tcIdx >= MAX_BUILDINGS) return;
    Building *tc = &g->buildings[tcIdx];
    int sz = BLD_STATS[tc->type].size;
    int slot = 0;
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (!u->active || u->state != USTATE_GARRISON) continue;
        if (u->targetEntity != tcIdx && u->targetEntity != 1000 + tcIdx) continue;
        if (u->targetEntity >= 1000) {
            int32_t sxFp = (tc->tx + (slot % (sz + 1))) * FP_ONE + (FP_ONE / 2);
            int32_t syFp = (tc->ty + sz) * FP_ONE + 80 + ((slot / (sz + 1)) * 64);
            if (is_point_blocked_for(g, u, sxFp, syFp, -1)) {
                find_safe_unit_spawn(g, tcIdx, (UnitType)u->type, &sxFp, &syFp);
            }
            u->xFp = sxFp;
            u->yFp = syFp;
            slot++;
        }
        u->state = USTATE_IDLE;
        u->targetEntity = -1;
    }
    tc->garrisonCount = 0;
}

static void toggle_tc_bell(GameState *g, uint8_t actor, int tcIdx) {
    if (tcIdx < 0 || tcIdx >= MAX_BUILDINGS) return;
    Building *tc = &g->buildings[tcIdx];
    if (!tc->active || !tc->built || tc->type != BLD_TC || tc->owner != actor) return;

    int calling = 0;
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (u->active && u->state == USTATE_GARRISON &&
            (u->targetEntity == tcIdx || u->targetEntity == 1000 + tcIdx)) {
            calling = 1;
            break;
        }
    }
    if (tc->garrisonCount > 0 || calling) {
        ungarrison_tc_units(g, tcIdx);
        if (actor == g->localFaction) {
            music_play_sfx(SFX_ORDER);
            game_set_status(g, "CAMPANA: ALDEANOS FUERA");
        }
        return;
    }

    int32_t cxFp = (tc->tx + 1) * FP_ONE;
    int32_t cyFp = (tc->ty + 1) * FP_ONE;
    int ordered = 0;
    for (int i = 0; i < MAX_UNITS && ordered < 50; i++) {
        Unit *u = &g->units[i];
        if (!u->active || u->owner != actor || u->type != UNIT_VILLAGER || u->state == USTATE_GARRISON) continue;
        if (distSqFp(u->xFp, u->yFp, cxFp, cyFp) <= (320 * 320)) {
            u->state = USTATE_GARRISON;
            u->targetEntity = (int16_t)tcIdx;
            u->targetXFp = cxFp;
            u->targetYFp = cyFp;
            u->selected = 0;
            ordered++;
        }
    }
    if (actor == g->localFaction) {
        music_play_sfx(SFX_ORDER);
        if (ordered > 0) {
            char msg[28];
            snprintf(msg, sizeof(msg), "!CAMPANA! %d ALDEANOS", ordered);
            game_set_status(g, msg);
        } else {
            game_set_status(g, "SIN ALDEANOS CERCA");
        }
    }
}

static void trigger_tc_emergency(GameState *g, uint8_t actor, int tcIdx) {
    if (tcIdx < 0 || tcIdx >= MAX_BUILDINGS) return;
    Building *tc = &g->buildings[tcIdx];
    if (!tc->active || !tc->built || tc->type != BLD_TC || tc->owner != actor) return;

    int32_t cxFp = (tc->tx + 1) * FP_ONE;
    int32_t cyFp = (tc->ty + 1) * FP_ONE;
    int bestE = -1, bestD = 320 * 320;
    for (int e = 0; e < MAX_UNITS; e++) {
        if (g->units[e].active && g->units[e].owner != actor &&
            !(g->units[e].state == USTATE_GARRISON && g->units[e].targetEntity >= 1000)) {
            int d = distSqFp(cxFp, cyFp, g->units[e].xFp, g->units[e].yFp);
            if (d < bestD) { bestD = d; bestE = e; }
        }
    }
    int rallied = 0;
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (!u->active || u->owner != actor || !unit_is_military(u->type) || UNIT_STATS[u->type].isNaval) continue;
        if (bestE >= 0) {
            u->state = USTATE_ATTACK;
            u->targetEntity = (int16_t)bestE;
        } else {
            u->state = USTATE_MOVE;
            u->targetXFp = (tc->tx + 1) * FP_ONE;
            u->targetYFp = (tc->ty + 3) * FP_ONE;
            u->targetEntity = -1;
        }
        rallied++;
    }
    if (actor == g->localFaction) {
        music_play_sfx(SFX_ORDER);
        char msg[28];
        snprintf(msg, sizeof(msg), "!EMERGENCIA! (%d UNID)", rallied);
        game_set_status(g, msg);
    }
}

static uint8_t try_auto_farm_for_villager(GameState *g, Unit *u) {
    if (!g->autoFarms) return 0;
    FactionState *f = &g->factions[u->owner];
    if (f->wood < BLD_STATS[BLD_FARM].costWood) return 0;

    int bestCenter = -1, bestD = 0x7FFFFFFF;
    for (int pass = 0; pass < 2 && bestCenter < 0; pass++) {
        BuildingType want = (pass == 0) ? BLD_MILL : BLD_TC;
        for (int i = 0; i < MAX_BUILDINGS; i++) {
            const Building *b = &g->buildings[i];
            if (!b->active || b->owner != u->owner || !b->built || b->type != want) continue;
            int d = distSqFp(u->xFp, u->yFp, b->tx * FP_ONE, b->ty * FP_ONE);
            if (d < bestD) { bestD = d; bestCenter = i; }
        }
    }
    if (bestCenter < 0) return 0;

    const Building *cb = &g->buildings[bestCenter];
    int sz = BLD_STATS[cb->type].size;
    for (int r = 1; r <= 3; r++) {
        for (int dy = -r; dy <= sz + r - 1; dy++) {
            for (int dx = -r; dx <= sz + r - 1; dx++) {
                int ftx = cb->tx + dx, fty = cb->ty + dy;
                if (ftx >= cb->tx && ftx < cb->tx + sz && fty >= cb->ty && fty < cb->ty + sz) continue;
                if (game_can_place_building(g, BLD_FARM, ftx, fty)) {
                    f->wood -= BLD_STATS[BLD_FARM].costWood;
                    int fbIdx = spawn_building(g, u->owner, BLD_FARM, ftx, fty, 0);
                    if (fbIdx >= 0) {
                        u->state = USTATE_BUILD;
                        u->targetEntity = (int16_t)fbIdx;
                        u->targetXFp = ftx * FP_ONE + (FP_ONE / 2);
                        u->targetYFp = fty * FP_ONE + (FP_ONE / 2);
                        return 1;
                    }
                    return 0;
                }
            }
        }
    }
    return 0;
}

static uint8_t assign_villager_to_res(GameState *g, Unit *u, uint8_t wantCarry) {
    int ux = u->xFp >> FP_SHIFT, uy = u->yFp >> FP_SHIFT;
    if (wantCarry == 1) {
        int bestF = -1, bestFD = 0x7FFFFFFF;
        for (int i = 0; i < MAX_BUILDINGS; i++) {
            const Building *b = &g->buildings[i];
            if (b->active && b->owner == u->owner && b->built && b->type == BLD_FARM && b->foodLeft > 0) {
                uint8_t taken = 0;
                for (int k = 0; k < MAX_UNITS; k++) {
                    if (g->units[k].active && &g->units[k] != u && g->units[k].state == USTATE_GATHER &&
                        g->units[k].targetEntity == 2000 + i) {
                        taken = 1; break;
                    }
                }
                if (taken) continue;
                int d = (b->tx - ux) * (b->tx - ux) + (b->ty - uy) * (b->ty - uy);
                if (d < bestFD) { bestFD = d; bestF = i; }
            }
        }
        if (bestF >= 0) {
            u->state = USTATE_GATHER;
            u->targetEntity = (int16_t)(2000 + bestF);
            u->targetTx = g->buildings[bestF].tx;
            u->targetTy = g->buildings[bestF].ty;
            u->targetXFp = g->buildings[bestF].tx * FP_ONE + (FP_ONE / 2);
            u->targetYFp = g->buildings[bestF].ty * FP_ONE + (FP_ONE / 2);
            return 1;
        }
        int bestA = -1, bestAD = 0x7FFFFFFF;
        for (int i = 0; i < MAX_ANIMALS; i++) {
            const Animal *an = &g->animals[i];
            if (!an->active || an->foodLeft <= 0) continue;
            int ax = an->xFp >> FP_SHIFT, ay = an->yFp >> FP_SHIFT;
            if (ax < 0 || ay < 0 || ax >= MAP_SIZE || ay >= MAP_SIZE || g->fog[ay][ax] == 0) continue;
            int d = (ax - ux) * (ax - ux) + (ay - uy) * (ay - uy);
            if (d < bestAD) { bestAD = d; bestA = i; }
        }
        if (bestA >= 0) {
            u->state = USTATE_GATHER;
            u->targetEntity = (int16_t)(3000 + bestA);
            u->targetTx = (int16_t)(g->animals[bestA].xFp >> FP_SHIFT);
            u->targetTy = (int16_t)(g->animals[bestA].yFp >> FP_SHIFT);
            u->targetXFp = g->animals[bestA].xFp;
            u->targetYFp = g->animals[bestA].yFp;
            return 1;
        }
    }
    uint8_t matchTile = (wantCarry == 0) ? TILE_FOREST : (wantCarry == 1 ? TILE_BERRY : (wantCarry == 2 ? TILE_GOLD : TILE_STONE));
    int bestX = -1, bestY = -1, bestD = 0x7FFFFFFF;
    for (int y = 2; y < MAP_SIZE - 2; y++) {
        for (int x = 2; x < MAP_SIZE - 2; x++) {
            if (g->tiles[y][x] == matchTile && g->resLeft[y][x] > 0 && g->fog[y][x] > 0) {
                int d = (x - ux) * (x - ux) + (y - uy) * (y - uy);
                if (d < bestD) { bestD = d; bestX = x; bestY = y; }
            }
        }
    }
    if (bestX >= 0) {
        u->state = USTATE_GATHER;
        u->targetEntity = -1;
        u->targetTx = (int16_t)bestX;
        u->targetTy = (int16_t)bestY;
        u->targetXFp = bestX * FP_ONE + (FP_ONE / 2);
        u->targetYFp = bestY * FP_ONE + (FP_ONE / 2);
        return 1;
    }
    if (wantCarry == 1 && try_auto_farm_for_villager(g, u)) {
        return 1;
    }
    return 0;
}

static void apply_eco_preset_now(GameState *g, uint8_t owner, uint8_t forceReassignAll) {
    if (g->ecoPreset == ECO_MANUAL) return;
    static const uint8_t PRESET_W[ECO_COUNT][4] = {
        {0, 0, 0, 0},     // ECO_MANUAL
        {30, 35, 20, 15}, // ECO_BALANCED
        {50, 0, 50, 0},   // ECO_WOOD_GOLD (50% madera / 50% oro)
        {50, 50, 0, 0},   // ECO_FOOD_WOOD
        {0, 55, 45, 0},   // ECO_FOOD_GOLD
        {0, 0, 50, 50},   // ECO_STONE_GOLD
        {50, 25, 25, 0},  // ECO_NAVAL
        {0, 100, 0, 0},   // ECO_FOOD_ONLY
        {100, 0, 0, 0},   // ECO_WOOD_ONLY
        {50, 0, 0, 50}    // ECO_BUILD
    };
    const uint8_t *w = PRESET_W[g->ecoPreset % ECO_COUNT];
    int counts[4] = {0, 0, 0, 0};
    int totalAssigned = 0;

    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (!u->active || u->owner != owner || u->type != UNIT_VILLAGER) continue;
        if (forceReassignAll && (u->state == USTATE_GATHER || u->state == USTATE_IDLE)) {
            u->state = USTATE_IDLE;
            u->targetEntity = -1;
        } else if (u->state == USTATE_GATHER) {
            uint8_t c = u->carryType;
            if (u->targetEntity >= 2000) c = 1;
            else if (u->targetTy >= 0 && u->targetTy < MAP_SIZE && u->targetTx >= 0 && u->targetTx < MAP_SIZE) {
                uint8_t tl = g->tiles[u->targetTy][u->targetTx];
                if (tl == TILE_FOREST) c = 0;
                else if (tl == TILE_BERRY) c = 1;
                else if (tl == TILE_GOLD) c = 2;
                else if (tl == TILE_STONE) c = 3;
            }
            counts[c & 3]++;
            totalAssigned++;
        }
    }

    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (!u->active || u->owner != owner || u->type != UNIT_VILLAGER || u->state != USTATE_IDLE) continue;

        if (g->ecoPreset == ECO_BUILD) {
            int bHit = -1;
            for (int b = 0; b < MAX_BUILDINGS; b++) {
                if (g->buildings[b].active && g->buildings[b].owner == owner && !g->buildings[b].built) {
                    bHit = b; break;
                }
            }
            if (bHit >= 0) {
                int sz = BLD_STATS[g->buildings[bHit].type].size;
                u->state = USTATE_BUILD;
                u->targetEntity = (int16_t)bHit;
                u->targetXFp = g->buildings[bHit].tx * FP_ONE + ((sz * FP_ONE) >> 1);
                u->targetYFp = g->buildings[bHit].ty * FP_ONE + ((sz * FP_ONE) >> 1);
                continue;
            }
        }

        int bestC = 0, bestDef = -0x7FFFFFFF;
        int tot = totalAssigned + 1;
        for (int c = 0; c < 4; c++) {
            if (w[c] == 0) continue;
            int deficit = (int)w[c] * tot - counts[c] * 100;
            if (deficit > bestDef) { bestDef = deficit; bestC = c; }
        }
        uint8_t ok = assign_villager_to_res(g, u, (uint8_t)bestC);
        if (!ok) {
            const uint8_t fb[4] = {1, 0, 2, 3};
            for (int k = 0; k < 4 && !ok; k++) {
                if (fb[k] != bestC) {
                    ok = assign_villager_to_res(g, u, fb[k]);
                    if (ok) bestC = fb[k];
                }
            }
        }
        if (ok) {
            counts[bestC]++;
            totalAssigned++;
        }
    }
}

static void step_auto_explore(GameState *g) {
    if (!g->autoExplore) return;
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (!u->active || u->owner != g->localFaction || u->type != UNIT_SCOUT || u->state != USTATE_IDLE) continue;
        int bestX = -1, bestY = -1;
        for (int tries = 0; tries < 28; tries++) {
            int rx = 3 + (int)(nextRand() % (MAP_SIZE - 6));
            int ry = 3 + (int)(nextRand() % (MAP_SIZE - 6));
            uint8_t t = g->tiles[ry][rx];
            if (t == TILE_WATER || t == TILE_ROCK) continue;
            if (g->fog[ry][rx] == 0) { bestX = rx; bestY = ry; break; }
            if (bestX < 0) { bestX = rx; bestY = ry; }
        }
        if (bestX >= 0) {
            u->state = USTATE_MOVE;
            u->targetEntity = -1;
            u->targetXFp = bestX * FP_ONE + (FP_ONE / 2);
            u->targetYFp = bestY * FP_ONE + (FP_ONE / 2);
        }
    }
}

static void queue_special_for(GameState *g, uint8_t actor, int bIdx, int code) {
    if (bIdx < 0 || bIdx >= MAX_BUILDINGS || !g->buildings[bIdx].active) return;
    Building *b = &g->buildings[bIdx];
    if (b->owner != actor) return;
    if (code == 103) {
        toggle_tc_bell(g, actor, bIdx);
        return;
    } else if (code == 104) {
        trigger_tc_emergency(g, actor, bIdx);
        return;
    }
    if (b->queueType >= 0) return;
    FactionState *f = &g->factions[b->owner];

    if (code == 100) {
        if (f->age >= AGE_IMPERIAL) return;
        int foodNeed = 0, goldNeed = 0, haveB = 0, needB = 0;
        uint8_t okAge = game_can_advance_age(g, b->owner, &foodNeed, &goldNeed, &haveB, &needB);
        if (haveB < needB) {
            if (actor == g->localFaction) game_set_status(g, "FALTAN 2 EDIF. EDAD!");
            return;
        }
        if (!okAge || f->food < foodNeed || f->gold < goldNeed) {
            if (actor == g->localFaction) game_set_status(g, "FALTA COMIDA/ORO");
            return;
        }
        f->food -= foodNeed;
        f->gold -= goldNeed;
        b->queueType = 100;
        b->queueTimer = 280;
        if (actor == g->localFaction) game_set_status(g, "AVANZANDO EDAD!");
    } else if (code == 101 || code == 102) {
        int curLvl = (code == 101) ? f->atkUpgrade : f->armUpgrade;
        if (curLvl >= 3) {
            if (actor == g->localFaction) game_set_status(g, "MEJORA AL MAXIMO!");
            return;
        }
        if (curLvl >= (int)f->age) {
            if (actor == g->localFaction) game_set_status(g, "SUBE EDAD P/ MEJORA");
            return;
        }
        if (f->food < 150 || f->gold < 100) {
            if (actor == g->localFaction) game_set_status(g, "FALTA COMIDA/ORO");
            return;
        }
        f->food -= 150;
        f->gold -= 100;
        b->queueType = (int16_t)code;
        b->queueTimer = 200;
        if (actor == g->localFaction) game_set_status(g, code == 101 ? "FORJANDO +ATAQ" : "FORJANDO +ARMA");
    }
}

static void issue_order_for(GameState *g, uint8_t actor, int32_t txFp, int32_t tyFp,
                            const uint8_t *unitList, int unitCount, uint8_t forceAttack) {
    int tx = txFp >> FP_SHIFT, ty = tyFp >> FP_SHIFT;
    if (tx < 0) tx = 0;
    if (ty < 0) ty = 0;
    if (tx >= MAP_SIZE) tx = MAP_SIZE - 1;
    if (ty >= MAP_SIZE) ty = MAP_SIZE - 1;

    int enemyUnit = -1;
    for (int i = 0; i < MAX_UNITS; i++) {
        if (g->units[i].active && g->units[i].owner != actor &&
            !(g->units[i].state == USTATE_GARRISON && g->units[i].targetEntity >= 1000)) {
            if (distSqFp(txFp, tyFp, g->units[i].xFp, g->units[i].yFp) < (24 * 24)) {
                enemyUnit = i;
                break;
            }
        }
    }

    int targetAnimal = -1;
    for (int i = 0; i < MAX_ANIMALS; i++) {
        if (g->animals[i].active && g->animals[i].foodLeft > 0) {
            if (distSqFp(txFp, tyFp, g->animals[i].xFp, g->animals[i].yFp) < (26 * 26)) {
                targetAnimal = i;
                break;
            }
        }
    }

    int targetBld = -1;
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (g->buildings[i].active) {
            int sz = BLD_STATS[g->buildings[i].type].size;
            if (tx >= g->buildings[i].tx && tx < g->buildings[i].tx + sz &&
                ty >= g->buildings[i].ty && ty < g->buildings[i].ty + sz) {
                targetBld = i;
                break;
            }
        }
    }

    uint8_t tile = g->tiles[ty][tx];
    uint8_t isRes = (tile == TILE_FOREST || tile == TILE_BERRY || tile == TILE_GOLD || tile == TILE_STONE);
    int movedAny = 0;
    int huntedAny = 0;

    for (int idx = 0; idx < unitCount; idx++) {
        int ui = unitList[idx];
        if (ui < 0 || ui >= MAX_UNITS) continue;
        Unit *u = &g->units[ui];
        if (!u->active || u->owner != actor) continue;
        if (u->state == USTATE_GARRISON && u->targetEntity >= 1000) continue;
        movedAny = 1;
        if (enemyUnit >= 0) {
            u->state = USTATE_ATTACK;
            u->targetEntity = (int16_t)enemyUnit;
        } else if (targetBld >= 0 && g->buildings[targetBld].owner != actor) {
            u->state = USTATE_ATTACK;
            u->targetEntity = (int16_t)(1000 + targetBld);
        } else if (u->type == UNIT_VILLAGER && targetBld >= 0 &&
                   g->buildings[targetBld].owner == actor && !g->buildings[targetBld].built) {
            int bsz = BLD_STATS[g->buildings[targetBld].type].size;
            u->state = USTATE_BUILD;
            u->targetEntity = (int16_t)targetBld;
            u->targetXFp = g->buildings[targetBld].tx * FP_ONE + ((bsz * FP_ONE) >> 1);
            u->targetYFp = g->buildings[targetBld].ty * FP_ONE + ((bsz * FP_ONE) >> 1);
        } else if (u->type == UNIT_VILLAGER && targetBld >= 0 &&
                   g->buildings[targetBld].owner == actor && g->buildings[targetBld].built &&
                   g->buildings[targetBld].type == BLD_FARM && g->buildings[targetBld].foodLeft > 0) {
            u->state = USTATE_GATHER;
            u->targetTx = g->buildings[targetBld].tx;
            u->targetTy = g->buildings[targetBld].ty;
            u->targetEntity = (int16_t)(2000 + targetBld);
            u->targetXFp = g->buildings[targetBld].tx * FP_ONE + (FP_ONE / 2);
            u->targetYFp = g->buildings[targetBld].ty * FP_ONE + (FP_ONE / 2);
        } else if (u->type == UNIT_VILLAGER && targetAnimal >= 0) {
            u->state = USTATE_GATHER;
            u->targetEntity = (int16_t)(3000 + targetAnimal);
            u->targetTx = (int16_t)(g->animals[targetAnimal].xFp >> FP_SHIFT);
            u->targetTy = (int16_t)(g->animals[targetAnimal].yFp >> FP_SHIFT);
            u->targetXFp = g->animals[targetAnimal].xFp;
            u->targetYFp = g->animals[targetAnimal].yFp;
            huntedAny = 1;
        } else if (u->type == UNIT_VILLAGER && isRes && g->resLeft[ty][tx] > 0) {
            u->state = USTATE_GATHER;
            u->targetEntity = -1;
            u->targetTx = (int16_t)tx;
            u->targetTy = (int16_t)ty;
            u->targetXFp = tx * FP_ONE + (FP_ONE / 2);
            u->targetYFp = ty * FP_ONE + (FP_ONE / 2);
        } else {
            (void)forceAttack;
            u->state = USTATE_MOVE;
            u->targetXFp = txFp;
            u->targetYFp = tyFp;
            u->targetEntity = -1;
        }
    }

    if (movedAny && actor == g->localFaction) {
        g->pingXFp = txFp;
        g->pingYFp = tyFp;
        g->pingTimer = 28;
        music_play_sfx(SFX_ORDER);
        if (huntedAny && targetAnimal >= 0 && g->animalSfxCd == 0) {
            music_play_sfx((SfxId)(SFX_SHEEP + g->animals[targetAnimal].type));
            g->animalSfxCd = 90;
        }
        game_set_status(g, enemyUnit >= 0 ? "ATACANDO!" :
                           huntedAny ? "CAZANDO!" :
                           ((targetBld >= 0 && g->buildings[targetBld].type == BLD_FARM) || isRes) ? "RECOLECTANDO" : "EN MARCHA");
    }
}

uint8_t game_can_place_building(const GameState *g, BuildingType bt, int tx, int ty) {
    if (bt < 0 || bt >= BLD_TYPE_COUNT) return 0;
    int sz = BLD_STATS[bt].size;
    if (tx < 1 || ty < 1 || tx + sz > MAP_SIZE - 1 || ty + sz > MAP_SIZE - 1) return 0;

    uint8_t hasWater = 0;
    for (int dy = 0; dy < sz; dy++) {
        for (int dx = 0; dx < sz; dx++) {
            int cx = tx + dx, cy = ty + dy;
            if (g->fog[cy][cx] == 0) return 0;
            uint8_t t = g->tiles[cy][cx];
            if (t == TILE_WATER) hasWater = 1;
            else if (!BLD_STATS[bt].nearWater &&
                     t != TILE_GRASS && t != TILE_DIRT && t != TILE_SAND && t != TILE_SNOW) {
                return 0;
            }
        }
    }
    if (BLD_STATS[bt].nearWater) {
        if (!hasWater) {
            for (int dy = -1; dy <= sz && !hasWater; dy++) {
                for (int dx = -1; dx <= sz && !hasWater; dx++) {
                    int cx = tx + dx, cy = ty + dy;
                    if (cx >= 0 && cy >= 0 && cx < MAP_SIZE && cy < MAP_SIZE &&
                        g->tiles[cy][cx] == TILE_WATER) hasWater = 1;
                }
            }
        }
        if (!hasWater) return 0;
    } else if (hasWater) {
        return 0;
    }

    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (!g->buildings[i].active) continue;
        int bsz = BLD_STATS[g->buildings[i].type].size;
        if (tx < g->buildings[i].tx + bsz && tx + sz > g->buildings[i].tx &&
            ty < g->buildings[i].ty + bsz && ty + sz > g->buildings[i].ty) {
            return 0;
        }
    }
    return 1;
}

static void place_build_for(GameState *g, uint8_t actor, BuildingType bt, int tx, int ty,
                            const uint8_t *unitList, int unitCount) {
    FactionState *f = &g->factions[actor];
    if ((uint8_t)f->age < game_building_min_age(bt)) {
        if (actor == g->localFaction) game_set_status(g, "EDAD INSUFICIENTE!");
        return;
    }
    if (!game_can_place_building(g, bt, tx, ty)) {
        if (actor == g->localFaction) game_set_status(g, "TERRENO INVALIDO");
        return;
    }
    if (f->wood < BLD_STATS[bt].costWood || f->stone < BLD_STATS[bt].costStone) {
        if (actor == g->localFaction) game_set_status(g, "FALTAN RECURSOS");
        return;
    }
    f->wood -= BLD_STATS[bt].costWood;
    f->stone -= BLD_STATS[bt].costStone;
    int bIdx = spawn_building(g, actor, bt, tx, ty, 0);
    if (bIdx >= 0) {
        int bsz = BLD_STATS[bt].size;
        for (int idx = 0; idx < unitCount; idx++) {
            int ui = unitList[idx];
            if (ui >= 0 && ui < MAX_UNITS && g->units[ui].active &&
                g->units[ui].owner == actor && g->units[ui].type == UNIT_VILLAGER &&
                !(g->units[ui].state == USTATE_GARRISON && g->units[ui].targetEntity >= 1000)) {
                g->units[ui].state = USTATE_BUILD;
                g->units[ui].targetEntity = (int16_t)bIdx;
                g->units[ui].targetXFp = tx * FP_ONE + ((bsz * FP_ONE) >> 1);
                g->units[ui].targetYFp = ty * FP_ONE + ((bsz * FP_ONE) >> 1);
            }
        }
        if (actor == g->localFaction) {
            music_play_sfx(SFX_ORDER);
            game_set_status(g, "CONSTRUYENDO!");
        }
    }
}

static int gather_selected_units(const GameState *g, uint8_t *outList) {
    int cnt = 0;
    for (int i = 0; i < MAX_UNITS && cnt < EMP_MAX_CMD_UNITS; i++) {
        if (g->units[i].active && g->units[i].owner == g->localFaction && g->units[i].selected &&
            !(g->units[i].state == USTATE_GARRISON && g->units[i].targetEntity >= 1000)) {
            outList[cnt++] = (uint8_t)i;
        }
    }
    return cnt;
}

static void dispatch_order_local(GameState *g, int32_t txFp, int32_t tyFp, uint8_t forceAttack) {
    uint8_t list[EMP_MAX_CMD_UNITS];
    int cnt = gather_selected_units(g, list);
    if (cnt == 0) return;

    if (g->lan.state == LAN_PLAYING && !g->lan.isHost) {
        NetCmdPacket cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.hdr.magic = 0x53444D45u;
        cmd.hdr.type = 4;
        cmd.cmdType = CMD_ORDER;
        cmd.forceAttack = forceAttack;
        cmd.unitCount = (uint8_t)cnt;
        cmd.txFp = txFp;
        cmd.tyFp = tyFp;
        memcpy(cmd.unitIdx, list, (size_t)cnt);
        lan_send_cmd(&g->lan, &cmd);
        music_play_sfx(SFX_ORDER);
        g->pingXFp = txFp;
        g->pingYFp = tyFp;
        g->pingTimer = 28;
    } else {
        issue_order_for(g, g->localFaction, txFp, tyFp, list, cnt, forceAttack);
    }
}

static void dispatch_build_local(GameState *g, BuildingType bt, int tx, int ty) {
    uint8_t list[EMP_MAX_CMD_UNITS];
    int cnt = gather_selected_units(g, list);
    if (g->lan.state == LAN_PLAYING && !g->lan.isHost) {
        NetCmdPacket cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.hdr.magic = 0x53444D45u;
        cmd.hdr.type = 4;
        cmd.cmdType = CMD_BUILD;
        cmd.param1 = (uint8_t)bt;
        cmd.txFp = tx;
        cmd.tyFp = ty;
        cmd.unitCount = (uint8_t)cnt;
        memcpy(cmd.unitIdx, list, (size_t)cnt);
        lan_send_cmd(&g->lan, &cmd);
    } else {
        place_build_for(g, g->localFaction, bt, tx, ty, list, cnt);
    }
}

static void dispatch_queue_unit_local(GameState *g, int bIdx, UnitType ut) {
    if (g->lan.state == LAN_PLAYING && !g->lan.isHost) {
        NetCmdPacket cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.hdr.magic = 0x53444D45u;
        cmd.hdr.type = 4;
        cmd.cmdType = CMD_QUEUE_UNIT;
        cmd.param1 = (uint8_t)bIdx;
        cmd.forceAttack = (uint8_t)ut;
        lan_send_cmd(&g->lan, &cmd);
    } else {
        queue_unit_for(g, g->localFaction, bIdx, ut);
    }
}

static void dispatch_queue_special_local(GameState *g, int bIdx, int code) {
    if (g->lan.state == LAN_PLAYING && !g->lan.isHost) {
        NetCmdPacket cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.hdr.magic = 0x53444D45u;
        cmd.hdr.type = 4;
        cmd.cmdType = CMD_QUEUE_AGE;
        cmd.param1 = (uint8_t)bIdx;
        cmd.forceAttack = (uint8_t)code;
        lan_send_cmd(&g->lan, &cmd);
    } else {
        queue_special_for(g, g->localFaction, bIdx, code);
    }
}

void game_apply_remote_cmd(GameState *g, uint8_t faction, const NetCmdPacket *cmd) {
    if (cmd->cmdType == CMD_ORDER) {
        int cnt = cmd->unitCount > EMP_MAX_CMD_UNITS ? EMP_MAX_CMD_UNITS : cmd->unitCount;
        issue_order_for(g, faction, cmd->txFp, cmd->tyFp, cmd->unitIdx, cnt, cmd->forceAttack);
    } else if (cmd->cmdType == CMD_BUILD) {
        int cnt = cmd->unitCount > EMP_MAX_CMD_UNITS ? EMP_MAX_CMD_UNITS : cmd->unitCount;
        place_build_for(g, faction, (BuildingType)(cmd->param1 % BLD_TYPE_COUNT), (int)cmd->txFp, (int)cmd->tyFp, cmd->unitIdx, cnt);
    } else if (cmd->cmdType == CMD_QUEUE_UNIT) {
        queue_unit_for(g, faction, (int)cmd->param1, (UnitType)(cmd->forceAttack % UNIT_TYPE_COUNT));
    } else if (cmd->cmdType == CMD_QUEUE_AGE) {
        queue_special_for(g, faction, (int)cmd->param1, (int)cmd->forceAttack);
    }
}

static void update_hover_label(GameState *g) {
    g->hoverMsg[0] = '\0';
    int32_t txFp, tyFp;
    game_screen_to_tile(g, g->cursorX, g->cursorY, &txFp, &tyFp);
    int tx = txFp >> FP_SHIFT, ty = tyFp >> FP_SHIFT;

    for (int i = 0; i < MAX_UNITS; i++) {
        if (g->units[i].active &&
            !(g->units[i].state == USTATE_GARRISON && g->units[i].targetEntity >= 1000) &&
            distSqFp(txFp, tyFp, g->units[i].xFp, g->units[i].yFp) < 260) {
            snprintf(g->hoverMsg, sizeof(g->hoverMsg), "%s", UNIT_STATS[g->units[i].type].name);
            return;
        }
    }
    for (int i = 0; i < MAX_ANIMALS; i++) {
        if (g->animals[i].active && g->animals[i].foodLeft > 0 &&
            distSqFp(txFp, tyFp, g->animals[i].xFp, g->animals[i].yFp) < 260) {
            snprintf(g->hoverMsg, sizeof(g->hoverMsg), "%s:%d",
                     animal_name(g->animals[i].type), (int)g->animals[i].foodLeft);
            return;
        }
    }
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (g->buildings[i].active) {
            int sz = BLD_STATS[g->buildings[i].type].size;
            if (tx >= g->buildings[i].tx && tx < g->buildings[i].tx + sz &&
                ty >= g->buildings[i].ty && ty < g->buildings[i].ty + sz) {
                if (g->buildings[i].type == BLD_FARM && g->buildings[i].built) {
                    snprintf(g->hoverMsg, sizeof(g->hoverMsg), "GRANJA:%d", (int)g->buildings[i].foodLeft);
                } else {
                    snprintf(g->hoverMsg, sizeof(g->hoverMsg), "%s", BLD_STATS[g->buildings[i].type].name);
                }
                return;
            }
        }
    }
    if (tx >= 0 && tx < MAP_SIZE && ty >= 0 && ty < MAP_SIZE && g->fog[ty][tx] > 0) {
        uint8_t t = g->tiles[ty][tx];
        int rem = (int)g->resLeft[ty][tx];
        if (t == TILE_FOREST) snprintf(g->hoverMsg, sizeof(g->hoverMsg), "MADERA:%d", rem);
        else if (t == TILE_BERRY) snprintf(g->hoverMsg, sizeof(g->hoverMsg), "BAYAS:%d", rem);
        else if (t == TILE_GOLD) snprintf(g->hoverMsg, sizeof(g->hoverMsg), "ORO:%d", rem);
        else if (t == TILE_STONE) snprintf(g->hoverMsg, sizeof(g->hoverMsg), "PIEDRA:%d", rem);
        else if (t == TILE_WATER) snprintf(g->hoverMsg, sizeof(g->hoverMsg), "AGUA");
        else if (t == TILE_ROCK)  snprintf(g->hoverMsg, sizeof(g->hoverMsg), "ROCA");
        else if (t == TILE_SNOW)  snprintf(g->hoverMsg, sizeof(g->hoverMsg), "NIEVE");
    }
}

static int ai_try_place_near_tc(GameState *g, uint8_t owner, int tcIdx, BuildingType bt) {
    FactionState *f = &g->factions[owner];
    if ((uint8_t)f->age < game_building_min_age(bt)) return -1;
    if (f->wood < BLD_STATS[bt].costWood || f->stone < BLD_STATS[bt].costStone) return -1;
    int tcx = g->buildings[tcIdx].tx, tcy = g->buildings[tcIdx].ty;
    int sz = BLD_STATS[bt].size;
    for (int tries = 0; tries < 24; tries++) {
        int bx = tcx + (int)(nextRand() % 11) - 5;
        int by = tcy + (int)(nextRand() % 11) - 5;
        if (bx < 2 || by < 2 || bx + sz >= MAP_SIZE - 2 || by + sz >= MAP_SIZE - 2) continue;
        uint8_t ok = 1;
        for (int dy = 0; dy < sz && ok; dy++) {
            for (int dx = 0; dx < sz && ok; dx++) {
                uint8_t t = g->tiles[by + dy][bx + dx];
                if (t != TILE_GRASS && t != TILE_SAND && t != TILE_SNOW && t != TILE_DIRT) ok = 0;
            }
        }
        for (int i = 0; i < MAX_BUILDINGS && ok; i++) {
            if (!g->buildings[i].active) continue;
            int bsz = BLD_STATS[g->buildings[i].type].size;
            if (bx < g->buildings[i].tx + bsz && bx + sz > g->buildings[i].tx &&
                by < g->buildings[i].ty + bsz && by + sz > g->buildings[i].ty) ok = 0;
        }
        if (ok) {
            f->wood -= BLD_STATS[bt].costWood;
            f->stone -= BLD_STATS[bt].costStone;
            return spawn_building(g, owner, bt, bx, by, 1);
        }
    }
    return -1;
}

static void step_ai(GameState *g, uint8_t owner) {
    FactionState *f = &g->factions[owner];
    f->aiTimer++;
    int interval = (g->difficulty == DIFF_HARD) ? 55 :
                   (g->difficulty == DIFF_EASY ? 130 :
                   (g->difficulty == DIFF_PEACEFUL ? 120 : 88));
    if (f->aiTimer < interval) return;
    f->aiTimer = 0;

    int tcIdx = find_nearest_tc(g, owner, MAP_SIZE * FP_ONE / 2, MAP_SIZE * FP_ONE / 2);
    if (tcIdx < 0) return;

    int vilCount = 0, milCount = 0;
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (!u->active || u->owner != owner) continue;
        if (u->type == UNIT_VILLAGER) {
            vilCount++;
            if (u->state == USTATE_IDLE) {
                int bestX = -1, bestY = -1, bestD = 0x7FFFFFFF;
                int ux = u->xFp >> FP_SHIFT, uy = u->yFp >> FP_SHIFT;
                for (int y = 2; y < MAP_SIZE - 2; y += 2) {
                    for (int x = 2; x < MAP_SIZE - 2; x += 2) {
                        uint8_t t = g->tiles[y][x];
                        if ((t == TILE_FOREST || t == TILE_BERRY || t == TILE_GOLD || t == TILE_STONE) && g->resLeft[y][x] > 0) {
                            int d = (x - ux) * (x - ux) + (y - uy) * (y - uy);
                            if (d < bestD) { bestD = d; bestX = x; bestY = y; }
                        }
                    }
                }
                if (bestX >= 0) {
                    u->state = USTATE_GATHER;
                    u->targetEntity = -1;
                    u->targetTx = (int16_t)bestX;
                    u->targetTy = (int16_t)bestY;
                    u->targetXFp = bestX * FP_ONE + FP_ONE / 2;
                    u->targetYFp = bestY * FP_ONE + FP_ONE / 2;
                }
            }
        } else {
            milCount++;
        }
    }

    if (f->pop >= f->popCap - 1 && f->wood >= 25) {
        ai_try_place_near_tc(g, owner, tcIdx, BLD_HOUSE);
    }

    int targetVils = (g->difficulty == DIFF_HARD) ? 8 : (g->difficulty == DIFF_EASY ? 5 : 6);
    if (vilCount < targetVils && g->buildings[tcIdx].queueType < 0 && f->food >= 50) {
        queue_unit_for(g, owner, tcIdx, UNIT_VILLAGER);
    }

    int barIdx = -1, rangeIdx = -1, stableIdx = -1, smithIdx = -1, millIdx = -1, castleIdx = -1;
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        const Building *b = &g->buildings[i];
        if (!b->active || b->owner != owner) continue;
        if (b->type == BLD_BARRACKS && barIdx < 0) barIdx = i;
        else if (b->type == BLD_RANGE && rangeIdx < 0) rangeIdx = i;
        else if (b->type == BLD_STABLE && stableIdx < 0) stableIdx = i;
        else if (b->type == BLD_BLACKSMITH && smithIdx < 0) smithIdx = i;
        else if (b->type == BLD_MILL && millIdx < 0) millIdx = i;
        else if (b->type == BLD_CASTLE && castleIdx < 0) castleIdx = i;
    }
    if (millIdx < 0 && f->wood >= 120) ai_try_place_near_tc(g, owner, tcIdx, BLD_MILL);
    if (barIdx < 0 && f->wood >= 175) barIdx = ai_try_place_near_tc(g, owner, tcIdx, BLD_BARRACKS);
    if (f->age >= AGE_FEUDAL) {
        if (rangeIdx < 0 && f->wood >= 175) rangeIdx = ai_try_place_near_tc(g, owner, tcIdx, BLD_RANGE);
        if (stableIdx < 0 && f->wood >= 175) stableIdx = ai_try_place_near_tc(g, owner, tcIdx, BLD_STABLE);
        if (smithIdx < 0 && f->wood >= 150) smithIdx = ai_try_place_near_tc(g, owner, tcIdx, BLD_BLACKSMITH);
    }
    if (f->age >= AGE_CASTLE && castleIdx < 0 && f->stone >= 450) {
        castleIdx = ai_try_place_near_tc(g, owner, tcIdx, BLD_CASTLE);
    }
    if (g->buildings[tcIdx].queueType < 0 &&
        game_can_advance_age(g, owner, NULL, NULL, NULL, NULL)) {
        queue_special_for(g, owner, tcIdx, 100);
    }

    if (g->difficulty == DIFF_PEACEFUL) return;

    if (barIdx >= 0 && g->buildings[barIdx].queueType < 0 && f->food >= 60 && f->gold >= 20) {
        UnitType ut = (f->age >= AGE_FEUDAL && (nextRand() & 1)) ? UNIT_SPEARMAN : UNIT_MILITIA;
        queue_unit_for(g, owner, barIdx, ut);
    }
    if (stableIdx >= 0 && g->buildings[stableIdx].queueType < 0 && f->age >= AGE_CASTLE && f->food >= 60 && f->gold >= 75) {
        queue_unit_for(g, owner, stableIdx, UNIT_KNIGHT);
    }
    if (rangeIdx >= 0 && g->buildings[rangeIdx].queueType < 0 && f->age >= AGE_FEUDAL && f->wood >= 25 && f->gold >= 45) {
        queue_unit_for(g, owner, rangeIdx, UNIT_ARCHER);
    }

    int waveSize = (g->difficulty == DIFF_EASY ? 6 : (g->difficulty == DIFF_HARD ? 3 : 4)) + f->aiWave;
    if (milCount >= waveSize) {
        int ptIdx = find_nearest_tc(g, FACTION_PLAYER, g->buildings[tcIdx].tx * FP_ONE, g->buildings[tcIdx].ty * FP_ONE);
        if (ptIdx >= 0) {
            f->aiWave++;
            for (int i = 0; i < MAX_UNITS; i++) {
                if (g->units[i].active && g->units[i].owner == owner && unit_is_military(g->units[i].type)) {
                    g->units[i].state = USTATE_ATTACK;
                    g->units[i].targetEntity = (int16_t)(1000 + ptIdx);
                }
            }
        }
    }
}

#define SAVE_MAGIC 0x56534D45u
#define SAVE_VERSION 3u
#define SAVE_PATH_COUNT 3

typedef struct __attribute__((packed)) {
    uint8_t civ;
    uint8_t age;
    uint8_t pad[2];
    int32_t wood;
    int32_t food;
    int32_t gold;
    int32_t stone;
    int32_t pop;
    int32_t popCap;
    int32_t kills;
    int32_t atkUpgrade;
    int32_t armUpgrade;
    int32_t aiTimer;
    int32_t aiWave;
} SaveFaction;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t version;
    uint32_t dataSize;
    uint8_t rivalCount;
    uint8_t localFaction;
    uint8_t difficulty;
    uint8_t menuCiv;
    uint8_t aiCiv[3];
    uint8_t touchActionMode;
    uint8_t mapType;
    uint8_t activeBiome;
    uint8_t reserved[2];
    uint32_t mapSeed;
    int32_t camX;
    int32_t camY;
    int32_t frameCount;
    uint8_t tiles[MAP_SIZE][MAP_SIZE];
    uint16_t resLeft[MAP_SIZE][MAP_SIZE];
    uint8_t fog[MAP_SIZE][MAP_SIZE];
    SaveFaction factions[3];
    Unit units[MAX_UNITS];
    Building buildings[MAX_BUILDINGS];
    Projectile proj[MAX_PROJ];
    Animal animals[MAX_ANIMALS];
} SaveFileV3;

static const char *SAVE_PATHS[SAVE_PATH_COUNT] = {
    "sdmc:/EMPDS/save.bin",
    "EMPDS/save.bin",
    "/EMPDS/save.bin"
};

static int write_all_chunks(FILE *f, const void *buf, size_t totalBytes) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t written = 0;
    while (written < totalBytes) {
        size_t chunk = totalBytes - written;
        if (chunk > 4096) chunk = 4096;
        size_t w = fwrite(p + written, 1, chunk, f);
        if (w == 0) return 0;
        written += w;
    }
    return (fflush(f) == 0) ? 1 : 0;
}

static int read_all_chunks(FILE *f, void *buf, size_t totalBytes) {
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    while (got < totalBytes) {
        size_t chunk = totalBytes - got;
        if (chunk > 4096) chunk = 4096;
        size_t r = fread(p + got, 1, chunk, f);
        if (r == 0) return 0;
        got += r;
    }
    return 1;
}

static int file_matches_save_v3(FILE *f) {
    if (fseek(f, 0, SEEK_END) != 0) return 0;
    long sz = ftell(f);
    if (sz != (long)sizeof(SaveFileV3)) return 0;
    if (fseek(f, 0, SEEK_SET) != 0) return 0;
    uint32_t hdr[3] = {0, 0, 0};
    if (fread(hdr, sizeof(uint32_t), 3, f) != 3) return 0;
    return (hdr[0] == SAVE_MAGIC && hdr[1] == SAVE_VERSION && hdr[2] == (uint32_t)sizeof(SaveFileV3)) ? 1 : 0;
}

uint8_t game_check_save_exists(void) {
    for (int i = 0; i < SAVE_PATH_COUNT; i++) {
        FILE *f = fopen(SAVE_PATHS[i], "rb");
        if (f) {
            int ok = file_matches_save_v3(f);
            fclose(f);
            if (ok) return 1;
        }
    }
    return 0;
}

uint8_t game_save_sd(GameState *g) {
    SaveFileV3 *sv = (SaveFileV3 *)calloc(1, sizeof(SaveFileV3));
    if (!sv) {
        game_set_status(g, "SIN MEMORIA SAVE");
        return 0;
    }

    mkdir("sdmc:/EMPDS", 0777);
    mkdir("EMPDS", 0777);
    mkdir("/EMPDS", 0777);

    sv->magic = SAVE_MAGIC;
    sv->version = SAVE_VERSION;
    sv->dataSize = (uint32_t)sizeof(SaveFileV3);
    sv->rivalCount = g->rivalCount;
    sv->localFaction = g->localFaction;
    sv->difficulty = (uint8_t)g->difficulty;
    sv->menuCiv = (uint8_t)g->menuCiv;
    for (int f = 0; f < 3; f++) sv->aiCiv[f] = (uint8_t)g->aiCiv[f];
    sv->touchActionMode = g->touchActionMode;
    sv->mapType = (uint8_t)g->menuMap;
    sv->activeBiome = (uint8_t)g->activeBiome;
    sv->reserved[0] = (uint8_t)((g->ecoPreset & 0x0Fu) | ((g->milStance & 1u) << 4) |
                                ((g->autoFarms ? 0u : 1u) << 5) | ((g->autoExplore & 1u) << 6));
    sv->reserved[1] = (uint8_t)(0x80u | (g->zoomLevel & 3u));
    sv->mapSeed = g->mapSeed;
    sv->camX = (int32_t)g->camX;
    sv->camY = (int32_t)g->camY;
    sv->frameCount = g->frameCount;
    memcpy(sv->tiles, g->tiles, sizeof(sv->tiles));
    memcpy(sv->resLeft, g->resLeft, sizeof(sv->resLeft));
    memcpy(sv->fog, g->fog, sizeof(sv->fog));
    for (int f = 0; f < 3; f++) {
        sv->factions[f].civ = (uint8_t)g->factions[f].civ;
        sv->factions[f].age = (uint8_t)g->factions[f].age;
        sv->factions[f].wood = (int32_t)g->factions[f].wood;
        sv->factions[f].food = (int32_t)g->factions[f].food;
        sv->factions[f].gold = (int32_t)g->factions[f].gold;
        sv->factions[f].stone = (int32_t)g->factions[f].stone;
        sv->factions[f].pop = (int32_t)g->factions[f].pop;
        sv->factions[f].popCap = (int32_t)g->factions[f].popCap;
        sv->factions[f].kills = (int32_t)g->factions[f].kills;
        sv->factions[f].atkUpgrade = (int32_t)g->factions[f].atkUpgrade;
        sv->factions[f].armUpgrade = (int32_t)g->factions[f].armUpgrade;
        sv->factions[f].aiTimer = (int32_t)g->factions[f].aiTimer;
        sv->factions[f].aiWave = (int32_t)g->factions[f].aiWave;
    }
    memcpy(sv->units, g->units, sizeof(sv->units));
    memcpy(sv->buildings, g->buildings, sizeof(sv->buildings));
    memcpy(sv->proj, g->proj, sizeof(sv->proj));
    memcpy(sv->animals, g->animals, sizeof(sv->animals));

    for (int i = 0; i < SAVE_PATH_COUNT; i++) {
        FILE *f = fopen(SAVE_PATHS[i], "wb");
        if (!f) continue;
        int ok = write_all_chunks(f, sv, sizeof(SaveFileV3));
        fclose(f);
        if (ok) {
            FILE *vf = fopen(SAVE_PATHS[i], "rb");
            if (vf) {
                int vok = file_matches_save_v3(vf);
                fclose(vf);
                if (vok) {
                    free(sv);
                    g->hasSaveFile = 1;
                    game_set_status(g, "PARTIDA GUARDADA!");
                    g->statusTimer = 180;
                    return 1;
                }
            }
        }
    }

    free(sv);
    game_set_status(g, "ERROR AL GUARDAR SD");
    return 0;
}

uint8_t game_load_sd(GameState *g) {
    SaveFileV3 *sv = (SaveFileV3 *)calloc(1, sizeof(SaveFileV3));
    if (!sv) {
        game_set_status(g, "SIN MEMORIA CARGA");
        return 0;
    }

    int loadedOk = 0, foundAny = 0;
    for (int i = 0; i < SAVE_PATH_COUNT; i++) {
        FILE *f = fopen(SAVE_PATHS[i], "rb");
        if (!f) continue;
        foundAny = 1;
        if (!file_matches_save_v3(f)) {
            fclose(f);
            continue;
        }
        fseek(f, 0, SEEK_SET);
        int ok = read_all_chunks(f, sv, sizeof(SaveFileV3));
        fclose(f);
        if (ok && sv->magic == SAVE_MAGIC && sv->version == SAVE_VERSION &&
            sv->dataSize == (uint32_t)sizeof(SaveFileV3)) {
            loadedOk = 1;
            break;
        }
    }

    if (!loadedOk) {
        free(sv);
        game_set_status(g, foundAny ? "ARCHIVO INVALIDO" : "NO HAY PARTIDA SD");
        return 0;
    }

    lan_close(&g->lan);
    uint8_t isNew = g->isNew3ds;
    uint8_t onBot = g->gameOnBottom;
    uint8_t savedZoom = (!g->stateInited || g->zoomLevel > 2) ? 1 : g->zoomLevel;
    memset(g, 0, sizeof(GameState));
    g->stateInited = 1;
    g->isNew3ds = isNew;
    g->gameOnBottom = onBot;
    g->zoomLevel = (sv->reserved[1] & 0x80u) ? (uint8_t)((sv->reserved[1] & 3u) % 3u) : savedZoom;
    g->introDone = 1;
    g->screen = SCREEN_GAME;
    g->hasSaveFile = 1;
    g->inMenu = 0;
    g->paused = 0;
    g->buildPlaceType = -1;
    g->selectedBuilding = -1;
    g->cursorX = game_view_w(g) >> 1;
    g->cursorY = game_view_h(g) >> 1;

    g->rivalCount = sv->rivalCount <= 2 ? sv->rivalCount : 1;
    g->localFaction = sv->localFaction < 3 ? sv->localFaction : FACTION_PLAYER;
    g->difficulty = (DifficultyId)(sv->difficulty % DIFF_COUNT);
    g->menuCiv = (CivId)(sv->menuCiv % CIV_COUNT);
    for (int f = 0; f < 3; f++) g->aiCiv[f] = (CivId)(sv->aiCiv[f] % CIV_COUNT);
    g->menuMap = (MapType)(sv->mapType % MAP_COUNT);
    g->activeBiome = (MapBiome)(sv->activeBiome % BIOME_COUNT);
    g->menuBiome = g->activeBiome;
    g->mapSeed = sv->mapSeed ? sv->mapSeed : 0x2468ACE1u;
    g->touchActionMode = sv->touchActionMode ? 1 : 0;
    g->ecoPreset = (uint8_t)((sv->reserved[0] & 0x0Fu) % ECO_COUNT);
    g->milStance = (uint8_t)((sv->reserved[0] >> 4) & 1u);
    g->autoFarms = (sv->reserved[0] & 0x20u) ? 0 : 1;
    g->autoExplore = (uint8_t)((sv->reserved[0] >> 6) & 1u);
    g->camX = sv->camX;
    g->camY = sv->camY;
    g->frameCount = sv->frameCount;
    memcpy(g->tiles, sv->tiles, sizeof(sv->tiles));
    memcpy(g->resLeft, sv->resLeft, sizeof(sv->resLeft));
    memcpy(g->fog, sv->fog, sizeof(sv->fog));
    for (int f = 0; f < 3; f++) {
        g->factions[f].civ = (CivId)(sv->factions[f].civ % CIV_COUNT);
        g->factions[f].age = (AgeId)(sv->factions[f].age <= AGE_IMPERIAL ? sv->factions[f].age : AGE_DARK);
        g->factions[f].wood = sv->factions[f].wood;
        g->factions[f].food = sv->factions[f].food;
        g->factions[f].gold = sv->factions[f].gold;
        g->factions[f].stone = sv->factions[f].stone;
        g->factions[f].pop = sv->factions[f].pop;
        g->factions[f].popCap = sv->factions[f].popCap;
        g->factions[f].kills = sv->factions[f].kills;
        g->factions[f].atkUpgrade = sv->factions[f].atkUpgrade;
        g->factions[f].armUpgrade = sv->factions[f].armUpgrade;
        g->factions[f].aiTimer = sv->factions[f].aiTimer;
        g->factions[f].aiWave = sv->factions[f].aiWave;
    }
    memcpy(g->units, sv->units, sizeof(sv->units));
    memcpy(g->buildings, sv->buildings, sizeof(sv->buildings));
    memcpy(g->proj, sv->proj, sizeof(sv->proj));
    memcpy(g->animals, sv->animals, sizeof(sv->animals));
    free(sv);

    for (int i = 0; i < MAX_UNITS; i++) {
        if (g->units[i].active && (g->units[i].owner >= 3 || g->units[i].type >= UNIT_TYPE_COUNT)) {
            g->units[i].active = 0;
        }
    }
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (g->buildings[i].active && (g->buildings[i].owner >= 3 || g->buildings[i].type >= BLD_TYPE_COUNT)) {
            g->buildings[i].active = 0;
        }
        if (g->buildings[i].garrisonCount > 50) g->buildings[i].garrisonCount = 50;
    }
    for (int i = 0; i < MAX_ANIMALS; i++) {
        if (g->animals[i].active && (g->animals[i].type >= ANIMAL_TYPE_COUNT || g->animals[i].foodLeft <= 0)) {
            g->animals[i].active = 0;
        }
    }

    music_set_mode(MUSIC_MODE_GAME);
    render_invalidate_minimap();
    update_fog_and_pop(g);
    game_set_status(g, "PARTIDA CARGADA!");
    return 1;
}

static void execute_pause_action(GameState *g, uint8_t opt) {
    if (opt == 0) {
        g->paused = 0;
        g->controlsOpen = 0;
        game_set_status(g, "REANUDADO");
    } else if (opt == 1) {
        if (g->lan.state == LAN_PLAYING) game_set_status(g, "NO EN MULTIJUG.");
        else game_save_sd(g);
    } else if (opt == 2) {
        if (g->lan.state == LAN_PLAYING) game_set_status(g, "NO EN MULTIJUG.");
        else game_load_sd(g);
    } else if (opt == 3) {
        music_toggle_mute();
        game_set_status(g, music_is_muted() ? "MUSICA SILENC." : "MUSICA ACTIVA");
    } else if (opt == 4) {
        music_next_random();
        game_set_status(g, music_status_label());
    } else if (opt == 5) {
        g->gameOnBottom = !g->gameOnBottom;
        g->cursorX = game_view_w(g) >> 1;
        g->cursorY = game_view_h(g) >> 1;
        game_set_status(g, g->gameOnBottom ? "JUEGO ABAJO" : "JUEGO ARRIBA");
    } else if (opt == 6) {
        g->controlsOpen = 1;
    } else if (opt == 7) {
        lan_close(&g->lan);
        game_init_menu(g);
    }
}

static void execute_y_menu_option(GameState *g, int row, int dir) {
    static const char *ECO_NAMES[ECO_COUNT] = {
        "MANUAL", "EQUILIBRADO", "MADERA/ORO 50%", "COMIDA/MADERA",
        "COMIDA/ORO", "PIEDRA/ORO", "NAVAL", "SOLO COMIDA",
        "SOLO MADERA", "CONSTRUCCION"
    };
    if (row == 0) {
        g->autoExplore = !g->autoExplore;
        if (g->autoExplore) step_auto_explore(g);
        game_set_status(g, g->autoExplore ? "AUTO-EXPLORAR: SI" : "AUTO-EXPLORAR: NO");
    } else if (row == 1) {
        g->ecoPreset = (uint8_t)((g->ecoPreset + ECO_COUNT + dir) % ECO_COUNT);
        if (g->ecoPreset != ECO_MANUAL) {
            apply_eco_preset_now(g, g->localFaction, 1);
        }
        char msg[36];
        snprintf(msg, sizeof(msg), "ECON: %s", ECO_NAMES[g->ecoPreset]);
        game_set_status(g, msg);
    } else if (row == 2) {
        g->autoFarms = !g->autoFarms;
        game_set_status(g, g->autoFarms ? "AUTO-GRANJAS: SI (25M)" : "AUTO-GRANJAS: NO");
    } else if (row == 3) {
        g->milStance = !g->milStance;
        if (g->milStance == STANCE_CHILL) {
            for (int i = 0; i < MAX_UNITS; i++) {
                if (g->units[i].active && g->units[i].owner == g->localFaction &&
                    unit_is_military(g->units[i].type) && g->units[i].state == USTATE_ATTACK) {
                    g->units[i].state = USTATE_IDLE;
                    g->units[i].targetEntity = -1;
                }
            }
        }
        game_set_status(g, g->milStance == STANCE_CHILL ? "POSTURA: CHIL (PASSIVA)" : "POSTURA: AGRESIVO");
    } else if (row == 4) {
        game_center_on_tc(g);
        g->yMenuOpen = 0;
        game_set_status(g, "CENTRO URBANO");
    } else if (row == 5) {
        game_select_idle_villager(g);
        g->yMenuOpen = 0;
    } else if (row == 6) {
        g->zoomLevel = (uint8_t)((g->zoomLevel + 3 + dir) % 3);
        game_set_status(g, g->zoomLevel == 0 ? "ZOOM: 70%" : (g->zoomLevel == 1 ? "ZOOM: 100%" : "ZOOM: 150%"));
    }
}

static void launch_start_from_menu(GameState *g) {
    if (!g->onlineEnabled) {
        game_start_match(g);
        return;
    }
    lan_start_connect(&g->lan, g->onlineHostMode, (uint8_t)g->menuCiv);
}

static void adjust_menu_row(GameState *g, int dir) {
    if (g->menuRow == 0) {
        g->menuTab = (MenuTab)((g->menuTab + MENU_TAB_COUNT + dir) % MENU_TAB_COUNT);
        return;
    }
    int r = (int)g->menuRow - 1;
    if (g->menuTab == MENU_TAB_MAPA) {
        if (r == 0) {
            g->menuMap = (MapType)((g->menuMap + MAP_COUNT + dir) % MAP_COUNT);
            if (g->menuMap == MAP_SEED) game_reroll_seed(g);
        } else if (r == 1 && g->menuMap == MAP_SEED) {
            game_reroll_seed(g);
        } else if (r == 2) {
            launch_start_from_menu(g);
        }
    } else if (g->menuTab == MENU_TAB_JUEGO) {
        if (r == 0) {
            g->rivalCount = (uint8_t)((g->rivalCount + 3 + dir) % 3);
        } else if (r == 1) {
            g->difficulty = (DifficultyId)((g->difficulty + DIFF_COUNT + dir) % DIFF_COUNT);
        } else if (r == 2) {
            game_load_sd(g);
        }
    } else if (g->menuTab == MENU_TAB_PAIS) {
        if (r == 0) {
            g->menuCiv = (CivId)((g->menuCiv + CIV_COUNT + dir) % CIV_COUNT);
        } else if (r == 1) {
            g->aiCiv[1] = (CivId)((g->aiCiv[1] + CIV_COUNT + dir) % CIV_COUNT);
        } else if (r == 2) {
            g->aiCiv[2] = (CivId)((g->aiCiv[2] + CIV_COUNT + dir) % CIV_COUNT);
        }
    } else if (g->menuTab == MENU_TAB_ONLINE) {
        if (r == 0) g->onlineEnabled = !g->onlineEnabled;
        else if (r == 1) g->onlineHostMode = !g->onlineHostMode;
        else if (r == 2) launch_start_from_menu(g);
    } else if (g->menuTab == MENU_TAB_START) {
        launch_start_from_menu(g);
    }
}

static void handle_menu_screen(GameState *g, u32 down, touchPosition touch, int hudTouchX, int hudTouchY) {
    if (g->screen == SCREEN_INTRO) {
        g->introTimer++;
        if (g->introTimer >= 150 || (down & (KEY_A | KEY_B | KEY_X | KEY_Y | KEY_START | KEY_TOUCH))) {
            g->screen = SCREEN_TITLE;
        }
        return;
    }

    if (g->screen == SCREEN_TITLE) {
        if (down & (KEY_TOUCH | KEY_A | KEY_START)) {
            g->introDone = 1;
            g->screen = SCREEN_MENU;
            g->menuTab = MENU_TAB_MAPA;
            g->menuRow = 0;
            g->hasSaveFile = game_check_save_exists();
        }
        return;
    }

    if (down & KEY_X) {
        g->gameOnBottom = !g->gameOnBottom;
    }

    if (g->lan.state != LAN_NONE) {
        lan_tick_lobby(&g->lan, g, (uint8_t)g->menuCiv);
        uint8_t touchBack = ((down & KEY_TOUCH) && hudTouchY >= 148 && hudTouchY <= 178 && hudTouchX >= 14 && hudTouchX <= 118) ? 1 : 0;
        uint8_t touchGo   = ((down & KEY_TOUCH) && hudTouchY >= 148 && hudTouchY <= 178 && hudTouchX >= 134 && hudTouchX <= 242) ? 1 : 0;

        if ((down & KEY_B) || touchBack) {
            lan_close(&g->lan);
        } else if (((down & KEY_A) || touchGo) && !g->lan.isHost && g->lan.peerFound) {
            lan_guest_send_join(&g->lan, (uint8_t)g->menuCiv);
            snprintf(g->lan.statusText, sizeof(g->lan.statusText), "ESPERANDO AL HOST...");
        } else if (((down & KEY_START) || touchGo) && g->lan.isHost && g->lan.peerFound) {
            uint32_t seed = (g->menuMap == MAP_SEED && g->mapSeed) ? g->mapSeed : (0x2468ACE1u + (uint32_t)g->frameCount);
            g->localFaction = FACTION_PLAYER;
            g->rivalCount = 1;
            lan_host_send_start(&g->lan, (uint8_t)g->menuCiv, g->lan.peerCiv, (uint8_t)g->menuMap, seed);
            game_start_match_full(g, g->menuCiv, (CivId)g->lan.peerCiv, g->menuMap, seed);
        }
        return;
    }

    if (down & KEY_Y) {
        g->menuTab = (MenuTab)((g->menuTab + 1) % 4);
    }
    if (down & KEY_DUP)    g->menuRow = (uint8_t)((g->menuRow + 3) % 4);
    if (down & KEY_DDOWN)  g->menuRow = (uint8_t)((g->menuRow + 1) % 4);
    if (down & KEY_DLEFT)  adjust_menu_row(g, -1);
    if (down & KEY_DRIGHT) adjust_menu_row(g, 1);

    if (down & KEY_START) {
        launch_start_from_menu(g);
        return;
    }
    if (down & KEY_A) {
        if (g->menuTab == MENU_TAB_START || g->menuRow == 0) {
            if (g->menuTab == MENU_TAB_START) launch_start_from_menu(g);
            else g->menuRow = 1;
        } else {
            adjust_menu_row(g, 1);
        }
    }

    if (down & KEY_TOUCH) {
        (void)touch;
        if (hudTouchX >= 8 && hudTouchX <= 84) {
            for (int i = 0; i < MENU_TAB_COUNT; i++) {
                int y0 = 10 + i * 35;
                if (hudTouchY >= y0 && hudTouchY <= y0 + 31) {
                    if (i == MENU_TAB_START) {
                        launch_start_from_menu(g);
                        return;
                    }
                    g->menuTab = (MenuTab)i;
                    g->menuRow = 1;
                    break;
                }
            }
        } else if (hudTouchX >= 92 && hudTouchX <= 246) {
            for (int r = 0; r < 3; r++) {
                int y0 = 34 + r * 40;
                if (hudTouchY >= y0 && hudTouchY <= y0 + 32) {
                    g->menuRow = (uint8_t)(r + 1);
                    int dir = (hudTouchX < 130) ? -1 : 1;
                    adjust_menu_row(g, dir);
                    return;
                }
            }
            if (g->menuTab == MENU_TAB_JUEGO && hudTouchY >= 152 && hudTouchY <= 178) {
                g->gameOnBottom = !g->gameOnBottom;
            }
        }
    }
}

void game_update(GameState *g, u32 down, u32 held, u32 up, touchPosition touch, circlePosition cpad) {
    if (g->statusTimer > 0) g->statusTimer--;
    if (g->pingTimer > 0) g->pingTimer--;
    if (g->attackSfxCd > 0) g->attackSfxCd--;
    if (g->animalSfxCd > 0) g->animalSfxCd--;
    g->frameCount++;

    int hudTouchX = (touch.px * EMP_HUD_W) / EMP_BOT_W;
    int hudTouchY = (touch.py * EMP_HUD_H) / EMP_BOT_H;

    if (g->inMenu) {
        handle_menu_screen(g, down, touch, hudTouchX, hudTouchY);
        return;
    }

    if (g->lan.state == LAN_PLAYING) {
        lan_tick_match(&g->lan, g);
    }

    if (down & KEY_X) {
        g->gameOnBottom = !g->gameOnBottom;
        g->cursorX = game_view_w(g) >> 1;
        g->cursorY = game_view_h(g) >> 1;
        game_set_status(g, g->gameOnBottom ? "JUEGO ABAJO" : "JUEGO ARRIBA");
    }

    if (g->gameOver) {
        if (!g->spectateWorld) {
            if (down & (KEY_DLEFT | KEY_DRIGHT | KEY_DUP | KEY_DDOWN)) {
                g->gameOverSel = !g->gameOverSel;
            }
            uint8_t confirm = (down & (KEY_A | KEY_START)) ? 1 : 0;
            if ((down & KEY_TOUCH) && hudTouchY >= 110 && hudTouchY <= 142) {
                if (hudTouchX >= 42 && hudTouchX <= 124) { g->gameOverSel = 0; confirm = 1; }
                else if (hudTouchX >= 132 && hudTouchX <= 214) { g->gameOverSel = 1; confirm = 1; }
            }
            if (confirm) {
                if (g->gameOverSel == 0) {
                    g->spectateWorld = 1;
                    g->paused = 0;
                    reveal_all_map(g);
                    game_set_status(g, "MODO OBSERVAR (B=MENU)");
                } else {
                    lan_close(&g->lan);
                    game_init_menu(g);
                }
            }
            return;
        } else {
            int panSpeed = 12;
            if (down & KEY_L) {
                if (g->zoomLevel > 0) g->zoomLevel--;
                game_set_status(g, g->zoomLevel == 0 ? "ZOOM: 70%" : (g->zoomLevel == 1 ? "ZOOM: 100%" : "ZOOM: 150%"));
            }
            if (down & KEY_R) {
                if (g->zoomLevel < 2) g->zoomLevel++;
                game_set_status(g, g->zoomLevel == 0 ? "ZOOM: 70%" : (g->zoomLevel == 1 ? "ZOOM: 100%" : "ZOOM: 150%"));
            }
            if (absI(cpad.dx) > 22 || absI(cpad.dy) > 22) {
                g->camX += (cpad.dx * 12) / 156;
                g->camY -= (cpad.dy * 12) / 156;
            }
            if (held & KEY_DLEFT)  g->camX -= panSpeed;
            if (held & KEY_DRIGHT) g->camX += panSpeed;
            if (held & KEY_DUP)    g->camY -= panSpeed;
            if (held & KEY_DDOWN)  g->camY += panSpeed;
            if (!g->gameOnBottom && ((down | held) & KEY_TOUCH) &&
                hudTouchX >= 2 && hudTouchX <= 78 && hudTouchY >= 18 && hudTouchY <= 94) {
                int mtx = ((hudTouchX - 4) * MAP_SIZE) / 72;
                int mty = ((hudTouchY - 20) * MAP_SIZE) / 72;
                if (mtx < 0) mtx = 0;
                if (mtx >= MAP_SIZE) mtx = MAP_SIZE - 1;
                if (mty < 0) mty = 0;
                if (mty >= MAP_SIZE) mty = MAP_SIZE - 1;
                g->camX = (mtx - mty) * (ISO_TW / 2);
                g->camY = (mtx + mty) * (ISO_TH / 2);
            }
            clamp_camera(g);
            if ((down & (KEY_B | KEY_START | KEY_SELECT)) ||
                ((down & KEY_TOUCH) && hudTouchY >= 164 && hudTouchY <= 188)) {
                lan_close(&g->lan);
                game_init_menu(g);
            }
            return;
        }
    }

    if (down & KEY_START) {
        g->yMenuOpen = 0;
        g->controlsOpen = 0;
        g->paused = !g->paused;
        g->pauseSel = 0;
        game_set_status(g, g->paused ? "MENU PAUSA" : "REANUDADO");
        return;
    }
    if (g->paused) {
        if (g->controlsOpen) {
            if (down & (KEY_B | KEY_A | KEY_TOUCH)) g->controlsOpen = 0;
            if (g->lan.state != LAN_PLAYING) return;
        } else {
            int ovX = g->gameOnBottom ? touch.px : hudTouchX;
            int ovY = g->gameOnBottom ? touch.py : hudTouchY;
            int ovOx = ((g->gameOnBottom ? EMP_BOT_W : EMP_HUD_W) - 184) / 2;
            int ovOy = ((g->gameOnBottom ? EMP_BOT_H : EMP_HUD_H) - 170) / 2;
            if (down & KEY_DUP)   g->pauseSel = (uint8_t)((g->pauseSel + 7) % 8);
            if (down & KEY_DDOWN) g->pauseSel = (uint8_t)((g->pauseSel + 1) % 8);
            if (down & KEY_B)     execute_pause_action(g, 0);
            else if (down & KEY_A) execute_pause_action(g, g->pauseSel);
            else if (down & KEY_TOUCH) {
                if (ovX >= ovOx + 8 && ovX <= ovOx + 176 && ovY >= ovOy + 22 && ovY < ovOy + 22 + 8 * 18) {
                    int opt = (ovY - (ovOy + 22)) / 18;
                    if (opt >= 0 && opt < 8) {
                        g->pauseSel = (uint8_t)opt;
                        execute_pause_action(g, (uint8_t)opt);
                    }
                }
            }
            if (g->lan.state != LAN_PLAYING) return;
        }
    }

    if (down & KEY_Y) {
        g->yMenuOpen = !g->yMenuOpen;
        if (g->yMenuOpen) { g->yMenuSel = 0; g->buildMenuOpen = 0; }
    }
    if (g->yMenuOpen) {
        int ovX = g->gameOnBottom ? touch.px : hudTouchX;
        int ovY = g->gameOnBottom ? touch.py : hudTouchY;
        int yOx = ((g->gameOnBottom ? EMP_BOT_W : EMP_HUD_W) - 208) / 2;
        int yOy = ((g->gameOnBottom ? EMP_BOT_H : EMP_HUD_H) - 164) / 2;
        if (down & KEY_DUP)    g->yMenuSel = (uint8_t)((g->yMenuSel + 6) % 7);
        if (down & KEY_DDOWN)  g->yMenuSel = (uint8_t)((g->yMenuSel + 1) % 7);
        if (down & KEY_DLEFT)  execute_y_menu_option(g, g->yMenuSel, -1);
        if (down & KEY_DRIGHT) execute_y_menu_option(g, g->yMenuSel, 1);
        if (down & KEY_A)      execute_y_menu_option(g, g->yMenuSel, 1);
        if (down & KEY_B)      g->yMenuOpen = 0;
        if (down & KEY_TOUCH) {
            if (ovX >= yOx + 8 && ovX <= yOx + 200 && ovY >= yOy + 22 && ovY < yOy + 22 + 7 * 17) {
                int r = (ovY - (yOy + 22)) / 17;
                g->yMenuSel = (uint8_t)r;
                int dir = (ovX < yOx + 104) ? -1 : 1;
                execute_y_menu_option(g, r, dir);
            } else {
                g->yMenuOpen = 0;
            }
        }
        return;
    }

    if (down & KEY_L) {
        if (g->zoomLevel > 0) g->zoomLevel--;
        game_set_status(g, g->zoomLevel == 0 ? "ZOOM: 70%" : (g->zoomLevel == 1 ? "ZOOM: 100%" : "ZOOM: 150%"));
    }
    if (down & KEY_R) {
        if (g->zoomLevel < 2) g->zoomLevel++;
        game_set_status(g, g->zoomLevel == 0 ? "ZOOM: 70%" : (g->zoomLevel == 1 ? "ZOOM: 100%" : "ZOOM: 150%"));
    }

    if (down & KEY_SELECT) g->selectHeldUsed = 0;
    if (up & KEY_SELECT) {
        if (!g->selectHeldUsed) g->buildMenuOpen = !g->buildMenuOpen;
    }
    if (down & KEY_B) {
        g->buildPlaceType = -1;
        g->buildMenuOpen = 0;
        g->selectedBuilding = -1;
        for (int i = 0; i < MAX_UNITS; i++) g->units[i].selected = 0;
    }

    int vw = game_view_w(g);
    int vh = game_view_h(g);
    int panSpeed = 11;
    int curSpeed = 5;

    if (absI(cpad.dx) > 22 || absI(cpad.dy) > 22) {
        g->camX += (cpad.dx * 11) / 156;
        g->camY -= (cpad.dy * 11) / 156;
    }

    if ((held & KEY_SELECT) || g->gameOnBottom) {
        if (held & (KEY_DLEFT | KEY_DRIGHT | KEY_DUP | KEY_DDOWN)) {
            if (held & KEY_SELECT) g->selectHeldUsed = 1;
            if (held & KEY_DLEFT)  g->camX -= panSpeed;
            if (held & KEY_DRIGHT) g->camX += panSpeed;
            if (held & KEY_DUP)    g->camY -= panSpeed;
            if (held & KEY_DDOWN)  g->camY += panSpeed;
        }
    } else {
        if (held & KEY_DLEFT)  { if (g->cursorX > 24) g->cursorX -= curSpeed; else g->camX -= panSpeed; }
        if (held & KEY_DRIGHT) { if (g->cursorX < vw - 24) g->cursorX += curSpeed; else g->camX += panSpeed; }
        if (held & KEY_DUP)    { if (g->cursorY > 24) g->cursorY -= curSpeed; else g->camY -= panSpeed; }
        if (held & KEY_DDOWN)  { if (g->cursorY < vh - 24) g->cursorY += curSpeed; else g->camY += panSpeed; }
    }
    clamp_camera(g);

    update_hover_label(g);

    if (down & KEY_A) {
        int32_t txFp, tyFp;
        game_screen_to_tile(g, g->cursorX, g->cursorY, &txFp, &tyFp);
        if (g->buildPlaceType >= 0) {
            int ptx = txFp >> FP_SHIFT, pty = tyFp >> FP_SHIFT;
            if (game_can_place_building(g, (BuildingType)g->buildPlaceType, ptx, pty)) {
                dispatch_build_local(g, (BuildingType)g->buildPlaceType, ptx, pty);
                g->buildPlaceType = -1;
            } else {
                game_set_status(g, "TERRENO INVALIDO");
            }
        } else {
            uint8_t list[EMP_MAX_CMD_UNITS];
            int selCnt = gather_selected_units(g, list);

            int hitU = -1;
            for (int i = 0; i < MAX_UNITS; i++) {
                if (g->units[i].active && g->units[i].owner == g->localFaction &&
                    !(g->units[i].state == USTATE_GARRISON && g->units[i].targetEntity >= 1000) &&
                    distSqFp(txFp, tyFp, g->units[i].xFp, g->units[i].yFp) < 380) {
                    hitU = i;
                    break;
                }
            }

            if (hitU >= 0) {
                if (g->units[hitU].selected && (g->frameCount - g->lastAFrame) < 28) {
                    int grpCnt = 0;
                    for (int i = 0; i < MAX_UNITS; i++) {
                        if (g->units[i].active && g->units[i].owner == g->localFaction &&
                            !(g->units[i].state == USTATE_GARRISON && g->units[i].targetEntity >= 1000) &&
                            distSqFp(g->units[hitU].xFp, g->units[hitU].yFp, g->units[i].xFp, g->units[i].yFp) < (72 * 72)) {
                            g->units[i].selected = 1;
                            grpCnt++;
                        }
                    }
                    g->selectedBuilding = -1;
                    char msg[24];
                    snprintf(msg, sizeof(msg), "GRUPO: %d UNID.", grpCnt);
                    game_set_status(g, msg);
                } else {
                    for (int i = 0; i < MAX_UNITS; i++) g->units[i].selected = 0;
                    g->units[hitU].selected = 1;
                    g->selectedBuilding = -1;
                    game_set_status(g, UNIT_STATS[g->units[hitU].type].name);
                }
                g->lastAFrame = g->frameCount;
            } else {
                int tx = txFp >> FP_SHIFT, ty = tyFp >> FP_SHIFT;
                int hitB = -1;
                for (int i = 0; i < MAX_BUILDINGS; i++) {
                    if (g->buildings[i].active && g->buildings[i].owner == g->localFaction) {
                        int sz = BLD_STATS[g->buildings[i].type].size;
                        if (tx >= g->buildings[i].tx && tx < g->buildings[i].tx + sz &&
                            ty >= g->buildings[i].ty && ty < g->buildings[i].ty + sz) {
                            hitB = i;
                            break;
                        }
                    }
                }
                uint8_t hasVil = 0;
                for (int k = 0; k < selCnt; k++) {
                    if (g->units[list[k]].type == UNIT_VILLAGER) hasVil = 1;
                }
                uint8_t vilFarmClick = (hasVil && hitB >= 0 && g->buildings[hitB].type == BLD_FARM && g->buildings[hitB].built);
                if (hitB >= 0 && !vilFarmClick && !(hasVil && !g->buildings[hitB].built)) {
                    for (int i = 0; i < MAX_UNITS; i++) g->units[i].selected = 0;
                    g->selectedBuilding = hitB;
                    game_set_status(g, BLD_STATS[g->buildings[hitB].type].name);
                } else if (selCnt > 0) {
                    dispatch_order_local(g, txFp, tyFp, g->touchActionMode);
                }
            }
        }
    }

    if (!g->gameOnBottom) {
        if (((down | held) & KEY_TOUCH) &&
            hudTouchX >= 2 && hudTouchX <= 78 && hudTouchY >= 18 && hudTouchY <= 94) {
            int mtx = ((hudTouchX - 4) * MAP_SIZE) / 72;
            int mty = ((hudTouchY - 20) * MAP_SIZE) / 72;
            if (mtx < 0) mtx = 0;
            if (mtx >= MAP_SIZE) mtx = MAP_SIZE - 1;
            if (mty < 0) mty = 0;
            if (mty >= MAP_SIZE) mty = MAP_SIZE - 1;
            g->camX = (mtx - mty) * (ISO_TW / 2);
            g->camY = (mtx + mty) * (ISO_TH / 2);
            clamp_camera(g);
        } else if (down & KEY_TOUCH) {
            if (hudTouchY >= 164 && hudTouchY <= 188) {
                if (hudTouchX < 48) game_select_idle_villager(g);
                else if (hudTouchX < 94) game_center_on_tc(g);
                else if (hudTouchX < 144) g->buildMenuOpen = !g->buildMenuOpen;
                else if (hudTouchX < 202) {
                    g->yMenuOpen = !g->yMenuOpen;
                    if (g->yMenuOpen) { g->yMenuSel = 0; g->buildMenuOpen = 0; }
                } else {
                    g->gameOnBottom = 1;
                    g->cursorX = EMP_BOT_W >> 1;
                    g->cursorY = EMP_BOT_H >> 1;
                    game_set_status(g, "JUEGO ABAJO");
                }
            } else if (hudTouchX >= 84 && hudTouchY >= 28 && hudTouchY < 160) {
                int col = (hudTouchX - 84) / 82;
                int row = (hudTouchY - 28) / 30;
                int idx = row * 2 + col;
                if (g->buildMenuOpen) {
                    if (idx == 7) {
                        g->buildPage = (uint8_t)((g->buildPage + 1) % 3);
                    } else {
                        int bId = g->buildPage * 7 + idx;
                        if (bId >= 0 && bId < BLD_TYPE_COUNT) {
                            uint8_t reqAge = game_building_min_age((BuildingType)bId);
                            if ((uint8_t)g->factions[g->localFaction].age < reqAge) {
                                game_set_status(g, reqAge == AGE_FEUDAL ? "REQ. EDAD FEUDAL!" : "REQ. EDAD CASTILLOS!");
                            } else {
                                g->buildPlaceType = (int8_t)bId;
                                g->buildMenuOpen = 0;
                                game_set_status(g, "PREVISUALIZA + A");
                            }
                        }
                    }
                } else if (g->selectedBuilding >= 0 && g->buildings[g->selectedBuilding].active &&
                           g->buildings[g->selectedBuilding].owner == g->localFaction) {
                    Building *sb = &g->buildings[g->selectedBuilding];
                    if (sb->type == BLD_TC) {
                        if (idx == 0) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_VILLAGER);
                        else if (idx == 1) dispatch_queue_special_local(g, g->selectedBuilding, 100);
                        else if (idx == 2) dispatch_queue_special_local(g, g->selectedBuilding, 103);
                        else if (idx == 3) dispatch_queue_special_local(g, g->selectedBuilding, 104);
                    } else if (sb->type == BLD_BARRACKS) {
                        if (idx == 0) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_MILITIA);
                        else if (idx == 1) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_SPEARMAN);
                    } else if (sb->type == BLD_RANGE) {
                        if (idx == 0) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_ARCHER);
                        else if (idx == 1) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_SKIRMISHER);
                    } else if (sb->type == BLD_STABLE) {
                        if (idx == 0) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_SCOUT);
                        else if (idx == 1) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_KNIGHT);
                    } else if (sb->type == BLD_SIEGE) {
                        if (idx == 0) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_RAM);
                        else if (idx == 1) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_MANGONEL);
                    } else if (sb->type == BLD_DOCK) {
                        if (idx == 0) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_FISHING);
                        else if (idx == 1) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_GALLEY);
                    } else if (sb->type == BLD_CASTLE) {
                        if (idx == 0) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_UNIQUE);
                    } else if (sb->type == BLD_BLACKSMITH) {
                        if (idx == 0) dispatch_queue_special_local(g, g->selectedBuilding, 101);
                        else if (idx == 1) dispatch_queue_special_local(g, g->selectedBuilding, 102);
                    }
                } else {
                    g->touchActionMode = !g->touchActionMode;
                    game_set_status(g, g->touchActionMode ? "MODO: ATACAR" : "MODO: INTELIG.");
                }
            }
        }
    } else {
        if (down & KEY_TOUCH) {
            g->dragging = 1;
            g->dragStartX = touch.px;
            g->dragStartY = touch.py;
            g->dragCurX = touch.px;
            g->dragCurY = touch.py;
            g->cursorX = touch.px;
            g->cursorY = touch.py;
        } else if ((held & KEY_TOUCH) && g->dragging) {
            g->dragCurX = touch.px;
            g->dragCurY = touch.py;
            g->cursorX = touch.px;
            g->cursorY = touch.py;
        } else if (!(held & KEY_TOUCH) && g->dragging) {
            g->dragging = 0;
            int dx = absI(g->dragCurX - g->dragStartX);
            int dy = absI(g->dragCurY - g->dragStartY);
            if (dx > 8 || dy > 8) {
                int x0 = g->dragStartX < g->dragCurX ? g->dragStartX : g->dragCurX;
                int x1 = g->dragStartX > g->dragCurX ? g->dragStartX : g->dragCurX;
                int y0 = g->dragStartY < g->dragCurY ? g->dragStartY : g->dragCurY;
                int y1 = g->dragStartY > g->dragCurY ? g->dragStartY : g->dragCurY;
                int cnt = 0;
                for (int i = 0; i < MAX_UNITS; i++) {
                    g->units[i].selected = 0;
                    if (!g->units[i].active || g->units[i].owner != g->localFaction ||
                        (g->units[i].state == USTATE_GARRISON && g->units[i].targetEntity >= 1000)) continue;
                    int sx, sy;
                    game_tile_to_screen(g, g->units[i].xFp, g->units[i].yFp, &sx, &sy);
                    if (sx >= x0 && sx <= x1 && sy >= y0 && sy <= y1) {
                        g->units[i].selected = 1;
                        cnt++;
                    }
                }
                if (cnt > 0) g->selectedBuilding = -1;
            } else {
                int32_t txFp, tyFp;
                game_screen_to_tile(g, g->dragCurX, g->dragCurY, &txFp, &tyFp);
                if (g->buildPlaceType >= 0) {
                    int ptx = txFp >> FP_SHIFT, pty = tyFp >> FP_SHIFT;
                    if (game_can_place_building(g, (BuildingType)g->buildPlaceType, ptx, pty)) {
                        dispatch_build_local(g, (BuildingType)g->buildPlaceType, ptx, pty);
                        g->buildPlaceType = -1;
                    } else {
                        game_set_status(g, "TERRENO INVALIDO");
                    }
                    return;
                }
                int hitUnit = -1;
                for (int i = 0; i < MAX_UNITS; i++) {
                    if (g->units[i].active && g->units[i].owner == g->localFaction &&
                        !(g->units[i].state == USTATE_GARRISON && g->units[i].targetEntity >= 1000)) {
                        if (distSqFp(txFp, tyFp, g->units[i].xFp, g->units[i].yFp) < 380) {
                            hitUnit = i;
                            break;
                        }
                    }
                }
                if (hitUnit >= 0) {
                    for (int i = 0; i < MAX_UNITS; i++) g->units[i].selected = 0;
                    g->units[hitUnit].selected = 1;
                    g->selectedBuilding = -1;
                } else {
                    int tx = txFp >> FP_SHIFT, ty = tyFp >> FP_SHIFT;
                    int hitBld = -1;
                    for (int i = 0; i < MAX_BUILDINGS; i++) {
                        if (g->buildings[i].active && g->buildings[i].owner == g->localFaction) {
                            int sz = BLD_STATS[g->buildings[i].type].size;
                            if (tx >= g->buildings[i].tx && tx < g->buildings[i].tx + sz &&
                                ty >= g->buildings[i].ty && ty < g->buildings[i].ty + sz) {
                                hitBld = i;
                                break;
                            }
                        }
                    }
                    uint8_t list[EMP_MAX_CMD_UNITS];
                    int selCnt = gather_selected_units(g, list);
                    uint8_t hasVil = 0;
                    for (int k = 0; k < selCnt; k++) {
                        if (g->units[list[k]].type == UNIT_VILLAGER) hasVil = 1;
                    }
                    uint8_t vilFarmClick = (hasVil && hitBld >= 0 && g->buildings[hitBld].type == BLD_FARM && g->buildings[hitBld].built);
                    if (hitBld >= 0 && !vilFarmClick && !(hasVil && !g->buildings[hitBld].built)) {
                        for (int i = 0; i < MAX_UNITS; i++) g->units[i].selected = 0;
                        g->selectedBuilding = hitBld;
                    } else {
                        dispatch_order_local(g, txFp, tyFp, g->touchActionMode);
                    }
                }
            }
        }
    }

    if (g->lan.state == LAN_PLAYING && !g->lan.isHost) {
        if ((g->frameCount & 7) == 0) update_fog_and_pop(g);
        return;
    }

    if (g->paused) return;

    for (int i = 0; i < MAX_PROJ; i++) {
        Projectile *p = &g->proj[i];
        if (!p->active) continue;
        p->xFp += p->vxFp;
        p->yFp += p->vyFp;
        p->life--;
        if (p->life <= 0) {
            p->active = 0;
            if (p->targetUnit >= 0 && p->targetUnit < MAX_UNITS && g->units[p->targetUnit].active) {
                int dmg = p->dmg - g->factions[g->units[p->targetUnit].owner].armUpgrade;
                if (dmg < 1) dmg = 1;
                g->units[p->targetUnit].hp -= (int16_t)dmg;
                if (g->units[p->targetUnit].owner == g->localFaction && p->owner != g->localFaction) {
                    notify_under_attack(g);
                }
                if (g->units[p->targetUnit].hp <= 0) {
                    g->units[p->targetUnit].active = 0;
                    g->factions[p->owner].kills++;
                }
            }
        }
    }

    for (int i = 0; i < MAX_BUILDINGS; i++) {
        Building *b = &g->buildings[i];
        if (!b->active) continue;
        if (b->built && b->queueType >= 0) {
            b->queueTimer--;
            if (b->queueTimer <= 0) {
                if (b->queueType >= 100) {
                    if (b->queueType == 100) {
                        if (g->factions[b->owner].age < AGE_IMPERIAL) {
                            g->factions[b->owner].age++;
                            if (b->owner == g->localFaction) game_set_status(g, "NUEVA EDAD!");
                        }
                    } else if (b->queueType == 101) {
                        g->factions[b->owner].atkUpgrade++;
                    } else if (b->queueType == 102) {
                        g->factions[b->owner].armUpgrade++;
                    }
                    if (b->owner == g->localFaction) {
                        music_play_sfx(SFX_COMPLETE);
                    }
                } else {
                    int32_t sxFp, syFp;
                    find_safe_unit_spawn(g, i, (UnitType)b->queueType, &sxFp, &syFp);
                    spawn_unit(g, b->owner, (UnitType)b->queueType, sxFp, syFp);
                    if (b->owner == g->localFaction) {
                        music_play_sfx(SFX_ENTITY);
                    }
                }
                b->queueType = -1;
            }
        }
        if (b->built && BLD_STATS[b->type].atk > 0) {
            if (b->atkCooldown > 0) b->atkCooldown--;
            else {
                int rngSq = (BLD_STATS[b->type].rangeFp >> 4) * (BLD_STATS[b->type].rangeFp >> 4);
                int bAtk = BLD_STATS[b->type].atk + ((b->type == BLD_TC) ? ((b->garrisonCount + 3) / 4) : 0);
                for (int u = 0; u < MAX_UNITS; u++) {
                    if (g->units[u].active && g->units[u].owner != b->owner &&
                        !(g->units[u].state == USTATE_GARRISON && g->units[u].targetEntity >= 1000)) {
                        int d = distSqFp(b->tx * FP_ONE, b->ty * FP_ONE, g->units[u].xFp, g->units[u].yFp);
                        if (d <= rngSq) {
                            spawn_projectile(g, b->owner, b->tx * FP_ONE, b->ty * FP_ONE, u, bAtk, 0);
                            b->atkCooldown = 65;
                            break;
                        }
                    }
                }
            }
        }
    }

    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (!u->active) continue;
        u->animTick++;
        if (u->cooldown > 0) u->cooldown--;

        if (u->state == USTATE_GARRISON && u->targetEntity >= 1000) {
            int tcIdx = u->targetEntity - 1000;
            if (tcIdx < 0 || tcIdx >= MAX_BUILDINGS || !g->buildings[tcIdx].active) {
                u->state = USTATE_IDLE;
                u->targetEntity = -1;
            }
            continue;
        }

        int spd = UNIT_STATS[u->type].speedFp;

        uint8_t aggroAllowed = (u->owner == g->localFaction)
                                   ? (g->milStance == STANCE_AGGRESSIVE)
                                   : (g->difficulty != DIFF_PEACEFUL);
        if (aggroAllowed && unit_is_military(u->type) && (u->state == USTATE_IDLE || u->state == USTATE_MOVE) &&
            ((g->frameCount + i) & 3) == 0) {
            int bestE = -1;
            if (u->owner == g->localFaction) {
                int bestIntrD = 0x7FFFFFFF;
                for (int tb = 0; tb < MAX_BUILDINGS; tb++) {
                    const Building *tc = &g->buildings[tb];
                    if (!tc->active || tc->owner != u->owner || tc->type != BLD_TC) continue;
                    int32_t cxFp = (tc->tx + 1) * FP_ONE;
                    int32_t cyFp = (tc->ty + 1) * FP_ONE;
                    for (int e = 0; e < MAX_UNITS; e++) {
                        if (!g->units[e].active || g->units[e].owner == u->owner ||
                            (g->units[e].state == USTATE_GARRISON && g->units[e].targetEntity >= 1000)) continue;
                        if (distSqFp(cxFp, cyFp, g->units[e].xFp, g->units[e].yFp) <= (160 * 160)) {
                            int d = distSqFp(u->xFp, u->yFp, g->units[e].xFp, g->units[e].yFp);
                            if (d < bestIntrD) { bestIntrD = d; bestE = e; }
                        }
                    }
                }
            }
            if (bestE < 0) {
                int maxAggroSq = (u->state == USTATE_IDLE) ? (112 * 112) : (88 * 88);
                int bestD = maxAggroSq;
                for (int e = 0; e < MAX_UNITS; e++) {
                    if (g->units[e].active && g->units[e].owner != u->owner &&
                        !(g->units[e].state == USTATE_GARRISON && g->units[e].targetEntity >= 1000)) {
                        int d = distSqFp(u->xFp, u->yFp, g->units[e].xFp, g->units[e].yFp);
                        if (d < bestD) { bestD = d; bestE = e; }
                    }
                }
            }
            if (bestE >= 0) {
                u->state = USTATE_ATTACK;
                u->targetEntity = (int16_t)bestE;
            } else if (u->state == USTATE_IDLE) {
                int bestB = -1, bestBD = 96 * 96;
                for (int b = 0; b < MAX_BUILDINGS; b++) {
                    if (g->buildings[b].active && g->buildings[b].owner != u->owner) {
                        int d = distSqFp(u->xFp, u->yFp, g->buildings[b].tx * FP_ONE, g->buildings[b].ty * FP_ONE);
                        if (d < bestBD) { bestBD = d; bestB = b; }
                    }
                }
                if (bestB >= 0) {
                    u->state = USTATE_ATTACK;
                    u->targetEntity = (int16_t)(1000 + bestB);
                }
            }
        }

        if (u->state == USTATE_MOVE || u->state == USTATE_GATHER || u->state == USTATE_RETURN ||
            u->state == USTATE_BUILD || u->state == USTATE_GARRISON) {
            if (u->state == USTATE_GATHER && u->targetEntity >= 3000 && u->targetEntity < 3000 + MAX_ANIMALS) {
                int aIdx = u->targetEntity - 3000;
                if (g->animals[aIdx].active && g->animals[aIdx].foodLeft > 0) {
                    u->targetXFp = g->animals[aIdx].xFp;
                    u->targetYFp = g->animals[aIdx].yFp;
                }
            }
            int32_t dx = u->targetXFp - u->xFp;
            int32_t dy = u->targetYFp - u->yFp;
            int32_t isoDx = dx - dy;
            if (isoDx < -4) u->facingLeft = 1;
            else if (isoDx > 4) u->facingLeft = 0;
            int32_t adx = dx < 0 ? -dx : dx;
            int32_t ady = dy < 0 ? -dy : dy;

            uint8_t arrived = (adx <= spd && ady <= spd) ? 1 : 0;
            if (!arrived && u->state == USTATE_GATHER && u->targetEntity >= 3000 && u->targetEntity < 3000 + MAX_ANIMALS) {
                if (adx <= 210 && ady <= 210) arrived = 1;
            } else if (!arrived && u->state == USTATE_RETURN && u->targetEntity >= 0 && u->targetEntity < MAX_BUILDINGS &&
                g->buildings[u->targetEntity].active && is_adjacent_to_building(&g->buildings[u->targetEntity], u->xFp, u->yFp)) {
                arrived = 1;
            } else if (!arrived && u->state == USTATE_BUILD && u->targetEntity >= 0 && u->targetEntity < MAX_BUILDINGS &&
                       g->buildings[u->targetEntity].active && is_adjacent_to_building(&g->buildings[u->targetEntity], u->xFp, u->yFp)) {
                arrived = 1;
            } else if (!arrived && u->state == USTATE_GARRISON && u->targetEntity >= 0 && u->targetEntity < MAX_BUILDINGS &&
                       g->buildings[u->targetEntity].active && is_adjacent_to_building(&g->buildings[u->targetEntity], u->xFp, u->yFp)) {
                arrived = 1;
            }

            if (!arrived) {
                int allowB = (u->state == USTATE_GATHER && u->targetEntity >= 2000 && u->targetEntity < 3000) ? (u->targetEntity - 2000) : -1;
                int32_t oldX = u->xFp, oldY = u->yFp;
                move_unit_with_collision(g, u, u->targetXFp, u->targetYFp, spd, allowB);
                if (u->state == USTATE_MOVE && u->xFp == oldX && u->yFp == oldY) {
                    u->state = USTATE_IDLE;
                }
            } else {
                if (u->state == USTATE_MOVE) {
                    u->state = USTATE_IDLE;
                } else if (u->state == USTATE_GARRISON) {
                    int tcIdx = u->targetEntity;
                    if (tcIdx < 0 || tcIdx >= MAX_BUILDINGS || !g->buildings[tcIdx].active ||
                        g->buildings[tcIdx].garrisonCount >= 50) {
                        u->state = USTATE_IDLE;
                        u->targetEntity = -1;
                    } else {
                        g->buildings[tcIdx].garrisonCount++;
                        u->targetEntity = (int16_t)(1000 + tcIdx);
                        u->xFp = (g->buildings[tcIdx].tx + 1) * FP_ONE;
                        u->yFp = (g->buildings[tcIdx].ty + 1) * FP_ONE;
                        u->selected = 0;
                    }
                } else if (u->state == USTATE_GATHER) {
                    if (u->targetEntity >= 3000 && u->targetEntity < 3000 + MAX_ANIMALS) {
                        int aIdx = u->targetEntity - 3000;
                        Animal *an = &g->animals[aIdx];
                        if (!an->active || an->foodLeft <= 0) {
                            u->targetEntity = -1;
                            if (!assign_villager_to_res(g, u, 1)) u->state = USTATE_IDLE;
                        } else if (u->cooldown == 0) {
                            u->cooldown = 20;
                            u->carryType = 1;
                            u->targetTx = (int16_t)(an->xFp >> FP_SHIFT);
                            u->targetTy = (int16_t)(an->yFp >> FP_SHIFT);
                            int take = an->foodLeft >= 5 ? 5 : an->foodLeft;
                            u->carryAmt += (int16_t)take;
                            an->foodLeft -= (int16_t)take;
                            if (u->owner == g->localFaction && g->animalSfxCd == 0) {
                                music_play_sfx((SfxId)(SFX_SHEEP + an->type));
                                g->animalSfxCd = 150;
                            }
                            if (an->foodLeft <= 0) {
                                an->active = 0;
                            }
                            if (u->carryAmt >= 12 || an->foodLeft <= 0) {
                                int drop = find_nearest_dropoff(g, u->owner, 1, u->xFp, u->yFp);
                                if (drop >= 0) {
                                    int dsz = BLD_STATS[g->buildings[drop].type].size;
                                    u->state = USTATE_RETURN;
                                    u->targetEntity = (int16_t)drop;
                                    u->targetXFp = g->buildings[drop].tx * FP_ONE + ((dsz * FP_ONE) >> 1);
                                    u->targetYFp = g->buildings[drop].ty * FP_ONE + ((dsz * FP_ONE) >> 1);
                                } else {
                                    u->state = USTATE_IDLE;
                                }
                            }
                        }
                    } else if (u->targetEntity >= 2000) {
                        int bIdx = u->targetEntity - 2000;
                        if (bIdx < 0 || bIdx >= MAX_BUILDINGS || !g->buildings[bIdx].active ||
                            g->buildings[bIdx].type != BLD_FARM || !g->buildings[bIdx].built ||
                            g->buildings[bIdx].foodLeft <= 0) {
                            u->targetEntity = -1;
                            if (u->owner != g->localFaction || !try_auto_farm_for_villager(g, u)) {
                                u->state = USTATE_IDLE;
                            }
                        } else if (u->cooldown == 0) {
                            Building *fb = &g->buildings[bIdx];
                            u->cooldown = has_mill_nearby(g, u->owner, fb->tx, fb->ty) ? 16 : 24;
                            u->carryType = 1;
                            int take = fb->foodLeft >= 4 ? 4 : fb->foodLeft;
                            u->carryAmt += (int16_t)take;
                            fb->foodLeft -= (int16_t)take;
                            if (fb->foodLeft <= 0) {
                                fb->active = 0;
                            }
                            if (u->carryAmt >= 12 || fb->foodLeft <= 0) {
                                int drop = find_nearest_dropoff(g, u->owner, 1, u->xFp, u->yFp);
                                if (drop >= 0) {
                                    int dsz = BLD_STATS[g->buildings[drop].type].size;
                                    u->state = USTATE_RETURN;
                                    u->targetEntity = (int16_t)drop;
                                    u->targetXFp = g->buildings[drop].tx * FP_ONE + ((dsz * FP_ONE) >> 1);
                                    u->targetYFp = g->buildings[drop].ty * FP_ONE + ((dsz * FP_ONE) >> 1);
                                } else {
                                    u->state = USTATE_IDLE;
                                }
                            }
                        }
                    } else if (g->resLeft[u->targetTy][u->targetTx] == 0) {
                        if (u->owner != g->localFaction || !try_auto_farm_for_villager(g, u)) {
                            u->state = USTATE_IDLE;
                        }
                    } else if (u->cooldown == 0) {
                        u->cooldown = 24;
                        uint8_t tile = g->tiles[u->targetTy][u->targetTx];
                        u->carryType = (tile == TILE_FOREST) ? 0 : (tile == TILE_BERRY ? 1 : (tile == TILE_GOLD ? 2 : 3));
                        u->carryAmt += 4;
                        if (g->resLeft[u->targetTy][u->targetTx] > 4) g->resLeft[u->targetTy][u->targetTx] -= 4;
                        else {
                            g->resLeft[u->targetTy][u->targetTx] = 0;
                            g->tiles[u->targetTy][u->targetTx] = (g->activeBiome == BIOME_SNOW) ? TILE_SNOW :
                                                                 (g->activeBiome == BIOME_DESERT ? TILE_SAND : TILE_GRASS);
                            render_invalidate_minimap();
                        }
                        if (u->carryAmt >= 12 || g->resLeft[u->targetTy][u->targetTx] == 0) {
                            int drop = find_nearest_dropoff(g, u->owner, u->carryType, u->xFp, u->yFp);
                            if (drop >= 0) {
                                int dsz = BLD_STATS[g->buildings[drop].type].size;
                                u->state = USTATE_RETURN;
                                u->targetEntity = (int16_t)drop;
                                u->targetXFp = g->buildings[drop].tx * FP_ONE + ((dsz * FP_ONE) >> 1);
                                u->targetYFp = g->buildings[drop].ty * FP_ONE + ((dsz * FP_ONE) >> 1);
                            } else {
                                u->state = USTATE_IDLE;
                            }
                        }
                    }
                } else if (u->state == USTATE_RETURN) {
                    FactionState *f = &g->factions[u->owner];
                    int bonus = (u->carryAmt * CIV_DEFS[f->civ].gatherBonusPct) / 100;
                    int amt = u->carryAmt + bonus;
                    if (u->carryType == 0) f->wood += amt;
                    else if (u->carryType == 1) f->food += amt;
                    else if (u->carryType == 2) f->gold += amt;
                    else f->stone += amt;
                    u->carryAmt = 0;
                    int farmIdx = find_farm_at(g, u->owner, u->targetTx, u->targetTy);
                    int nearAn = -1;
                    if (farmIdx < 0 && u->carryType == 1 && g->resLeft[u->targetTy][u->targetTx] == 0) {
                        int bestD = 5 * 5;
                        for (int k = 0; k < MAX_ANIMALS; k++) {
                            if (g->animals[k].active && g->animals[k].foodLeft > 0) {
                                int ax = g->animals[k].xFp >> FP_SHIFT, ay = g->animals[k].yFp >> FP_SHIFT;
                                int d = (ax - u->targetTx) * (ax - u->targetTx) + (ay - u->targetTy) * (ay - u->targetTy);
                                if (d <= bestD) { bestD = d; nearAn = k; }
                            }
                        }
                    }
                    if (farmIdx >= 0) {
                        u->state = USTATE_GATHER;
                        u->targetEntity = (int16_t)(2000 + farmIdx);
                        u->targetXFp = u->targetTx * FP_ONE + FP_ONE / 2;
                        u->targetYFp = u->targetTy * FP_ONE + FP_ONE / 2;
                    } else if (nearAn >= 0) {
                        u->state = USTATE_GATHER;
                        u->targetEntity = (int16_t)(3000 + nearAn);
                        u->targetXFp = g->animals[nearAn].xFp;
                        u->targetYFp = g->animals[nearAn].yFp;
                    } else if (g->resLeft[u->targetTy][u->targetTx] > 0) {
                        u->state = USTATE_GATHER;
                        u->targetEntity = -1;
                        u->targetXFp = u->targetTx * FP_ONE + FP_ONE / 2;
                        u->targetYFp = u->targetTy * FP_ONE + FP_ONE / 2;
                    } else if (u->owner != g->localFaction || !try_auto_farm_for_villager(g, u)) {
                        u->state = USTATE_IDLE;
                    }
                } else if (u->state == USTATE_BUILD) {
                    int bIdx = u->targetEntity;
                    if (bIdx < 0 || bIdx >= MAX_BUILDINGS || !g->buildings[bIdx].active || g->buildings[bIdx].built) {
                        u->state = USTATE_IDLE;
                    } else if (u->cooldown == 0) {
                        u->cooldown = 16;
                        g->buildings[bIdx].buildProg += (int16_t)(10 + (CIV_DEFS[g->factions[u->owner].civ].buildSpeedPct / 4));
                        g->buildings[bIdx].hp += g->buildings[bIdx].maxHp / 10;
                        if (g->buildings[bIdx].hp > g->buildings[bIdx].maxHp) g->buildings[bIdx].hp = g->buildings[bIdx].maxHp;
                        if (g->buildings[bIdx].buildProg >= 100) {
                            g->buildings[bIdx].built = 1;
                            g->buildings[bIdx].hp = g->buildings[bIdx].maxHp;
                            if (g->buildings[bIdx].owner == g->localFaction) {
                                music_play_sfx(SFX_COMPLETE);
                                game_set_status(g, "EDIFICIO LISTO!");
                            }
                            if (g->buildings[bIdx].type == BLD_FARM) {
                                u->state = USTATE_GATHER;
                                u->targetTx = g->buildings[bIdx].tx;
                                u->targetTy = g->buildings[bIdx].ty;
                                u->targetEntity = (int16_t)(2000 + bIdx);
                                u->targetXFp = g->buildings[bIdx].tx * FP_ONE + FP_ONE / 2;
                                u->targetYFp = g->buildings[bIdx].ty * FP_ONE + FP_ONE / 2;
                            } else {
                                u->state = USTATE_IDLE;
                            }
                        }
                    }
                }
            }
        } else if (u->state == USTATE_ATTACK) {
            int32_t txFp = u->xFp, tyFp = u->yFp;
            int valid = 0;
            if (u->targetEntity >= 1000 && u->targetEntity < 1000 + MAX_BUILDINGS) {
                int bIdx = u->targetEntity - 1000;
                if (g->buildings[bIdx].active) {
                    int bsz = BLD_STATS[g->buildings[bIdx].type].size;
                    int32_t minX = g->buildings[bIdx].tx * FP_ONE, maxX = (g->buildings[bIdx].tx + bsz) * FP_ONE;
                    int32_t minY = g->buildings[bIdx].ty * FP_ONE, maxY = (g->buildings[bIdx].ty + bsz) * FP_ONE;
                    txFp = u->xFp < minX ? minX : (u->xFp > maxX ? maxX : u->xFp);
                    tyFp = u->yFp < minY ? minY : (u->yFp > maxY ? maxY : u->yFp);
                    valid = 1;
                }
            } else if (u->targetEntity >= 0 && u->targetEntity < MAX_UNITS && g->units[u->targetEntity].active &&
                       !(g->units[u->targetEntity].state == USTATE_GARRISON && g->units[u->targetEntity].targetEntity >= 1000)) {
                txFp = g->units[u->targetEntity].xFp;
                tyFp = g->units[u->targetEntity].yFp;
                valid = 1;
            }
            if (!valid) {
                u->state = USTATE_IDLE;
            } else {
                int32_t adxIso = (txFp - u->xFp) - (tyFp - u->yFp);
                if (adxIso < -4) u->facingLeft = 1;
                else if (adxIso > 4) u->facingLeft = 0;
                int rng = UNIT_STATS[u->type].rangeFp;
                int rngSq = (rng >> 4) * (rng >> 4) + 120;
                int d = distSqFp(u->xFp, u->yFp, txFp, tyFp);
                if (d > rngSq) {
                    move_unit_with_collision(g, u, txFp, tyFp, spd, -1);
                } else if (u->cooldown == 0) {
                    u->cooldown = 34;
                    int dmg = UNIT_STATS[u->type].atk + g->factions[u->owner].atkUpgrade;
                    if (u->targetEntity >= 1000) {
                        int bIdx = u->targetEntity - 1000;
                        g->buildings[bIdx].hp -= (int16_t)dmg;
                        if (g->buildings[bIdx].owner == g->localFaction && u->owner != g->localFaction) {
                            notify_under_attack(g);
                        }
                        if (g->buildings[bIdx].hp <= 0) {
                            if (g->buildings[bIdx].type == BLD_TC) {
                                ungarrison_tc_units(g, bIdx);
                            }
                            g->buildings[bIdx].active = 0;
                            u->state = USTATE_IDLE;
                        }
                    } else if (rng > FP_ONE) {
                        spawn_projectile(g, u->owner, u->xFp, u->yFp, u->targetEntity, dmg, u->type == UNIT_MANGONEL);
                    } else {
                        int tIdx = u->targetEntity;
                        int netDmg = dmg - g->factions[g->units[tIdx].owner].armUpgrade;
                        if (netDmg < 1) netDmg = 1;
                        g->units[tIdx].hp -= (int16_t)netDmg;
                        if (g->units[tIdx].owner == g->localFaction && u->owner != g->localFaction) {
                            notify_under_attack(g);
                        }
                        if (g->units[tIdx].hp <= 0) {
                            g->units[tIdx].active = 0;
                            g->factions[u->owner].kills++;
                            u->state = USTATE_IDLE;
                        }
                    }
                }
            }
        }

        if ((g->frameCount & 1) == (i & 1)) {
            for (int j = i + 1; j < MAX_UNITS; j++) {
                Unit *v = &g->units[j];
                if (!v->active || (v->state == USTATE_GARRISON && v->targetEntity >= 1000)) continue;
                int32_t sdx = v->xFp - u->xFp;
                int32_t sdy = v->yFp - u->yFp;
                int sd = (sdx >> 4) * (sdx >> 4) + (sdy >> 4) * (sdy >> 4);
                if (sd < 80) {
                    int32_t px = (sdx == 0 && sdy == 0) ? 10 : (sdx > 0 ? 8 : (sdx < 0 ? -8 : 0));
                    int32_t py = (sdy > 0 ? 8 : (sdy < 0 ? -8 : 0));
                    if (!is_point_blocked_for(g, u, u->xFp - px, u->yFp - py, -1)) {
                        u->xFp -= px; u->yFp -= py;
                    }
                    if (!is_point_blocked_for(g, v, v->xFp + px, v->yFp + py, -1)) {
                        v->xFp += px; v->yFp += py;
                    }
                }
            }
        }
    }

    step_animals(g);

    if ((g->frameCount % 60) == 15 && g->ecoPreset != ECO_MANUAL) {
        apply_eco_preset_now(g, g->localFaction, 0);
    }
    if ((g->frameCount & 31) == 0 && g->autoExplore) {
        step_auto_explore(g);
    }

    if ((g->frameCount & 7) == 0) update_fog_and_pop(g);
    if (g->lan.state != LAN_PLAYING) {
        if (g->rivalCount >= 1) step_ai(g, FACTION_AI1);
        if (g->rivalCount >= 2) step_ai(g, FACTION_AI2);
    }

    if ((g->frameCount & 7) == 0) {
        int myTcAlive = 0, enemyTcAlive = 0;
        for (int i = 0; i < MAX_BUILDINGS; i++) {
            if (!g->buildings[i].active || g->buildings[i].type != BLD_TC) continue;
            if (g->buildings[i].owner == g->localFaction) myTcAlive++;
            else enemyTcAlive++;
        }
        if (myTcAlive == 0) {
            g->gameOver = 1;
            g->playerWon = 0;
            g->spectateWorld = 0;
            g->gameOverSel = 0;
            game_set_status(g, "PERDISTE - CU DESTRUIDO");
        } else if (g->rivalCount >= 1 && enemyTcAlive == 0) {
            g->gameOver = 1;
            g->playerWon = 1;
            g->spectateWorld = 0;
            g->gameOverSel = 0;
            game_set_status(g, "!VICTORIA!");
        }
    }
}
