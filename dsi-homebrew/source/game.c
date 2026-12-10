#include "game.h"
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
    {"ALDEANO",   30,  3, FP_ONE,      12,  50,  0,  0, 180},
    {"MILICIA",   55,  7, FP_ONE,      13,  60,  0, 20, 210},
    {"ARQUERO",   36,  6, 5 * FP_ONE,  13,   0, 25, 45, 220},
    {"CABALLERO",110, 12, FP_ONE,      18,  60,  0, 75, 270},
    {"UNICA",    130, 15, 2 * FP_ONE,  16,  70,  0, 65, 290}
};

const BuildingStats BLD_STATS[BLD_TYPE_COUNT] = {
    {"CENTRO URB", 900, 2, 275, 100, 5, 6, 6 * FP_ONE},
    {"CASA",       280, 1,  25,   0, 5, 0, 0},
    {"CUARTEL",    500, 2, 175,   0, 0, 0, 0},
    {"GALERIA",    480, 2, 175,   0, 0, 0, 0},
    {"ESTABLO",    520, 2, 175,   0, 0, 0, 0},
    {"CASTILLO",  1400, 2,   0, 450,10, 12, 7 * FP_ONE},
    {"TORRE",      420, 1,  35,  90, 0, 8, 6 * FP_ONE}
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
    // wx = (tx - ty)*12, wy = (tx + ty)*6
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
                    g->tiles[ty + dy][tx + dx] = TILE_DIRT;
                    g->resLeft[ty + dy][tx + dx] = 0;
                }
            }
            return i;
        }
    }
    return -1;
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
        if (ow == FACTION_PLAYER) {
            reveal_fog(g, g->units[i].xFp >> FP_SHIFT, g->units[i].yFp >> FP_SHIFT, 5);
        }
    }
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (!g->buildings[i].active) continue;
        uint8_t ow = g->buildings[i].owner;
        if (g->buildings[i].built) {
            g->factions[ow].popCap += BLD_STATS[g->buildings[i].type].popBonus;
        }
        if (ow == FACTION_PLAYER) {
            reveal_fog(g, g->buildings[i].tx, g->buildings[i].ty, 7);
        }
    }
}

void game_center_on_tc(GameState *g) {
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (g->buildings[i].active && g->buildings[i].owner == FACTION_PLAYER && g->buildings[i].type == BLD_TC) {
            int32_t txFp = (g->buildings[i].tx + 1) * FP_ONE;
            int32_t tyFp = (g->buildings[i].ty + 1) * FP_ONE;
            int32_t isoX = ((txFp - tyFp) * (ISO_TW / 2)) >> FP_SHIFT;
            int32_t isoY = ((txFp + tyFp) * (ISO_TH / 2)) >> FP_SHIFT;
            g->camX = isoX;
            g->camY = isoY;
            g->selectedBuilding = i;
            for (int u = 0; u < MAX_UNITS; u++) g->units[u].selected = 0;
            return;
        }
    }
}

void game_select_idle_villager(GameState *g) {
    for (int i = 0; i < MAX_UNITS; i++) {
        if (g->units[i].active && g->units[i].owner == FACTION_PLAYER &&
            g->units[i].type == UNIT_VILLAGER && g->units[i].state == USTATE_IDLE) {
            for (int j = 0; j < MAX_UNITS; j++) g->units[j].selected = 0;
            g->units[i].selected = 1;
            g->selectedBuilding = -1;
            int32_t isoX = ((g->units[i].xFp - g->units[i].yFp) * (ISO_TW / 2)) >> FP_SHIFT;
            int32_t isoY = ((g->units[i].xFp + g->units[i].yFp) * (ISO_TH / 2)) >> FP_SHIFT;
            g->camX = isoX;
            g->camY = isoY;
            game_set_status(g, "ALDEANO INACTIVO");
            return;
        }
    }
    game_set_status(g, "SIN ALDEANOS INACTIVOS");
}

