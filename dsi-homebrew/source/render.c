#include "game.h"
#include "font.h"
#include <stdio.h>
#include <string.h>

#define C15(r, g, b) ((u16)(RGB15((r) >> 3, (g) >> 3, (b) >> 3) | BIT(15)))

static inline void put_px(u16 *fb, int x, int y, u16 col) {
    if ((unsigned)x < DS_W && (unsigned)y < DS_H) {
        fb[y * DS_W + x] = col;
    }
}

static void fill_rect(u16 *fb, int x, int y, int w, int h, u16 col) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w > DS_W) ? DS_W : (x + w);
    int y1 = (y + h > DS_H) ? DS_H : (y + h);
    for (int py = y0; py < y1; py++) {
        u16 *row = &fb[py * DS_W];
        for (int px = x0; px < x1; px++) {
            row[px] = col;
        }
    }
}

static void draw_rect(u16 *fb, int x, int y, int w, int h, u16 col) {
    for (int i = 0; i < w; i++) {
        put_px(fb, x + i, y, col);
        put_px(fb, x + i, y + h - 1, col);
    }
    for (int j = 0; j < h; j++) {
        put_px(fb, x, y + j, col);
        put_px(fb, x + w - 1, y + j, col);
    }
}

static void draw_char(u16 *fb, int x, int y, char c, u16 col) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    int idx = (int)c - 32;
    if (idx < 0 || idx > 63) idx = 0;
    const uint8_t *glyph = FONT_5X7[idx];
    for (int colIdx = 0; colIdx < 5; colIdx++) {
        uint8_t bits = glyph[colIdx];
        for (int row = 0; row < 7; row++) {
            if (bits & (1 << row)) {
                put_px(fb, x + colIdx, y + row, col);
            }
        }
    }
}

static void draw_text(u16 *fb, int x, int y, const char *s, u16 col) {
    int cx = x;
    while (*s) {
        draw_char(fb, cx, y, *s, col);
        cx += 6;
        s++;
    }
}

// Draw 2:1 isometric diamond centered horizontally at cx, top vertex at topY
static void draw_iso_diamond(u16 *fb, int cx, int topY, int halfW, int halfH, u16 col, u16 border) {
    for (int dy = 0; dy <= halfH * 2; dy++) {
        int py = topY + dy;
        if ((unsigned)py >= DS_H) continue;
        int span = (dy <= halfH) ? (dy * halfW) / halfH : ((halfH * 2 - dy) * halfW) / halfH;
        int x0 = cx - span;
        int x1 = cx + span;
        if (x1 < 0 || x0 >= DS_W) continue;
        if (x0 < 0) x0 = 0;
        if (x1 >= DS_W) x1 = DS_W - 1;
        u16 *row = &fb[py * DS_W];
        for (int px = x0; px <= x1; px++) {
            row[px] = (px == cx - span || px == cx + span) ? border : col;
        }
    }
}

static u16 faction_color(uint8_t owner) {
    if (owner == FACTION_PLAYER) return C15(40, 128, 255);
    if (owner == FACTION_AI1) return C15(232, 56, 56);
    return C15(240, 180, 40);
}

static void draw_tree(u16 *fb, int sx, int sy, uint8_t fogState) {
    u16 trunk = fogState == 2 ? C15(100, 65, 35) : C15(55, 35, 20);
    u16 leaf1 = fogState == 2 ? C15(30, 115, 42) : C15(18, 65, 24);
    u16 leaf2 = fogState == 2 ? C15(50, 155, 62) : C15(28, 85, 34);
    fill_rect(fb, sx - 1, sy - 6, 3, 7, trunk);
    fill_rect(fb, sx - 5, sy - 13, 11, 7, leaf1);
    fill_rect(fb, sx - 3, sy - 16, 7, 5, leaf2);
}

