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
    {"EXPLORADOR",  55,  4, FP_ONE,      21,  80,  0,  0, 200, 0},
    {"CABALLERO",  110, 12, FP_ONE,      18,  60,  0, 75, 250, 0},
    {"UNICA",      135, 16, 2 * FP_ONE,  16,  70,  0, 65, 270, 0},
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
    {"MURO",       320, 1,   0,   5, 0, 0, 0,          0}
};

static uint32_t rngState = 0x13579BDFu;
static uint32_t nextRand(void) {
    rngState = rngState * 1664525u + 1013904223u;
    return rngState;
}

static int absI(int v) { return v < 0 ? -v : v; }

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

void game_tile_to_screen(const GameState *g, int32_t txFp, int32_t tyFp, int *sx, int *sy) {
    int32_t isoX = ((txFp - tyFp) * (ISO_TW / 2)) >> FP_SHIFT;
    int32_t isoY = ((txFp + tyFp) * (ISO_TH / 2)) >> FP_SHIFT;
    *sx = isoX - g->camX + (DS_W / 2);
    *sy = isoY - g->camY + (DS_H / 2);
}

void game_screen_to_tile(const GameState *g, int sx, int sy, int32_t *txFp, int32_t *tyFp) {
    int wx = sx - (DS_W / 2) + g->camX;
    int wy = sy - (DS_H / 2) + g->camY;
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
            if (dx * dx + dy * dy <= rad * rad) {
                g->fog[y][x] = 2;
            }
        }
    }
}

static void update_fog_and_pop(GameState *g) {
    for (int y = 0; y < MAP_SIZE; y++) {
        for (int x = 0; x < MAP_SIZE; x++) {
            if (g->fog[y][x] == 2) g->fog[y][x] = 1;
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
        if (ow == g->localFaction) {
            int rad = (g->units[i].type == UNIT_SCOUT) ? 9 : 6;
            reveal_fog(g, g->units[i].xFp >> FP_SHIFT, g->units[i].yFp >> FP_SHIFT, rad);
        }
    }
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (!g->buildings[i].active) continue;
        uint8_t ow = g->buildings[i].owner;
        if (g->buildings[i].built) {
            g->factions[ow].popCap += BLD_STATS[g->buildings[i].type].popBonus;
        }
        if (ow == g->localFaction) {
            reveal_fog(g, g->buildings[i].tx, g->buildings[i].ty, 8);
        }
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
    uint8_t isDsi = g->isDsiHardware;
    uint8_t onBot = g->gameOnBottom;
    MapType savedMap = g->menuMap < MAP_COUNT ? g->menuMap : MAP_PLAINS;
    CivId savedCiv = g->menuCiv < CIV_COUNT ? g->menuCiv : CIV_FRANKS;
    LanSession savedLan = g->lan;
    memset(g, 0, sizeof(GameState));
    g->isDsiHardware = isDsi;
    g->gameOnBottom = onBot;
    g->lan = savedLan;
    g->inMenu = 1;
    g->rivalCount = 1;
    g->menuOption = MENU_OPT_SOLO_1;
    g->menuCiv = savedCiv;
    g->menuMap = savedMap;
    g->buildPlaceType = -1;
    g->selectedBuilding = -1;
    g->cursorX = DS_W / 2;
    g->cursorY = DS_H / 2;
    g->hasSaveFile = game_check_save_exists();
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
        if (gx > 1 && gy > 1) { g->tiles[gy][gx] = TILE_GOLD; g->resLeft[gy][gx] = 600; }
        int sx = bx + 4, sy = by - 2 + k;
        if (sx < MAP_SIZE - 2 && sy > 1) { g->tiles[sy][sx] = TILE_STONE; g->resLeft[sy][sx] = 500; }
        int fx = bx - 3 + k, fy = by + 4;
        if (fx > 1 && fy < MAP_SIZE - 2) { g->tiles[fy][fx] = TILE_BERRY; g->resLeft[fy][fx] = 250; }
    }
}