void game_init_menu(GameState *g) {
    memset(g, 0, sizeof(GameState));
    g->inMenu = 1;
    g->rivalCount = 1;
    g->menuCiv = CIV_FRANKS;
    g->buildPlaceType = -1;
    g->selectedBuilding = -1;
    g->cursorX = DS_W / 2;
    g->cursorY = DS_H / 2;
}

static void setup_base(GameState *g, uint8_t owner, CivId civ, int bx, int by) {
    g->factions[owner].civ = civ;
    g->factions[owner].age = AGE_DARK;
    g->factions[owner].wood = 200;
    g->factions[owner].food = 200;
    g->factions[owner].gold = 100;
    g->factions[owner].stone = 150;
    spawn_building(g, owner, BLD_TC, bx, by, 1);
    spawn_unit(g, owner, UNIT_VILLAGER, (bx - 1) * FP_ONE, (by + 2) * FP_ONE);
    spawn_unit(g, owner, UNIT_VILLAGER, (bx + 2) * FP_ONE, (by + 2) * FP_ONE);
    spawn_unit(g, owner, UNIT_VILLAGER, (bx + 3) * FP_ONE, (by + 1) * FP_ONE);
    spawn_unit(g, owner, UNIT_MILITIA,  (bx + 2) * FP_ONE, (by - 1) * FP_ONE);

    // Guarantee nearby resources around base
    for (int k = 0; k < 4; k++) {
        int gx = bx - 4 + k, gy = by - 3;
        if (gx > 1 && gy > 1) { g->tiles[gy][gx] = TILE_GOLD; g->resLeft[gy][gx] = 600; }
        int sx = bx + 4, sy = by - 2 + k;
        if (sx < MAP_SIZE - 2 && sy > 1) { g->tiles[sy][sx] = TILE_STONE; g->resLeft[sy][sx] = 500; }
        int fx = bx - 3 + k, fy = by + 4;
        if (fx > 1 && fy < MAP_SIZE - 2) { g->tiles[fy][fx] = TILE_BERRY; g->resLeft[fy][fx] = 250; }
    }
}