static void draw_building_sprite(u16 *fb, const Building *b, int sx, int sy) {
    u16 team = faction_color(b->owner);
    u16 wall = b->built ? C15(196, 184, 156) : C15(130, 118, 95);
    u16 roof = b->built ? team : C15(120, 100, 70);
    int w = BLD_STATS[b->type].size * 12;
    int h = (b->type == BLD_CASTLE || b->type == BLD_TC) ? 18 : (b->type == BLD_TOWER ? 20 : 12);
    if (b->type == BLD_HOUSE) { w = 12; h = 10; }

    fill_rect(fb, sx - w / 2, sy - h, w, h, wall);
    fill_rect(fb, sx - w / 2 - 1, sy - h - 4, w + 2, 5, roof);
    draw_rect(fb, sx - w / 2, sy - h, w, h, C15(40, 35, 30));

    if (b->selected) {
        draw_rect(fb, sx - w / 2 - 2, sy - h - 5, w + 4, h + 7, C15(64, 255, 96));
    }
    if (b->hp < b->maxHp) {
        int bw = w;
        int filled = (b->hp * bw) / b->maxHp;
        fill_rect(fb, sx - bw / 2, sy - h - 7, bw, 2, C15(120, 20, 20));
        fill_rect(fb, sx - bw / 2, sy - h - 7, filled, 2, C15(50, 230, 70));
    }
}

static void draw_unit_sprite(u16 *fb, const Unit *u, int sx, int sy) {
    u16 team = faction_color(u->owner);
    int step = ((u->animTick >> 3) & 1) && u->state != USTATE_IDLE ? 1 : 0;

    if (u->selected) {
        draw_rect(fb, sx - 5, sy - 2, 11, 5, C15(64, 255, 96));
    }
    if (u->type == UNIT_KNIGHT || u->type == UNIT_UNIQUE) {
        // Mounted unit
        fill_rect(fb, sx - 4, sy - 6 + step, 8, 5, C15(145, 96, 56));
        fill_rect(fb, sx - 2, sy - 11 + step, 5, 6, team);
        fill_rect(fb, sx - 1, sy - 14 + step, 3, 3, C15(235, 205, 170));
    } else {
        // Foot unit
        fill_rect(fb, sx - 2, sy - 7 + step, 5, 6, team);
        fill_rect(fb, sx - 1, sy - 10 + step, 3, 3, C15(235, 205, 170));
        if (u->type == UNIT_ARCHER) {
            put_px(fb, sx + 3, sy - 7, C15(180, 130, 60));
            put_px(fb, sx + 3, sy - 5, C15(180, 130, 60));
        } else if (u->type == UNIT_MILITIA) {
            fill_rect(fb, sx + 3, sy - 9, 1, 5, C15(210, 220, 235));
        }
    }
    if (u->hp < u->maxHp) {
        int filled = (u->hp * 8) / u->maxHp;
        fill_rect(fb, sx - 4, sy - 16, 8, 2, C15(140, 20, 20));
        fill_rect(fb, sx - 4, sy - 16, filled, 2, C15(60, 235, 70));
    }
}