static void clear_base_zone(GameState *g, int bx, int by, uint8_t groundTile) {
    for (int dy = -6; dy <= 6; dy++) {
        for (int dx = -6; dx <= 6; dx++) {
            int x = bx + dx;
            int y = by + dy;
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
    uint8_t isDsi = g->isDsiHardware;
    CivId chosen = g->menuCiv;
    MapType mtype = (mapType < MAP_COUNT) ? mapType : MAP_PLAINS;
    LanSession savedLan = g->lan;

    memset(g, 0, sizeof(GameState));
    g->inMenu = 0;
    g->rivalCount = rivals;
    g->gameOnBottom = onBot;
    g->localFaction = localFac;
    g->isDsiHardware = isDsi;
    g->menuCiv = chosen;
    g->menuMap = mtype;
    g->lan = savedLan;
    g->buildPlaceType = -1;
    g->selectedBuilding = -1;
    g->cursorX = DS_W / 2;
    g->cursorY = DS_H / 2;

    rngState = seed;
    uint8_t baseTile = (mtype == MAP_SNOW) ? TILE_SNOW : TILE_GRASS;

    for (int y = 0; y < MAP_SIZE; y++) {
        for (int x = 0; x < MAP_SIZE; x++) {
            g->tiles[y][x] = baseTile;
            uint32_t r = nextRand() % 100;
            int sum = x + y;
            int diff = x - y;

            if (x <= 1 || y <= 1 || x >= MAP_SIZE - 2 || y >= MAP_SIZE - 2) {
                g->tiles[y][x] = TILE_WATER;
            } else if (mtype == MAP_ISLANDS) {
                int inChannel = (sum >= 55 && sum <= 71);
                int cross1 = absI(diff - 16) <= 2;
                int cross2 = absI(diff + 16) <= 2;
                if (x <= 3 || y <= 3 || x >= MAP_SIZE - 4 || y >= MAP_SIZE - 4) {
                    g->tiles[y][x] = TILE_WATER;
                } else if (inChannel && !cross1 && !cross2) {
                    g->tiles[y][x] = TILE_WATER;
                } else if (inChannel && (cross1 || cross2)) {
                    g->tiles[y][x] = TILE_DIRT;
                } else if (r < 12) {
                    g->tiles[y][x] = TILE_FOREST; g->resLeft[y][x] = 150;
                } else if (r < 14) {
                    g->tiles[y][x] = TILE_GOLD;   g->resLeft[y][x] = 600;
                } else if (r < 16) {
                    g->tiles[y][x] = TILE_STONE;  g->resLeft[y][x] = 450;
                } else if (r < 18) {
                    g->tiles[y][x] = TILE_BERRY;  g->resLeft[y][x] = 200;
                }
            } else if (mtype == MAP_PASS) {
                int onRidge = (sum >= 59 && sum <= 65);
                int pass1 = absI(diff) <= 3;
                int pass2 = (absI(diff - 22) <= 2 || absI(diff + 22) <= 2);
                if (onRidge && !pass1 && !pass2) {
                    g->tiles[y][x] = TILE_ROCK;
                } else if ((x <= 6 && y >= MAP_SIZE - 11) || (y <= 6 && x >= MAP_SIZE - 11)) {
                    g->tiles[y][x] = TILE_WATER;
                } else if (r < 13) {
                    g->tiles[y][x] = TILE_FOREST; g->resLeft[y][x] = 150;
                } else if (r < 15) {
                    g->tiles[y][x] = TILE_GOLD;   g->resLeft[y][x] = 600;
                } else if (r < 18) {
                    g->tiles[y][x] = TILE_STONE;  g->resLeft[y][x] = 480;
                } else if (r < 20) {
                    g->tiles[y][x] = TILE_BERRY;  g->resLeft[y][x] = 200;
                }
            } else if (mtype == MAP_SNOW) {
                int dx1 = x - 14, dy1 = y - 14;
                int dx2 = x - 50, dy2 = y - 50;
                int dxc = x - 32, dyc = y - 32;
                if (dxc * dxc + dyc * dyc <= 30 || dx1 * dx1 + dy1 * dy1 <= 20 || dx2 * dx2 + dy2 * dy2 <= 20) {
                    g->tiles[y][x] = TILE_WATER;
                } else if (r < 14) {
                    g->tiles[y][x] = TILE_FOREST; g->resLeft[y][x] = 150;
                } else if (r < 16) {
                    g->tiles[y][x] = TILE_GOLD;   g->resLeft[y][x] = 600;
                } else if (r < 19) {
                    g->tiles[y][x] = TILE_STONE;  g->resLeft[y][x] = 480;
                } else if (r < 21) {
                    g->tiles[y][x] = TILE_BERRY;  g->resLeft[y][x] = 200;
                } else if (r < 26) {
                    g->tiles[y][x] = TILE_ROCK;
                }
            } else {
                // MAP_PLAINS
                if (x > 26 && x < 38 && y > 26 && y < 38) {
                    g->tiles[y][x] = TILE_WATER;
                } else if (r < 13) {
                    g->tiles[y][x] = TILE_FOREST; g->resLeft[y][x] = 150;
                } else if (r < 15) {
                    g->tiles[y][x] = TILE_GOLD;   g->resLeft[y][x] = 600;
                } else if (r < 17) {
                    g->tiles[y][x] = TILE_STONE;  g->resLeft[y][x] = 450;
                } else if (r < 19) {
                    g->tiles[y][x] = TILE_BERRY;  g->resLeft[y][x] = 200;
                }
            }
        }
    }

    // Add sandy shoreline bordering water (non-snow maps)
    if (mtype != MAP_SNOW) {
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
        setup_base(g, FACTION_AI1, p2Civ, 50, 10);
    }
    if (rivals >= 2) {
        clear_base_zone(g, 50, 50, baseTile);
        setup_base(g, FACTION_AI2, (CivId)((p1Civ + 6) % CIV_COUNT), 50, 50);
    }

    render_invalidate_minimap();
    update_fog_and_pop(g);
    game_center_on_tc(g);
    clamp_camera(g);
    game_set_status(g, g->lan.state == LAN_PLAYING ? "LAN CONECTADO!" :
                       (mtype == MAP_SNOW ? "MAPA: NIEVE!" : "A CONQUISTAR!"));
}

void game_start_match_seeded(GameState *g, CivId p1Civ, CivId p2Civ, uint32_t seed) {
    game_start_match_full(g, p1Civ, p2Civ, g->menuMap, seed);
}

void game_start_match(GameState *g) {
    g->localFaction = FACTION_PLAYER;
    CivId p2 = (CivId)((g->menuCiv + 3) % CIV_COUNT);
    game_start_match_full(g, g->menuCiv, p2, g->menuMap, 0x2468ACE1u + (uint32_t)g->menuCiv * 97u);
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

static void queue_unit_for(GameState *g, uint8_t actor, int bIdx, UnitType uType) {
    if (bIdx < 0 || bIdx >= MAX_BUILDINGS || !g->buildings[bIdx].active) return;
    Building *b = &g->buildings[bIdx];
    if (b->owner != actor) return;
    FactionState *f = &g->factions[b->owner];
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

static void queue_special_for(GameState *g, uint8_t actor, int bIdx, int code) {
    if (bIdx < 0 || bIdx >= MAX_BUILDINGS || !g->buildings[bIdx].active) return;
    Building *b = &g->buildings[bIdx];
    if (b->owner != actor || b->queueType >= 0) return;
    FactionState *f = &g->factions[b->owner];

    if (code == 100) {
        if (f->age >= AGE_IMPERIAL) return;
        int foodNeed = 450 + (int)f->age * 280;
        int goldNeed = (int)f->age * 180;
        if (f->civ == CIV_ITALIANS) {
            foodNeed = (foodNeed * 85) / 100;
            goldNeed = (goldNeed * 85) / 100;
        }
        if (f->food < foodNeed || f->gold < goldNeed) {
            if (actor == g->localFaction) game_set_status(g, "FALTA COMIDA/ORO");
            return;
        }
        f->food -= foodNeed;
        f->gold -= goldNeed;
        b->queueType = 100;
        b->queueTimer = 260;
        if (actor == g->localFaction) game_set_status(g, "AVANZANDO EDAD!");
    } else if (code == 101 || code == 102) {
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
    int tx = txFp >> FP_SHIFT;
    int ty = tyFp >> FP_SHIFT;
    if (tx < 0) tx = 0;
    if (ty < 0) ty = 0;
    if (tx >= MAP_SIZE) tx = MAP_SIZE - 1;
    if (ty >= MAP_SIZE) ty = MAP_SIZE - 1;

    int enemyUnit = -1;
    for (int i = 0; i < MAX_UNITS; i++) {
        if (g->units[i].active && g->units[i].owner != actor) {
            if (distSqFp(txFp, tyFp, g->units[i].xFp, g->units[i].yFp) < (18 * 18)) {
                enemyUnit = i;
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

    for (int idx = 0; idx < unitCount; idx++) {
        int ui = unitList[idx];
        if (ui < 0 || ui >= MAX_UNITS) continue;
        Unit *u = &g->units[ui];
        if (!u->active || u->owner != actor) continue;
        movedAny = 1;
        if (enemyUnit >= 0 && !forceAttack) {
            u->state = USTATE_ATTACK;
            u->targetEntity = (int16_t)enemyUnit;
        } else if (targetBld >= 0 && g->buildings[targetBld].owner != actor) {
            u->state = USTATE_ATTACK;
            u->targetEntity = (int16_t)(1000 + targetBld);
        } else if (u->type == UNIT_VILLAGER && targetBld >= 0 &&
                   g->buildings[targetBld].owner == actor && !g->buildings[targetBld].built) {
            u->state = USTATE_BUILD;
            u->targetEntity = (int16_t)targetBld;
            u->targetXFp = g->buildings[targetBld].tx * FP_ONE;
            u->targetYFp = g->buildings[targetBld].ty * FP_ONE;
        } else if (u->type == UNIT_VILLAGER && isRes && g->resLeft[ty][tx] > 0 && !forceAttack) {
            u->state = USTATE_GATHER;
            u->targetTx = (int16_t)tx;
            u->targetTy = (int16_t)ty;
            u->targetXFp = tx * FP_ONE + (FP_ONE / 2);
            u->targetYFp = ty * FP_ONE + (FP_ONE / 2);
        } else {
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
        game_set_status(g, enemyUnit >= 0 ? "ATACANDO!" : (isRes ? "RECOLECTANDO" : "EN MARCHA"));
    }
}

uint8_t game_can_place_building(const GameState *g, BuildingType bt, int tx, int ty) {
    if (bt < 0 || bt >= BLD_TYPE_COUNT) return 0;
    int sz = BLD_STATS[bt].size;
    if (tx < 1 || ty < 1 || tx + sz > MAP_SIZE - 1 || ty + sz > MAP_SIZE - 1) return 0;

    uint8_t hasWater = 0;
    for (int dy = 0; dy < sz; dy++) {
        for (int dx = 0; dx < sz; dx++) {
            int cx = tx + dx;
            int cy = ty + dy;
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
                        g->tiles[cy][cx] == TILE_WATER) {
                        hasWater = 1;
                    }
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
    if (!game_can_place_building(g, bt, tx, ty)) {
        if (actor == g->localFaction) game_set_status(g, "TERRENO INVALIDO");
        return;
    }
    FactionState *f = &g->factions[actor];
    if (f->wood < BLD_STATS[bt].costWood || f->stone < BLD_STATS[bt].costStone) {
        if (actor == g->localFaction) game_set_status(g, "FALTAN RECURSOS");
        return;
    }
    f->wood -= BLD_STATS[bt].costWood;
    f->stone -= BLD_STATS[bt].costStone;
    int bIdx = spawn_building(g, actor, bt, tx, ty, 0);
    if (bIdx >= 0) {
        for (int idx = 0; idx < unitCount; idx++) {
            int ui = unitList[idx];
            if (ui >= 0 && ui < MAX_UNITS && g->units[ui].active &&
                g->units[ui].owner == actor && g->units[ui].type == UNIT_VILLAGER) {
                g->units[ui].state = USTATE_BUILD;
                g->units[ui].targetEntity = (int16_t)bIdx;
                g->units[ui].targetXFp = tx * FP_ONE;
                g->units[ui].targetYFp = ty * FP_ONE;
            }
        }
        if (actor == g->localFaction) game_set_status(g, "CONSTRUYENDO!");
    }
}

static int gather_selected_units(const GameState *g, uint8_t *outList) {
    int cnt = 0;
    for (int i = 0; i < MAX_UNITS && cnt < EMP_MAX_CMD_UNITS; i++) {
        if (g->units[i].active && g->units[i].owner == g->localFaction && g->units[i].selected) {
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
        if (g->units[i].active && distSqFp(txFp, tyFp, g->units[i].xFp, g->units[i].yFp) < 200) {
            snprintf(g->hoverMsg, sizeof(g->hoverMsg), "%s", UNIT_STATS[g->units[i].type].name);
            return;
        }
    }
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (g->buildings[i].active) {
            int sz = BLD_STATS[g->buildings[i].type].size;
            if (tx >= g->buildings[i].tx && tx < g->buildings[i].tx + sz &&
                ty >= g->buildings[i].ty && ty < g->buildings[i].ty + sz) {
                snprintf(g->hoverMsg, sizeof(g->hoverMsg), "%s", BLD_STATS[g->buildings[i].type].name);
                return;
            }
        }
    }
    if (tx >= 0 && tx < MAP_SIZE && ty >= 0 && ty < MAP_SIZE && g->fog[ty][tx] > 0) {
        uint8_t t = g->tiles[ty][tx];
        if (t == TILE_FOREST) snprintf(g->hoverMsg, sizeof(g->hoverMsg), "MADERA");
        else if (t == TILE_BERRY) snprintf(g->hoverMsg, sizeof(g->hoverMsg), "BAYAS");
        else if (t == TILE_GOLD) snprintf(g->hoverMsg, sizeof(g->hoverMsg), "ORO");
        else if (t == TILE_STONE) snprintf(g->hoverMsg, sizeof(g->hoverMsg), "PIEDRA");
        else if (t == TILE_WATER) snprintf(g->hoverMsg, sizeof(g->hoverMsg), "AGUA");
        else if (t == TILE_ROCK)  snprintf(g->hoverMsg, sizeof(g->hoverMsg), "ROCA");
        else if (t == TILE_SNOW)  snprintf(g->hoverMsg, sizeof(g->hoverMsg), "NIEVE");
    }
}

static void step_ai(GameState *g, uint8_t owner) {
    FactionState *f = &g->factions[owner];
    f->aiTimer++;
    if (f->aiTimer < 90) return;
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
        int hx = g->buildings[tcIdx].tx + (int)(nextRand() % 7) - 3;
        int hy = g->buildings[tcIdx].ty + (int)(nextRand() % 7) - 3;
        if (hx > 2 && hy > 2 && hx < MAP_SIZE - 3 && hy < MAP_SIZE - 3 &&
            (g->tiles[hy][hx] == TILE_GRASS || g->tiles[hy][hx] == TILE_SNOW)) {
            f->wood -= 25;
            spawn_building(g, owner, BLD_HOUSE, hx, hy, 1);
        }
    }

    if (vilCount < 6 && g->buildings[tcIdx].queueType < 0 && f->food >= 50) {
        queue_unit_for(g, owner, tcIdx, UNIT_VILLAGER);
    }

    int barIdx = -1;
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (g->buildings[i].active && g->buildings[i].owner == owner && g->buildings[i].type == BLD_BARRACKS) {
            barIdx = i;
            break;
        }
    }
    if (barIdx < 0 && f->wood >= 175) {
        f->wood -= 175;
        int bx = g->buildings[tcIdx].tx - 3;
        int by = g->buildings[tcIdx].ty + 2;
        if (bx < 2) bx = 2;
        if (by > MAP_SIZE - 4) by = MAP_SIZE - 4;
        barIdx = spawn_building(g, owner, BLD_BARRACKS, bx, by, 1);
    }
    if (barIdx >= 0 && g->buildings[barIdx].queueType < 0 && f->food >= 60 && f->gold >= 20) {
        queue_unit_for(g, owner, barIdx, (f->age >= AGE_CASTLE && f->gold >= 75) ? UNIT_KNIGHT : UNIT_MILITIA);
    }

    if (milCount >= 4 + f->aiWave) {
        int ptIdx = find_nearest_tc(g, FACTION_PLAYER, g->buildings[tcIdx].tx * FP_ONE, g->buildings[tcIdx].ty * FP_ONE);
        if (ptIdx >= 0) {
            f->aiWave++;
            for (int i = 0; i < MAX_UNITS; i++) {
                if (g->units[i].active && g->units[i].owner == owner && g->units[i].type != UNIT_VILLAGER) {
                    g->units[i].state = USTATE_ATTACK;
                    g->units[i].targetEntity = (int16_t)(1000 + ptIdx);
                }
            }
        }
    }
}

#define SAVE_MAGIC 0x56534D45u // "EMSV"
#define SAVE_VERSION 1u
#define SAVE_PATH_COUNT 7

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint8_t rivalCount;
    uint8_t localFaction;
    CivId menuCiv;
    uint8_t touchActionMode;
    uint8_t mapType;
    int camX;
    int camY;
    int32_t frameCount;
    uint8_t tiles[MAP_SIZE][MAP_SIZE];
    uint16_t resLeft[MAP_SIZE][MAP_SIZE];
    uint8_t fog[MAP_SIZE][MAP_SIZE];
    FactionState factions[3];
    Unit units[MAX_UNITS];
    Building buildings[MAX_BUILDINGS];
    Projectile proj[MAX_PROJ];
} SaveFileV1;

static const char *SAVE_PATHS[SAVE_PATH_COUNT] = {
    "sd:/EMPDS/save.bin",
    "fat:/EMPDS/save.bin",
    "EMPDS/save.bin",
    "/EMPDS/save.bin",
    "sd:/empires_save.bin",
    "fat:/empires_save.bin",
    "empires_save.bin"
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

uint8_t game_check_save_exists(void) {
    if (!textures_ensure_fat()) return 0;
    for (int i = 0; i < SAVE_PATH_COUNT; i++) {
        FILE *f = fopen(SAVE_PATHS[i], "rb");
        if (f) {
            uint32_t hdr[2] = {0, 0};
            size_t r = fread(hdr, sizeof(uint32_t), 2, f);
            fclose(f);
            if (r == 2 && hdr[0] == SAVE_MAGIC && hdr[1] == SAVE_VERSION) return 1;
        }
    }
    return 0;
}

uint8_t game_save_sd(GameState *g) {
    if (!textures_ensure_fat()) {
        game_set_status(g, "SIN TARJETA SD");
        return 0;
    }

    SaveFileV1 *sv = (SaveFileV1 *)calloc(1, sizeof(SaveFileV1));
    if (!sv) {
        game_set_status(g, "SIN MEMORIA SAVE");
        return 0;
    }

    mkdir("sd:/EMPDS", 0777);
    mkdir("fat:/EMPDS", 0777);
    mkdir("EMPDS", 0777);
    mkdir("/EMPDS", 0777);

    sv->magic = SAVE_MAGIC;
    sv->version = SAVE_VERSION;
    sv->rivalCount = g->rivalCount;
    sv->localFaction = g->localFaction;
    sv->menuCiv = g->menuCiv;
    sv->touchActionMode = g->touchActionMode;
    sv->mapType = (uint8_t)g->menuMap;
    sv->camX = g->camX;
    sv->camY = g->camY;
    sv->frameCount = g->frameCount;
    memcpy(sv->tiles, g->tiles, sizeof(sv->tiles));
    memcpy(sv->resLeft, g->resLeft, sizeof(sv->resLeft));
    memcpy(sv->fog, g->fog, sizeof(sv->fog));
    memcpy(sv->factions, g->factions, sizeof(sv->factions));
    memcpy(sv->units, g->units, sizeof(sv->units));
    memcpy(sv->buildings, g->buildings, sizeof(sv->buildings));
    memcpy(sv->proj, g->proj, sizeof(sv->proj));

    for (int i = 0; i < SAVE_PATH_COUNT; i++) {
        FILE *f = fopen(SAVE_PATHS[i], "wb");
        if (!f) continue;
        int ok = write_all_chunks(f, sv, sizeof(SaveFileV1));
        fclose(f);
        if (ok) {
            // Verify header persisted cleanly to SD
            FILE *vf = fopen(SAVE_PATHS[i], "rb");
            if (vf) {
                uint32_t hdr[2] = {0, 0};
                size_t vr = fread(hdr, sizeof(uint32_t), 2, vf);
                fclose(vf);
                if (vr == 2 && hdr[0] == SAVE_MAGIC && hdr[1] == SAVE_VERSION) {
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
    if (!textures_ensure_fat()) {
        game_set_status(g, "SIN TARJETA SD");
        return 0;
    }

    SaveFileV1 *sv = (SaveFileV1 *)calloc(1, sizeof(SaveFileV1));
    if (!sv) {
        game_set_status(g, "SIN MEMORIA CARGA");
        return 0;
    }

    int loadedOk = 0;
    int foundAny = 0;
    for (int i = 0; i < SAVE_PATH_COUNT; i++) {
        FILE *f = fopen(SAVE_PATHS[i], "rb");
        if (!f) continue;
        foundAny = 1;
        int ok = read_all_chunks(f, sv, sizeof(SaveFileV1));
        fclose(f);
        if (ok && sv->magic == SAVE_MAGIC && sv->version == SAVE_VERSION) {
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
    uint8_t isDsi = g->isDsiHardware;
    uint8_t onBot = g->gameOnBottom;
    memset(g, 0, sizeof(GameState));
    g->isDsiHardware = isDsi;
    g->gameOnBottom = onBot;
    g->hasSaveFile = 1;
    g->inMenu = 0;
    g->paused = 0;
    g->buildPlaceType = -1;
    g->selectedBuilding = -1;
    g->cursorX = DS_W / 2;
    g->cursorY = DS_H / 2;

    g->rivalCount = sv->rivalCount <= 2 ? sv->rivalCount : 1;
    g->localFaction = sv->localFaction < 3 ? sv->localFaction : FACTION_PLAYER;
    g->menuCiv = (CivId)((int)sv->menuCiv % CIV_COUNT);
    g->menuMap = (MapType)((int)sv->mapType % MAP_COUNT);
    g->touchActionMode = sv->touchActionMode ? 1 : 0;
    g->camX = sv->camX;
    g->camY = sv->camY;
    g->frameCount = sv->frameCount;
    memcpy(g->tiles, sv->tiles, sizeof(g->tiles));
    memcpy(g->resLeft, sv->resLeft, sizeof(g->resLeft));
    memcpy(g->fog, sv->fog, sizeof(g->fog));
    memcpy(g->factions, sv->factions, sizeof(g->factions));
    memcpy(g->units, sv->units, sizeof(g->units));
    memcpy(g->buildings, sv->buildings, sizeof(g->buildings));
    memcpy(g->proj, sv->proj, sizeof(g->proj));
    free(sv);

    for (int f = 0; f < 3; f++) {
        g->factions[f].civ = (CivId)((int)g->factions[f].civ % CIV_COUNT);
        if ((int)g->factions[f].age > AGE_IMPERIAL) g->factions[f].age = AGE_DARK;
    }
    for (int i = 0; i < MAX_UNITS; i++) {
        if (!g->units[i].active) continue;
        if (g->units[i].owner >= 3 || g->units[i].type >= UNIT_TYPE_COUNT) {
            g->units[i].active = 0;
        }
    }
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (!g->buildings[i].active) continue;
        if (g->buildings[i].owner >= 3 || g->buildings[i].type >= BLD_TYPE_COUNT) {
            g->buildings[i].active = 0;
        }
    }

    render_invalidate_minimap();
    update_fog_and_pop(g);
    game_set_status(g, "PARTIDA CARGADA!");
    return 1;
}

static void execute_pause_action(GameState *g, uint8_t opt) {
    if (opt == 0) {
        g->paused = 0;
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
        if (g->gameOnBottom) lcdMainOnBottom(); else lcdMainOnTop();
        game_set_status(g, g->gameOnBottom ? "JUEGO ABAJO" : "JUEGO ARRIBA");
    } else if (opt == 6) {
        lan_close(&g->lan);
        game_init_menu(g);
    }
}

void game_update(GameState *g, u16 down, u16 held, u16 up, touchPosition touch) {
    if (g->statusTimer > 0) g->statusTimer--;
    if (g->pingTimer > 0) g->pingTimer--;
    if (g->attackSfxCd > 0) g->attackSfxCd--;
    g->frameCount++;

    if (g->inMenu) {
        if (down & KEY_X) {
            g->gameOnBottom = !g->gameOnBottom;
            if (g->gameOnBottom) lcdMainOnBottom(); else lcdMainOnTop();
        }
        if (g->lan.state != LAN_NONE) {
            lan_tick_lobby(&g->lan, g, (uint8_t)g->menuCiv);
            if (down & KEY_B) {
                lan_close(&g->lan);
            } else if ((down & KEY_A) && !g->lan.isHost && g->lan.peerFound) {
                lan_guest_send_join(&g->lan, (uint8_t)g->menuCiv);
                snprintf(g->lan.statusText, sizeof(g->lan.statusText), "ESPERANDO AL HOST...");
            } else if ((down & KEY_START) && g->lan.isHost && g->lan.peerFound) {
                uint32_t seed = 0x2468ACE1u + (uint32_t)g->frameCount;
                g->localFaction = FACTION_PLAYER;
                g->rivalCount = 1;
                uint8_t packedExtra = (uint8_t)((g->lan.peerCiv & 0x0Fu) | (((uint8_t)g->menuMap & 0x0Fu) << 4));
                lan_host_send_start(&g->lan, (uint8_t)g->menuCiv, packedExtra, seed);
                game_start_match_full(g, g->menuCiv, (CivId)g->lan.peerCiv, g->menuMap, seed);
            }
            return;
        }

        if (down & KEY_LEFT)  g->menuCiv = (CivId)((g->menuCiv + CIV_COUNT - 1) % CIV_COUNT);
        if (down & KEY_RIGHT) g->menuCiv = (CivId)((g->menuCiv + 1) % CIV_COUNT);
        if (down & KEY_UP)    g->menuOption = (MenuOption)((g->menuOption + MENU_OPT_COUNT - 1) % MENU_OPT_COUNT);
        if (down & KEY_DOWN)  g->menuOption = (MenuOption)((g->menuOption + 1) % MENU_OPT_COUNT);
        if (down & KEY_Y)     g->menuMap = (MapType)((g->menuMap + 1) % MAP_COUNT);

        uint8_t startPressed = (down & (KEY_START | KEY_A)) ? 1 : 0;
        if (down & KEY_TOUCH) {
            // Bottom menu touch buttons matching render_menu_bottom
            if (touch.py >= 106 && touch.py <= 126) {
                if (touch.px >= 12 && touch.px <= 46) g->menuCiv = (CivId)((g->menuCiv + CIV_COUNT - 1) % CIV_COUNT);
                else if (touch.px >= 210 && touch.px <= 244) g->menuCiv = (CivId)((g->menuCiv + 1) % CIV_COUNT);
            } else if (touch.py >= 130 && touch.py <= 150) {
                if (touch.px >= 12 && touch.px <= 46) g->menuMap = (MapType)((g->menuMap + MAP_COUNT - 1) % MAP_COUNT);
                else if (touch.px >= 210 && touch.px <= 244) g->menuMap = (MapType)((g->menuMap + 1) % MAP_COUNT);
                else if (touch.px > 46 && touch.px < 210) g->menuMap = (MapType)((g->menuMap + 1) % MAP_COUNT);
            } else if (touch.py >= 156 && touch.py <= 184) {
                if (touch.px >= 12 && touch.px <= 112) {
                    g->gameOnBottom = !g->gameOnBottom;
                    if (g->gameOnBottom) lcdMainOnBottom(); else lcdMainOnTop();
                } else if (touch.px >= 120 && touch.px <= 244) {
                    startPressed = 1;
                }
            }
        }
        if (startPressed) {
            if (g->menuOption <= MENU_OPT_SOLO_2) {
                g->rivalCount = (uint8_t)g->menuOption;
                game_start_match(g);
            } else if (g->menuOption == MENU_OPT_LOAD_SD) {
                game_load_sd(g);
            } else if (g->menuOption == MENU_OPT_NIFI_HOST) {
                lan_start_nifi(&g->lan, 1, (uint8_t)g->menuCiv);
            } else if (g->menuOption == MENU_OPT_NIFI_JOIN) {
                lan_start_nifi(&g->lan, 0, (uint8_t)g->menuCiv);
            } else if (g->menuOption == MENU_OPT_LAN_HOST) {
                lan_start_connect(&g->lan, 1, (uint8_t)g->menuCiv);
            } else {
                lan_start_connect(&g->lan, 0, (uint8_t)g->menuCiv);
            }
        }
        return;
    }

    // In-game LAN tick
    if (g->lan.state == LAN_PLAYING) {
        lan_tick_match(&g->lan, g);
    }

    if (down & KEY_X) {
        g->gameOnBottom = !g->gameOnBottom;
        if (g->gameOnBottom) lcdMainOnBottom(); else lcdMainOnTop();
        game_set_status(g, g->gameOnBottom ? "JUEGO ABAJO" : "JUEGO ARRIBA");
    }
    if (down & KEY_START) {
        g->paused = !g->paused;
        g->pauseSel = 0;
        game_set_status(g, g->paused ? "MENU PAUSA" : "REANUDADO");
        return;
    }
    if (g->paused) {
        if (down & KEY_UP)   g->pauseSel = (uint8_t)((g->pauseSel + 6) % 7);
        if (down & KEY_DOWN) g->pauseSel = (uint8_t)((g->pauseSel + 1) % 7);
        if (down & KEY_B)    execute_pause_action(g, 0);
        else if (down & KEY_A) execute_pause_action(g, g->pauseSel);
        else if (down & KEY_TOUCH) {
            // 7 pause rows drawn at x: 46..210, y: 38 + i * 19 (h=17)
            if (touch.px >= 46 && touch.px <= 210 && touch.py >= 38 && touch.py < 38 + 7 * 19) {
                int opt = (touch.py - 38) / 19;
                if (opt >= 0 && opt < 7) {
                    g->pauseSel = (uint8_t)opt;
                    execute_pause_action(g, (uint8_t)opt);
                }
            }
        }
        if (g->lan.state != LAN_PLAYING) return;
    }
    if (g->gameOver) {
        if (down & (KEY_A | KEY_START)) {
            lan_close(&g->lan);
            game_init_menu(g);
        }
        return;
    }
    if (down & KEY_Y) game_center_on_tc(g);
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

    // D-Pad: SELECT+D-Pad pans fast; otherwise Top-Screen moves cursor with edge-pan, Bottom-Screen pans camera
    int panSpeed = 10;
    int curSpeed = 4;
    if ((held & KEY_SELECT) || g->gameOnBottom) {
        if (held & (KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN)) {
            if (held & KEY_SELECT) g->selectHeldUsed = 1;
            if (held & KEY_LEFT)  g->camX -= panSpeed;
            if (held & KEY_RIGHT) g->camX += panSpeed;
            if (held & KEY_UP)    g->camY -= panSpeed;
            if (held & KEY_DOWN)  g->camY += panSpeed;
        }
    } else {
        if (held & KEY_LEFT)  { if (g->cursorX > 24) g->cursorX -= curSpeed; else g->camX -= panSpeed; }
        if (held & KEY_RIGHT) { if (g->cursorX < DS_W - 24) g->cursorX += curSpeed; else g->camX += panSpeed; }
        if (held & KEY_UP)    { if (g->cursorY > 24) g->cursorY -= curSpeed; else g->camY -= panSpeed; }
        if (held & KEY_DOWN)  { if (g->cursorY < DS_H - 24) g->cursorY += curSpeed; else g->camY += panSpeed; }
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

            // Check friendly unit directly under cursor first -> Select with A!
            int hitU = -1;
            for (int i = 0; i < MAX_UNITS; i++) {
                if (g->units[i].active && g->units[i].owner == g->localFaction &&
                    distSqFp(txFp, tyFp, g->units[i].xFp, g->units[i].yFp) < 260) {
                    hitU = i;
                    break;
                }
            }

            if (hitU >= 0) {
                if (g->units[hitU].selected && (g->frameCount - g->lastAFrame) < 28) {
                    // Double-tap A: select nearby friendly group within 4.5 tiles
                    int grpCnt = 0;
                    for (int i = 0; i < MAX_UNITS; i++) {
                        if (g->units[i].active && g->units[i].owner == g->localFaction &&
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
                // Check friendly building under cursor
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
                if (hitB >= 0 && !(hasVil && !g->buildings[hitB].built)) {
                    for (int i = 0; i < MAX_UNITS; i++) g->units[i].selected = 0;
                    g->selectedBuilding = hitB;
                    game_set_status(g, BLD_STATS[g->buildings[hitB].type].name);
                } else if (selCnt > 0) {
                    dispatch_order_local(g, txFp, tyFp, g->touchActionMode);
                }
            }
        }
    }

    // Touch handling
    if (!g->gameOnBottom) {
        // Continuous tap or stylus drag anywhere on the 72x72 minimap moves camera immediately
        if (((down | held) & KEY_TOUCH) &&
            touch.px >= 2 && touch.px <= 78 && touch.py >= 18 && touch.py <= 94) {
            int mtx = ((touch.px - 4) * MAP_SIZE) / 72;
            int mty = ((touch.py - 20) * MAP_SIZE) / 72;
            if (mtx < 0) mtx = 0;
            if (mtx >= MAP_SIZE) mtx = MAP_SIZE - 1;
            if (mty < 0) mty = 0;
            if (mty >= MAP_SIZE) mty = MAP_SIZE - 1;
            g->camX = (mtx - mty) * (ISO_TW / 2);
            g->camY = (mtx + mty) * (ISO_TH / 2);
            clamp_camera(g);
        } else if (down & KEY_TOUCH) {
            if (touch.py >= 164 && touch.py <= 188) {
                if (touch.px < 62) game_select_idle_villager(g);
                else if (touch.px < 124) game_center_on_tc(g);
                else if (touch.px < 190) g->buildMenuOpen = !g->buildMenuOpen;
                else {
                    g->gameOnBottom = 1;
                    lcdMainOnBottom();
                    game_set_status(g, "JUEGO ABAJO");
                }
            } else if (touch.px >= 84 && touch.py >= 28 && touch.py < 160) {
                int col = (touch.px - 84) / 82;
                int row = (touch.py - 28) / 30;
                int idx = row * 2 + col;
                if (g->buildMenuOpen) {
                    if (idx == 7) {
                        g->buildPage = (g->buildPage + 1) & 1;
                    } else {
                        int bId = g->buildPage * 7 + idx;
                        if (bId >= 0 && bId < BLD_TYPE_COUNT) {
                            g->buildPlaceType = (int8_t)bId;
                            g->buildMenuOpen = 0;
                            game_set_status(g, "PREVISUALIZA + A");
                        }
                    }
                } else if (g->selectedBuilding >= 0 && g->buildings[g->selectedBuilding].active &&
                           g->buildings[g->selectedBuilding].owner == g->localFaction) {
                    Building *sb = &g->buildings[g->selectedBuilding];
                    if (sb->type == BLD_TC) {
                        if (idx == 0) dispatch_queue_unit_local(g, g->selectedBuilding, UNIT_VILLAGER);
                        else if (idx == 1) dispatch_queue_special_local(g, g->selectedBuilding, 100);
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
                    if (!g->units[i].active || g->units[i].owner != g->localFaction) continue;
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
                    if (g->units[i].active && g->units[i].owner == g->localFaction) {
                        if (distSqFp(txFp, tyFp, g->units[i].xFp, g->units[i].yFp) < 240) {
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
                    if (hitBld >= 0) {
                        for (int i = 0; i < MAX_UNITS; i++) g->units[i].selected = 0;
                        g->selectedBuilding = hitBld;
                    } else {
                        dispatch_order_local(g, txFp, tyFp, g->touchActionMode);
                    }
                }
            }
        }
    }

    // If LAN Guest, Host sends authoritative simulation; Guest only pans/selects/updates fog
    if (g->lan.state == LAN_PLAYING && !g->lan.isHost) {
        if ((g->frameCount & 7) == 0) update_fog_and_pop(g);
        return;
    }

    if (g->paused) return;

    // Projectiles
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

    // Buildings & Training
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        Building *b = &g->buildings[i];
        if (!b->active) continue;
        if (b->built && b->queueType >= 0) {
            b->queueTimer--;
            if (b->queueTimer <= 0) {
                if (b->queueType == 100) {
                    if (g->factions[b->owner].age < AGE_IMPERIAL) {
                        g->factions[b->owner].age++;
                        if (b->owner == g->localFaction) game_set_status(g, "NUEVA EDAD!");
                    }
                } else if (b->queueType == 101) {
                    g->factions[b->owner].atkUpgrade++;
                } else if (b->queueType == 102) {
                    g->factions[b->owner].armUpgrade++;
                } else {
                    spawn_unit(g, b->owner, (UnitType)b->queueType,
                               (b->tx + 1) * FP_ONE, (b->ty + BLD_STATS[b->type].size) * FP_ONE + 64);
                }
                b->queueType = -1;
            }
        }
        if (b->built && BLD_STATS[b->type].atk > 0) {
            if (b->atkCooldown > 0) b->atkCooldown--;
            else {
                int rngSq = (BLD_STATS[b->type].rangeFp >> 4) * (BLD_STATS[b->type].rangeFp >> 4);
                for (int u = 0; u < MAX_UNITS; u++) {
                    if (g->units[u].active && g->units[u].owner != b->owner) {
                        int d = distSqFp(b->tx * FP_ONE, b->ty * FP_ONE, g->units[u].xFp, g->units[u].yFp);
                        if (d <= rngSq) {
                            spawn_projectile(g, b->owner, b->tx * FP_ONE, b->ty * FP_ONE, u, BLD_STATS[b->type].atk, 0);
                            b->atkCooldown = 65;
                            break;
                        }
                    }
                }
            }
        }
    }

    // Units
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (!u->active) continue;
        u->animTick++;
        if (u->cooldown > 0) u->cooldown--;

        int spd = UNIT_STATS[u->type].speedFp;

        if (u->state == USTATE_MOVE || u->state == USTATE_GATHER || u->state == USTATE_RETURN || u->state == USTATE_BUILD) {
            int32_t dx = u->targetXFp - u->xFp;
            int32_t dy = u->targetYFp - u->yFp;
            int32_t isoDx = dx - dy;
            if (isoDx < -4) u->facingLeft = 1;
            else if (isoDx > 4) u->facingLeft = 0;
            int32_t adx = dx < 0 ? -dx : dx;
            int32_t ady = dy < 0 ? -dy : dy;
            if (adx > spd || ady > spd) {
                if (adx > spd) u->xFp += (dx > 0 ? spd : -spd); else u->xFp = u->targetXFp;
                if (ady > spd) u->yFp += (dy > 0 ? spd : -spd); else u->yFp = u->targetYFp;
            } else {
                if (u->state == USTATE_MOVE) {
                    u->state = USTATE_IDLE;
                } else if (u->state == USTATE_GATHER) {
                    if (g->resLeft[u->targetTy][u->targetTx] == 0) {
                        u->state = USTATE_IDLE;
                    } else if (u->cooldown == 0) {
                        u->cooldown = 26;
                        uint8_t tile = g->tiles[u->targetTy][u->targetTx];
                        u->carryType = (tile == TILE_FOREST) ? 0 : (tile == TILE_BERRY ? 1 : (tile == TILE_GOLD ? 2 : 3));
                        u->carryAmt += 4;
                        if (g->resLeft[u->targetTy][u->targetTx] > 4) g->resLeft[u->targetTy][u->targetTx] -= 4;
                        else {
                            g->resLeft[u->targetTy][u->targetTx] = 0;
                            g->tiles[u->targetTy][u->targetTx] = (g->menuMap == MAP_SNOW) ? TILE_SNOW : TILE_GRASS;
                        }
                        if (u->carryAmt >= 12) {
                            int tc = find_nearest_tc(g, u->owner, u->xFp, u->yFp);
                            if (tc >= 0) {
                                u->state = USTATE_RETURN;
                                u->targetEntity = (int16_t)tc;
                                u->targetXFp = g->buildings[tc].tx * FP_ONE;
                                u->targetYFp = g->buildings[tc].ty * FP_ONE;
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
                    if (g->resLeft[u->targetTy][u->targetTx] > 0) {
                        u->state = USTATE_GATHER;
                        u->targetXFp = u->targetTx * FP_ONE + FP_ONE / 2;
                        u->targetYFp = u->targetTy * FP_ONE + FP_ONE / 2;
                    } else {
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
                            u->state = USTATE_IDLE;
                        }
                    }
                }
            }
        } else if (u->state == USTATE_ATTACK) {
            int32_t txFp = u->xFp, tyFp = u->yFp;
            int valid = 0;
            if (u->targetEntity >= 1000) {
                int bIdx = u->targetEntity - 1000;
                if (bIdx >= 0 && bIdx < MAX_BUILDINGS && g->buildings[bIdx].active) {
                    txFp = g->buildings[bIdx].tx * FP_ONE;
                    tyFp = g->buildings[bIdx].ty * FP_ONE;
                    valid = 1;
                }
            } else if (u->targetEntity >= 0 && u->targetEntity < MAX_UNITS && g->units[u->targetEntity].active) {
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
                    int32_t dx = txFp - u->xFp, dy = tyFp - u->yFp;
                    u->xFp += (dx > 0 ? spd : (dx < 0 ? -spd : 0));
                    u->yFp += (dy > 0 ? spd : (dy < 0 ? -spd : 0));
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
    }

    if ((g->frameCount & 7) == 0) {
        update_fog_and_pop(g);
    }
    // AI runs only in single player (not LAN!)
    if (g->lan.state != LAN_PLAYING) {
        if (g->rivalCount >= 1) step_ai(g, FACTION_AI1);
        if (g->rivalCount >= 2) step_ai(g, FACTION_AI2);
    }

    if (g->rivalCount >= 1 && (g->frameCount & 15) == 0) {
        int pAlive = 0, rAlive = 0;
        for (int i = 0; i < MAX_BUILDINGS; i++) {
            if (!g->buildings[i].active) continue;
            if (g->buildings[i].owner == FACTION_PLAYER) pAlive++;
            else rAlive++;
        }
        if (pAlive == 0) {
            g->gameOver = 1;
            g->playerWon = 0;
        } else if (rAlive == 0) {
            g->gameOver = 1;
            g->playerWon = 1;
        }
    }
}