void game_start_match(GameState *g) {
    uint8_t rivals = g->rivalCount;
    uint8_t onBot = g->gameOnBottom;
    CivId chosen = g->menuCiv;

    memset(g, 0, sizeof(GameState));
    g->inMenu = 0;
    g->rivalCount = rivals;
    g->gameOnBottom = onBot;
    g->menuCiv = chosen;
    g->buildPlaceType = -1;
    g->selectedBuilding = -1;
    g->cursorX = DS_W / 2;
    g->cursorY = DS_H / 2;

    rngState = 0x2468ACE1u + (uint32_t)chosen * 97u;

    for (int y = 0; y < MAP_SIZE; y++) {
        for (int x = 0; x < MAP_SIZE; x++) {
            g->tiles[y][x] = TILE_GRASS;
            uint32_t r = nextRand() % 100;
            if (x == 0 || y == 0 || x == MAP_SIZE - 1 || y == MAP_SIZE - 1) {
                g->tiles[y][x] = TILE_WATER;
            } else if (x > 24 && x < 31 && y > 24 && y < 31) {
                g->tiles[y][x] = TILE_WATER;
            } else if (r < 12) {
                g->tiles[y][x] = TILE_FOREST;
                g->resLeft[y][x] = 150;
            } else if (r < 14) {
                g->tiles[y][x] = TILE_GOLD;
                g->resLeft[y][x] = 600;
            } else if (r < 16) {
                g->tiles[y][x] = TILE_STONE;
                g->resLeft[y][x] = 450;
            } else if (r < 18) {
                g->tiles[y][x] = TILE_BERRY;
                g->resLeft[y][x] = 200;
            }
        }
    }

    setup_base(g, FACTION_PLAYER, chosen, 9, 44);
    if (rivals >= 1) {
        setup_base(g, FACTION_AI1, (CivId)((chosen + 3) % CIV_COUNT), 44, 9);
    }
    if (rivals >= 2) {
        setup_base(g, FACTION_AI2, (CivId)((chosen + 6) % CIV_COUNT), 44, 44);
    }

    update_fog_and_pop(g);
    game_center_on_tc(g);
    game_set_status(g, "A CONQUISTAR!");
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

void game_queue_unit(GameState *g, int bIdx, UnitType uType) {
    if (bIdx < 0 || bIdx >= MAX_BUILDINGS || !g->buildings[bIdx].active) return;
    Building *b = &g->buildings[bIdx];
    FactionState *f = &g->factions[b->owner];
    if (b->queueType >= 0) {
        if (b->owner == FACTION_PLAYER) game_set_status(g, "COLA OCUPADA");
        return;
    }
    if (f->pop >= f->popCap) {
        if (b->owner == FACTION_PLAYER) game_set_status(g, "CONSTRUYE CASAS!");
        return;
    }
    int cFood = UNIT_STATS[uType].costFood;
    int cWood = UNIT_STATS[uType].costWood;
    int cGold = UNIT_STATS[uType].costGold;
    if (uType == UNIT_ARCHER) {
        cWood = (cWood * (100 - CIV_DEFS[f->civ].archDiscountPct)) / 100;
        cGold = (cGold * (100 - CIV_DEFS[f->civ].archDiscountPct)) / 100;
    }
    cGold = (cGold * (100 - CIV_DEFS[f->civ].goldDiscountPct)) / 100;

    if (f->food < cFood || f->wood < cWood || f->gold < cGold) {
        if (b->owner == FACTION_PLAYER) game_set_status(g, "FALTAN RECURSOS");
        return;
    }
    f->food -= cFood;
    f->wood -= cWood;
    f->gold -= cGold;
    b->queueType = (int16_t)uType;
    b->queueTimer = (int16_t)UNIT_STATS[uType].trainFrames;
    if (b->owner == FACTION_PLAYER) game_set_status(g, "ENTRENANDO...");
}

void game_queue_age_up(GameState *g, int bIdx) {
    if (bIdx < 0 || bIdx >= MAX_BUILDINGS || !g->buildings[bIdx].active) return;
    Building *b = &g->buildings[bIdx];
    FactionState *f = &g->factions[b->owner];
    if (f->age >= AGE_IMPERIAL || b->queueType >= 0) return;
    int foodNeed = 500 + (int)f->age * 300;
    int goldNeed = (int)f->age * 200;
    if (f->civ == CIV_ITALIANS) {
        foodNeed = (foodNeed * 85) / 100;
        goldNeed = (goldNeed * 85) / 100;
    }
    if (f->food < foodNeed || f->gold < goldNeed) {
        if (b->owner == FACTION_PLAYER) game_set_status(g, "FALTA COMIDA/ORO");
        return;
    }
    f->food -= foodNeed;
    f->gold -= goldNeed;
    b->queueType = 100;
    b->queueTimer = 300;
    if (b->owner == FACTION_PLAYER) game_set_status(g, "AVANZANDO EDAD!");
}

void game_issue_smart_command(GameState *g, int32_t txFp, int32_t tyFp, uint8_t forceAttack) {
    int tx = txFp >> FP_SHIFT;
    int ty = tyFp >> FP_SHIFT;
    if (tx < 0) tx = 0;
    if (ty < 0) ty = 0;
    if (tx >= MAP_SIZE) tx = MAP_SIZE - 1;
    if (ty >= MAP_SIZE) ty = MAP_SIZE - 1;

    // Check if enemy unit is near target
    int enemyUnit = -1;
    for (int i = 0; i < MAX_UNITS; i++) {
        if (g->units[i].active && g->units[i].owner != FACTION_PLAYER) {
            if (distSqFp(txFp, tyFp, g->units[i].xFp, g->units[i].yFp) < (16 * 16)) {
                enemyUnit = i;
                break;
            }
        }
    }

    // Check if building is near target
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

    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (!u->active || u->owner != FACTION_PLAYER || !u->selected) continue;
        movedAny = 1;
        if (enemyUnit >= 0 && !forceAttack) {
            u->state = USTATE_ATTACK;
            u->targetEntity = (int16_t)enemyUnit;
        } else if (targetBld >= 0 && g->buildings[targetBld].owner != FACTION_PLAYER) {
            u->state = USTATE_ATTACK;
            u->targetEntity = (int16_t)(1000 + targetBld);
        } else if (u->type == UNIT_VILLAGER && targetBld >= 0 &&
                   g->buildings[targetBld].owner == FACTION_PLAYER && !g->buildings[targetBld].built) {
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
    if (movedAny) {
        game_set_status(g, enemyUnit >= 0 ? "ATACANDO!" : (isRes ? "RECOLECTANDO" : "EN MARCHA"));
    }
}

static void step_ai(GameState *g, uint8_t owner) {
    FactionState *f = &g->factions[owner];
    f->aiTimer++;
    if (f->aiTimer < 90) return;
    f->aiTimer = 0;

    int tcIdx = find_nearest_tc(g, owner, MAP_SIZE * FP_ONE / 2, MAP_SIZE * FP_ONE / 2);
    if (tcIdx < 0) return;

    // Assign idle AI villagers to gather
    int vilCount = 0;
    int milCount = 0;
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (!u->active || u->owner != owner) continue;
        if (u->type == UNIT_VILLAGER) {
            vilCount++;
            if (u->state == USTATE_IDLE) {
                int bestX = -1, bestY = -1, bestD = 0x7FFFFFFF;
                int ux = u->xFp >> FP_SHIFT, uy = u->yFp >> FP_SHIFT;
                for (int y = 2; y < MAP_SIZE - 2; y++) {
                    for (int x = 2; x < MAP_SIZE - 2; x++) {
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

    // Build house if near pop cap
    if (f->pop >= f->popCap - 1 && f->wood >= 25) {
        int hx = g->buildings[tcIdx].tx + (int)(nextRand() % 7) - 3;
        int hy = g->buildings[tcIdx].ty + (int)(nextRand() % 7) - 3;
        if (hx > 2 && hy > 2 && hx < MAP_SIZE - 3 && hy < MAP_SIZE - 3 && g->tiles[hy][hx] == TILE_GRASS) {
            f->wood -= 25;
            spawn_building(g, owner, BLD_HOUSE, hx, hy, 1);
        }
    }

    // Train villagers up to 6
    if (vilCount < 6 && g->buildings[tcIdx].queueType < 0 && f->food >= 50) {
        game_queue_unit(g, tcIdx, UNIT_VILLAGER);
    }

    // Ensure Barracks exists & train army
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
        game_queue_unit(g, barIdx, (f->age >= AGE_CASTLE && f->gold >= 75) ? UNIT_KNIGHT : UNIT_MILITIA);
    }

    // Launch wave when enough soldiers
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

void game_update(GameState *g, u16 down, u16 held, touchPosition touch, uint8_t wasTouch) {
    if (g->statusTimer > 0) g->statusTimer--;
    g->frameCount++;

    if (g->inMenu) {
        if (down & KEY_LEFT)  g->menuCiv = (CivId)((g->menuCiv + CIV_COUNT - 1) % CIV_COUNT);
        if (down & KEY_RIGHT) g->menuCiv = (CivId)((g->menuCiv + 1) % CIV_COUNT);
        if (down & KEY_UP)    g->rivalCount = (g->rivalCount + 1) % 3;
        if (down & KEY_DOWN)  g->rivalCount = (g->rivalCount + 2) % 3;
        if (down & KEY_X) {
            g->gameOnBottom = !g->gameOnBottom;
            if (g->gameOnBottom) lcdMainOnBottom(); else lcdMainOnTop();
        }
        if (down & (KEY_START | KEY_A)) {
            game_start_match(g);
            return;
        }
        if ((down & KEY_TOUCH) && touch.py >= 145 && touch.py <= 182 && touch.px >= 68 && touch.px <= 188) {
            game_start_match(g);
        }
        return;
    }

    // Always allow X to swap Top <-> Bottom screens
    if (down & KEY_X) {
        g->gameOnBottom = !g->gameOnBottom;
        if (g->gameOnBottom) lcdMainOnBottom(); else lcdMainOnTop();
        game_set_status(g, g->gameOnBottom ? "JUEGO ABAJO" : "JUEGO ARRIBA");
    }
    if (down & KEY_START) {
        g->paused = !g->paused;
        game_set_status(g, g->paused ? "PAUSA" : "REANUDADO");
    }
    if (g->gameOver) {
        if (down & (KEY_A | KEY_START)) game_init_menu(g);
        return;
    }
    if (down & KEY_Y) game_center_on_tc(g);
    if (down & KEY_SELECT) g->buildMenuOpen = !g->buildMenuOpen;
    if (down & KEY_B) {
        g->buildPlaceType = -1;
        g->buildMenuOpen = 0;
        g->selectedBuilding = -1;
        for (int i = 0; i < MAX_UNITS; i++) g->units[i].selected = 0;
    }

    // D-Pad camera panning (works in both layouts!)
    int panSpeed = 4;
    if (held & KEY_LEFT)  g->camX -= panSpeed;
    if (held & KEY_RIGHT) g->camX += panSpeed;
    if (held & KEY_UP)    g->camY -= panSpeed;
    if (held & KEY_DOWN)  g->camY += panSpeed;

    if (down & KEY_A) {
        if (g->buildPlaceType >= 0) {
            int32_t txFp, tyFp;
            game_screen_to_tile(g, g->cursorX, g->cursorY, &txFp, &tyFp);
            int tx = txFp >> FP_SHIFT, ty = tyFp >> FP_SHIFT;
            BuildingType bt = (BuildingType)g->buildPlaceType;
            FactionState *f = &g->factions[FACTION_PLAYER];
            if (f->wood >= BLD_STATS[bt].costWood && f->stone >= BLD_STATS[bt].costStone) {
                f->wood -= BLD_STATS[bt].costWood;
                f->stone -= BLD_STATS[bt].costStone;
                int bIdx = spawn_building(g, FACTION_PLAYER, bt, tx, ty, 0);
                if (bIdx >= 0) {
                    for (int i = 0; i < MAX_UNITS; i++) {
                        if (g->units[i].active && g->units[i].owner == FACTION_PLAYER &&
                            g->units[i].type == UNIT_VILLAGER && g->units[i].selected) {
                            g->units[i].state = USTATE_BUILD;
                            g->units[i].targetEntity = (int16_t)bIdx;
                            g->units[i].targetXFp = tx * FP_ONE;
                            g->units[i].targetYFp = ty * FP_ONE;
                        }
                    }
                    game_set_status(g, "CONSTRUYENDO!");
                }
            } else {
                game_set_status(g, "FALTAN RECURSOS");
            }
            g->buildPlaceType = -1;
        } else {
            int32_t txFp, tyFp;
            game_screen_to_tile(g, g->cursorX, g->cursorY, &txFp, &tyFp);
            game_issue_smart_command(g, txFp, tyFp, g->touchActionMode);
        }
    }

    // Touch handling depends on which screen is currently on Bottom
    if (!g->gameOnBottom) {
        // HUD / Minimap is on Bottom screen
        if (down & KEY_TOUCH) {
            // Minimap box: x 4..76, y 20..92
            if (touch.px >= 4 && touch.px <= 76 && touch.py >= 20 && touch.py <= 92) {
                int mtx = ((touch.px - 4) * MAP_SIZE) / 72;
                int mty = ((touch.py - 20) * MAP_SIZE) / 72;
                g->camX = (mtx - mty) * (ISO_TW / 2);
                g->camY = (mtx + mty) * (ISO_TH / 2);
            }
            // Quick toolbar on bottom: y 164..188
            else if (touch.py >= 164 && touch.py <= 188) {
                if (touch.px < 62) game_select_idle_villager(g);
                else if (touch.px < 124) game_center_on_tc(g);
                else if (touch.px < 190) g->buildMenuOpen = !g->buildMenuOpen;
                else {
                    g->gameOnBottom = 1;
                    lcdMainOnBottom();
                    game_set_status(g, "JUEGO ABAJO");
                }
            }
            // Action grid: x 84..250, y 28..156
            else if (touch.px >= 84 && touch.py >= 28 && touch.py < 156) {
                int col = (touch.px - 84) / 82;
                int row = (touch.py - 28) / 30;
                int idx = row * 2 + col;
                if (g->buildMenuOpen) {
                    if (idx >= 0 && idx < BLD_TYPE_COUNT) {
                        g->buildPlaceType = (int8_t)idx;
                        g->buildMenuOpen = 0;
                        game_set_status(g, "PULSA A PARA SITUAR");
                    }
                } else if (g->selectedBuilding >= 0 && g->buildings[g->selectedBuilding].active &&
                           g->buildings[g->selectedBuilding].owner == FACTION_PLAYER) {
                    Building *sb = &g->buildings[g->selectedBuilding];
                    if (sb->type == BLD_TC) {
                        if (idx == 0) game_queue_unit(g, g->selectedBuilding, UNIT_VILLAGER);
                        else if (idx == 1) game_queue_age_up(g, g->selectedBuilding);
                    } else if (sb->type == BLD_BARRACKS) {
                        if (idx == 0) game_queue_unit(g, g->selectedBuilding, UNIT_MILITIA);
                    } else if (sb->type == BLD_RANGE) {
                        if (idx == 0) game_queue_unit(g, g->selectedBuilding, UNIT_ARCHER);
                    } else if (sb->type == BLD_STABLE) {
                        if (idx == 0) game_queue_unit(g, g->selectedBuilding, UNIT_KNIGHT);
                    } else if (sb->type == BLD_CASTLE) {
                        if (idx == 0) game_queue_unit(g, g->selectedBuilding, UNIT_UNIQUE);
                    }
                } else {
                    // Toggle attack-move mode
                    g->touchActionMode = !g->touchActionMode;
                    game_set_status(g, g->touchActionMode ? "MODO: ATACAR" : "MODO: INTELIG.");
                }
            }
        }
    } else {
        // Game World is on Bottom Touch Screen!
        if (down & KEY_TOUCH) {
            g->dragging = 1;
            g->dragStartX = touch.px;
            g->dragStartY = touch.py;
            g->dragCurX = touch.px;
            g->dragCurY = touch.py;
        } else if ((held & KEY_TOUCH) && g->dragging) {
            g->dragCurX = touch.px;
            g->dragCurY = touch.py;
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
                    if (!g->units[i].active || g->units[i].owner != FACTION_PLAYER) continue;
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
                int hitUnit = -1;
                for (int i = 0; i < MAX_UNITS; i++) {
                    if (g->units[i].active && g->units[i].owner == FACTION_PLAYER) {
                        if (distSqFp(txFp, tyFp, g->units[i].xFp, g->units[i].yFp) < 200) {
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
                        if (g->buildings[i].active && g->buildings[i].owner == FACTION_PLAYER) {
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
                        game_issue_smart_command(g, txFp, tyFp, g->touchActionMode);
                    }
                }
            }
        }
    }

    (void)wasTouch;

    if (g->paused) return;

    // Step Buildings & Training
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        Building *b = &g->buildings[i];
        if (!b->active) continue;
        if (b->built && b->queueType >= 0) {
            b->queueTimer--;
            if (b->queueTimer <= 0) {
                if (b->queueType == 100) {
                    if (g->factions[b->owner].age < AGE_IMPERIAL) {
                        g->factions[b->owner].age++;
                        if (b->owner == FACTION_PLAYER) game_set_status(g, "NUEVA EDAD!");
                    }
                } else {
                    spawn_unit(g, b->owner, (UnitType)b->queueType,
                               (b->tx + 1) * FP_ONE, (b->ty + BLD_STATS[b->type].size) * FP_ONE + 64);
                }
                b->queueType = -1;
            }
        }
        // Tower/TC/Castle defensive fire
        if (b->built && BLD_STATS[b->type].atk > 0) {
            if (b->atkCooldown > 0) b->atkCooldown--;
            else {
                int rngSq = (BLD_STATS[b->type].rangeFp >> 4) * (BLD_STATS[b->type].rangeFp >> 4);
                for (int u = 0; u < MAX_UNITS; u++) {
                    if (g->units[u].active && g->units[u].owner != b->owner) {
                        int d = distSqFp(b->tx * FP_ONE, b->ty * FP_ONE, g->units[u].xFp, g->units[u].yFp);
                        if (d <= rngSq) {
                            g->units[u].hp -= (int16_t)BLD_STATS[b->type].atk;
                            b->atkCooldown = 65;
                            if (g->units[u].hp <= 0) {
                                g->units[u].active = 0;
                                g->factions[b->owner].kills++;
                            }
                            break;
                        }
                    }
                }
            }
        }
    }

    // Step Units
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (!u->active) continue;
        u->animTick++;
        if (u->cooldown > 0) u->cooldown--;

        int spd = UNIT_STATS[u->type].speedFp;

        if (u->state == USTATE_MOVE || u->state == USTATE_GATHER || u->state == USTATE_RETURN || u->state == USTATE_BUILD) {
            int32_t dx = u->targetXFp - u->xFp;
            int32_t dy = u->targetYFp - u->yFp;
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
                        u->cooldown = 28;
                        uint8_t tile = g->tiles[u->targetTy][u->targetTx];
                        u->carryType = (tile == TILE_FOREST) ? 0 : (tile == TILE_BERRY ? 1 : (tile == TILE_GOLD ? 2 : 3));
                        u->carryAmt += 4;
                        if (g->resLeft[u->targetTy][u->targetTx] > 4) g->resLeft[u->targetTy][u->targetTx] -= 4;
                        else {
                            g->resLeft[u->targetTy][u->targetTx] = 0;
                            g->tiles[u->targetTy][u->targetTx] = TILE_GRASS;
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
                int rng = UNIT_STATS[u->type].rangeFp;
                int rngSq = (rng >> 4) * (rng >> 4) + 120;
                int d = distSqFp(u->xFp, u->yFp, txFp, tyFp);
                if (d > rngSq) {
                    int32_t dx = txFp - u->xFp, dy = tyFp - u->yFp;
                    u->xFp += (dx > 0 ? spd : (dx < 0 ? -spd : 0));
                    u->yFp += (dy > 0 ? spd : (dy < 0 ? -spd : 0));
                } else if (u->cooldown == 0) {
                    u->cooldown = 36;
                    int dmg = UNIT_STATS[u->type].atk;
                    if (u->targetEntity >= 1000) {
                        int bIdx = u->targetEntity - 1000;
                        g->buildings[bIdx].hp -= (int16_t)dmg;
                        if (g->buildings[bIdx].hp <= 0) {
                            g->buildings[bIdx].active = 0;
                            u->state = USTATE_IDLE;
                        }
                    } else {
                        int tIdx = u->targetEntity;
                        g->units[tIdx].hp -= (int16_t)dmg;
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
    if (g->rivalCount >= 1) step_ai(g, FACTION_AI1);
    if (g->rivalCount >= 2) step_ai(g, FACTION_AI2);

    // Check victory / defeat when rivals >= 1
    if (g->rivalCount >= 1 && (g->frameCount & 15) == 0) {
        int pAlive = 0, aiAlive = 0;
        for (int i = 0; i < MAX_BUILDINGS; i++) {
            if (!g->buildings[i].active) continue;
            if (g->buildings[i].owner == FACTION_PLAYER) pAlive++;
            else aiAlive++;
        }
        if (pAlive == 0) {
            g->gameOver = 1;
            g->playerWon = 0;
        } else if (aiAlive == 0) {
            g->gameOver = 1;
            g->playerWon = 1;
        }
    }
}