void render_game_screen(const GameState *g, u16 *fb) {
    fill_rect(fb, 0, 0, DS_W, DS_H, C15(10, 16, 24));

    // Isometric tiles in painter's order (sum = tx + ty)
    for (int sum = 0; sum <= (MAP_SIZE - 1) * 2; sum++) {
        for (int tx = 0; tx < MAP_SIZE; tx++) {
            int ty = sum - tx;
            if (ty < 0 || ty >= MAP_SIZE) continue;

            int sx, sy;
            game_tile_to_screen(g, tx * FP_ONE, ty * FP_ONE, &sx, &sy);
            if (sx < -24 || sx >= DS_W + 24 || sy < -24 || sy >= DS_H + 24) continue;

            uint8_t fog = g->fog[ty][tx];
            if (fog == 0) {
                draw_iso_diamond(fb, sx, sy, ISO_TW / 2, ISO_TH / 2, C15(12, 16, 22), C15(16, 22, 30));
                continue;
            }

            uint8_t t = g->tiles[ty][tx];
            u16 col = C15(64, 132, 54);
            u16 brd = C15(54, 114, 46);
            if (t == TILE_DIRT) {
                col = C15(132, 110, 74); brd = C15(112, 92, 62);
            } else if (t == TILE_WATER) {
                col = ((g->frameCount >> 4) + tx + ty) & 1 ? C15(32, 96, 176) : C15(38, 108, 192);
                brd = C15(26, 78, 150);
            }
            if (fog == 1) {
                col = (col >> 1) & 0x3DEF;
                brd = (brd >> 1) & 0x3DEF;
                col |= BIT(15);
                brd |= BIT(15);
            }
            draw_iso_diamond(fb, sx, sy, ISO_TW / 2, ISO_TH / 2, col, brd);

            if (t == TILE_FOREST) {
                draw_tree(fb, sx, sy + 6, fog);
            } else if (t == TILE_BERRY) {
                fill_rect(fb, sx - 4, sy + 2, 8, 5, fog == 2 ? C15(36, 130, 50) : C15(20, 70, 28));
                put_px(fb, sx - 2, sy + 3, C15(220, 40, 60));
                put_px(fb, sx + 1, sy + 4, C15(220, 40, 60));
            } else if (t == TILE_GOLD) {
                fill_rect(fb, sx - 4, sy + 2, 8, 5, fog == 2 ? C15(235, 190, 45) : C15(120, 95, 24));
                fill_rect(fb, sx - 2, sy + 1, 4, 2, C15(255, 235, 120));
            } else if (t == TILE_STONE) {
                fill_rect(fb, sx - 4, sy + 2, 8, 5, fog == 2 ? C15(155, 160, 168) : C15(80, 84, 90));
                fill_rect(fb, sx - 2, sy + 1, 4, 2, C15(195, 200, 208));
            }
        }
    }

    // Draw Buildings
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        const Building *b = &g->buildings[i];
        if (!b->active) continue;
        if (b->owner != FACTION_PLAYER && g->fog[b->ty][b->tx] == 0) continue;
        int sz = BLD_STATS[b->type].size;
        int sx, sy;
        game_tile_to_screen(g, b->tx * FP_ONE + (sz * FP_ONE) / 2, b->ty * FP_ONE + (sz * FP_ONE) / 2, &sx, &sy);
        if (sx < -32 || sx >= DS_W + 32 || sy < -32 || sy >= DS_H + 32) continue;
        draw_building_sprite(fb, b, sx, sy);
    }

    // Draw Units
    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *u = &g->units[i];
        if (!u->active) continue;
        int ux = u->xFp >> FP_SHIFT, uy = u->yFp >> FP_SHIFT;
        if (u->owner != FACTION_PLAYER && g->fog[uy][ux] != 2) continue;
        int sx, sy;
        game_tile_to_screen(g, u->xFp, u->yFp, &sx, &sy);
        if (sx < -16 || sx >= DS_W + 16 || sy < -16 || sy >= DS_H + 16) continue;
        draw_unit_sprite(fb, u, sx, sy);
    }

    // Crosshair reticle (always helpful when game is on Top screen)
    int cx = g->cursorX, cy = g->cursorY;
    u16 curCol = g->buildPlaceType >= 0 ? C15(80, 255, 110) : C15(255, 240, 120);
    fill_rect(fb, cx - 5, cy, 4, 1, curCol);
    fill_rect(fb, cx + 2, cy, 4, 1, curCol);
    fill_rect(fb, cx, cy - 5, 1, 4, curCol);
    fill_rect(fb, cx, cy + 2, 1, 4, curCol);

    if (g->dragging) {
        int x0 = g->dragStartX < g->dragCurX ? g->dragStartX : g->dragCurX;
        int x1 = g->dragStartX > g->dragCurX ? g->dragStartX : g->dragCurX;
        int y0 = g->dragStartY < g->dragCurY ? g->dragStartY : g->dragCurY;
        int y1 = g->dragStartY > g->dragCurY ? g->dragStartY : g->dragCurY;
        draw_rect(fb, x0, y0, x1 - x0 + 1, y1 - y0 + 1, C15(80, 255, 120));
    }

    // Status toast
    if (g->statusTimer > 0) {
        fill_rect(fb, 4, 4, (int)strlen(g->statusMsg) * 6 + 8, 13, C15(15, 22, 34));
        draw_rect(fb, 4, 4, (int)strlen(g->statusMsg) * 6 + 8, 13, C15(210, 175, 75));
        draw_text(fb, 8, 7, g->statusMsg, C15(255, 240, 160));
    }

    if (g->paused) {
        fill_rect(fb, 88, 82, 80, 24, C15(12, 16, 26));
        draw_rect(fb, 88, 82, 80, 24, C15(240, 190, 60));
        draw_text(fb, 112, 91, "PAUSA", C15(255, 220, 80));
    }
    if (g->gameOver) {
        fill_rect(fb, 52, 72, 152, 46, C15(12, 16, 26));
        draw_rect(fb, 52, 72, 152, 46, g->playerWon ? C15(250, 200, 60) : C15(230, 60, 60));
        draw_text(fb, 84, 82, g->playerWon ? "!VICTORIA!" : "DERROTA...", C15(255, 255, 255));
        draw_text(fb, 66, 98, "PULSA A PARA MENU", C15(180, 200, 220));
    }
}

static void draw_btn(u16 *fb, int x, int y, int w, int h, const char *label, u16 bg, u16 brd) {
    fill_rect(fb, x, y, w, h, bg);
    draw_rect(fb, x, y, w, h, brd);
    draw_text(fb, x + 4, y + (h - 7) / 2, label, C15(245, 248, 255));
}

void render_hud_screen(const GameState *g, u16 *fb) {
    fill_rect(fb, 0, 0, DS_W, DS_H, C15(18, 24, 34));

    // Top resource bar
    fill_rect(fb, 0, 0, DS_W, 16, C15(28, 36, 50));
    char buf[48];
    const FactionState *f = &g->factions[FACTION_PLAYER];
    snprintf(buf, sizeof(buf), "M:%d C:%d O:%d P:%d", f->wood, f->food, f->gold, f->stone);
    draw_text(fb, 4, 5, buf, C15(250, 232, 165));
    snprintf(buf, sizeof(buf), "%d/%d", f->pop, f->popCap);
    draw_text(fb, 214, 5, buf, C15(140, 235, 160));

    // Minimap (72x72 at x=4, y=20)
    fill_rect(fb, 3, 19, 74, 74, C15(8, 12, 18));
    draw_rect(fb, 3, 19, 74, 74, C15(180, 148, 70));
    for (int y = 0; y < MAP_SIZE; y++) {
        int py = 20 + (y * 72) / MAP_SIZE;
        for (int x = 0; x < MAP_SIZE; x++) {
            int px = 4 + (x * 72) / MAP_SIZE;
            uint8_t fog = g->fog[y][x];
            if (fog == 0) continue;
            uint8_t t = g->tiles[y][x];
            u16 mc = C15(52, 112, 46);
            if (t == TILE_WATER) mc = C15(34, 96, 180);
            else if (t == TILE_FOREST) mc = C15(24, 72, 28);
            else if (t == TILE_GOLD) mc = C15(235, 190, 45);
            else if (t == TILE_STONE) mc = C15(155, 160, 168);
            put_px(fb, px, py, mc);
        }
    }
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (!g->buildings[i].active) continue;
        if (g->buildings[i].owner != FACTION_PLAYER && g->fog[g->buildings[i].ty][g->buildings[i].tx] == 0) continue;
        int px = 4 + (g->buildings[i].tx * 72) / MAP_SIZE;
        int py = 20 + (g->buildings[i].ty * 72) / MAP_SIZE;
        fill_rect(fb, px, py, 2, 2, faction_color(g->buildings[i].owner));
    }
    for (int i = 0; i < MAX_UNITS; i++) {
        if (!g->units[i].active) continue;
        int ux = g->units[i].xFp >> FP_SHIFT, uy = g->units[i].yFp >> FP_SHIFT;
        if (g->units[i].owner != FACTION_PLAYER && g->fog[uy][ux] != 2) continue;
        int px = 4 + (ux * 72) / MAP_SIZE;
        int py = 20 + (uy * 72) / MAP_SIZE;
        put_px(fb, px, py, faction_color(g->units[i].owner));
    }

    // Info box below minimap
    const char *ageNames[4] = {"ALTA EDAD", "FEUDAL", "CASTILLOS", "IMPERIAL"};
    draw_text(fb, 4, 98, CIV_DEFS[f->civ].name, C15(110, 195, 255));
    draw_text(fb, 4, 108, ageNames[f->age], C15(245, 205, 90));
    snprintf(buf, sizeof(buf), "BAJAS:%d", f->kills);
    draw_text(fb, 4, 118, buf, C15(210, 220, 230));
    draw_text(fb, 4, 130, "X:CAMBIAR PANT.", C15(150, 165, 185));
    draw_text(fb, 4, 140, "Y:CU  A:ORDEN", C15(150, 165, 185));
    draw_text(fb, 4, 150, "SIN BOTON L/R", C15(120, 210, 145));

    // Right Command Panel (x=84..250, y=20..158)
    draw_rect(fb, 82, 19, 170, 140, C15(64, 78, 102));
    if (g->buildMenuOpen) {
        draw_text(fb, 86, 21, "CONSTRUIR (TOCA):", C15(250, 210, 90));
        for (int b = 0; b < BLD_TYPE_COUNT; b++) {
            int bx = 86 + (b % 2) * 82;
            int by = 30 + (b / 2) * 30;
            draw_btn(fb, bx, by, 78, 26, BLD_STATS[b].name, C15(40, 56, 78), C15(110, 145, 190));
        }
    } else if (g->selectedBuilding >= 0 && g->buildings[g->selectedBuilding].active) {
        const Building *sb = &g->buildings[g->selectedBuilding];
        draw_text(fb, 86, 21, BLD_STATS[sb->type].name, C15(255, 230, 120));
        if (sb->type == BLD_TC) {
            draw_btn(fb, 86, 32, 78, 26, "ALDEANO", C15(36, 74, 52), C15(80, 190, 120));
            draw_btn(fb, 168, 32, 78, 26, "EDAD +", C15(74, 56, 36), C15(210, 165, 80));
        } else if (sb->type == BLD_BARRACKS) {
            draw_btn(fb, 86, 32, 78, 26, "MILICIA", C15(74, 42, 42), C15(200, 95, 95));
        } else if (sb->type == BLD_RANGE) {
            draw_btn(fb, 86, 32, 78, 26, "ARQUERO", C15(42, 68, 42), C15(100, 190, 100));
        } else if (sb->type == BLD_STABLE) {
            draw_btn(fb, 86, 32, 78, 26, "CABALLERO", C15(42, 54, 86), C15(105, 145, 225));
        } else if (sb->type == BLD_CASTLE) {
            draw_btn(fb, 86, 32, 78, 26, CIV_DEFS[f->civ].uniqueName, C15(86, 52, 92), C15(215, 130, 230));
        }
        if (sb->queueType >= 0) {
            snprintf(buf, sizeof(buf), "COLA: %d", sb->queueTimer / 6);
            draw_text(fb, 86, 70, buf, C15(140, 240, 180));
        }
    } else {
        int selCnt = 0;
        for (int i = 0; i < MAX_UNITS; i++) if (g->units[i].active && g->units[i].selected) selCnt++;
        snprintf(buf, sizeof(buf), "UNIDADES: %d", selCnt);
        draw_text(fb, 86, 22, buf, C15(210, 230, 250));
        draw_btn(fb, 86, 36, 156, 28,
                 g->touchActionMode ? "MODO: ATACAR" : "MODO: INTELIG.",
                 g->touchActionMode ? C15(115, 38, 38) : C15(38, 72, 115),
                 C15(200, 210, 230));
    }

    // Bottom quick toolbar
    draw_btn(fb, 2,   164, 58, 24, "ALD?",  C15(45, 58, 76), C15(120, 150, 190));
    draw_btn(fb, 64,  164, 58, 24, "CU",    C15(45, 58, 76), C15(120, 150, 190));
    draw_btn(fb, 126, 164, 60, 24, "OBRA",  C15(68, 56, 36), C15(210, 170, 85));
    draw_btn(fb, 190, 164, 64, 24, "X:PANT",C15(34, 72, 124),C15(100, 175, 255));
}

void render_menu_top(const GameState *g, u16 *fb) {
    fill_rect(fb, 0, 0, DS_W, DS_H, C15(14, 20, 32));
    draw_rect(fb, 6, 6, DS_W - 12, DS_H - 12, C15(210, 170, 75));
    draw_text(fb, 68, 22, "EMPIRES DS (TWL)", C15(250, 210, 85));
    draw_text(fb, 40, 36, "AGE OF EMPIRES II - DSI PORT", C15(160, 185, 215));

    const CivDef *c = &CIV_DEFS[g->menuCiv];
    fill_rect(fb, 20, 58, 216, 68, C15(24, 34, 52));
    draw_rect(fb, 20, 58, 216, 68, C15(80, 130, 195));
    draw_text(fb, 30, 68, "CIV (< / >):", C15(160, 185, 210));
    draw_text(fb, 108, 68, c->name, C15(255, 235, 130));
    draw_text(fb, 30, 86, "BONO:", C15(160, 185, 210));
    draw_text(fb, 68, 86, c->bonusShort, C15(120, 240, 150));
    draw_text(fb, 30, 102, "UNICA:", C15(160, 185, 210));
    draw_text(fb, 74, 102, c->uniqueName, C15(225, 150, 245));

    char rbuf[32];
    snprintf(rbuf, sizeof(rbuf), "RIVALES (^ / v): %d", g->rivalCount);
    draw_text(fb, 60, 140, rbuf, C15(245, 200, 100));
    draw_text(fb, 42, 162, "X: PANTALLA  START: JUGAR", C15(180, 210, 235));
}

void render_menu_bottom(const GameState *g, u16 *fb) {
    fill_rect(fb, 0, 0, DS_W, DS_H, C15(18, 26, 40));
    draw_text(fb, 26, 20, "CONTROLES NINTENDO DSI:", C15(250, 215, 95));
    draw_text(fb, 18, 40, "- CRUCETA: MOVER CAMARA", C15(215, 225, 240));
    draw_text(fb, 18, 54, "- X: CAMBIAR PANT. ARRIBA/ABAJO", C15(120, 215, 255));
    draw_text(fb, 18, 68, "- Y: CENTRO URBANO", C15(215, 225, 240));
    draw_text(fb, 18, 82, "- A: ORDEN / CONSTRUIR", C15(215, 225, 240));
    draw_text(fb, 18, 96, "- B: CANCELAR  SELECT: OBRAS", C15(215, 225, 240));
    draw_text(fb, 18, 110, "- SIN BOTONES L NI R", C15(130, 235, 145));

    char sbuf[32];
    snprintf(sbuf, sizeof(sbuf), "JUEGO: %s", g->gameOnBottom ? "ABAJO" : "ARRIBA");
    draw_text(fb, 76, 128, sbuf, C15(250, 220, 120));

    draw_btn(fb, 68, 146, 120, 32, "  INICIAR!", C15(34, 108, 62), C15(100, 235, 140));
}
