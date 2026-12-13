#include "game.h"
#include "font.h"
#include "png_loader.h"
#include "music.h"
#include <stdio.h>
#include <string.h>

#define C32(r, g, b) emp_rgb24((u8)(r), (u8)(g), (u8)(b))

static int gClipY0 = 0;
static int gClipY1 = EMP_VITA_H;

static void set_clip_y(int y0, int y1) {
    gClipY0 = y0 < 0 ? 0 : y0;
    gClipY1 = y1 > EMP_VITA_H ? EMP_VITA_H : y1;
}

static inline void put_px(u32 *fb, int x, int y, u32 col) {
    if ((unsigned)x < (unsigned)EMP_VITA_W && y >= gClipY0 && y < gClipY1) {
        fb[y * EMP_VITA_W + x] = col;
    }
}

static void fill_screen_fast(u32 *fb, u32 col) {
    int total = EMP_VITA_W * EMP_VITA_H;
    for (int i = 0; i < total; i++) fb[i] = col;
}

static void fill_rect(u32 *fb, int x, int y, int w, int h, u32 col) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < gClipY0 ? gClipY0 : y;
    int x1 = (x + w > EMP_VITA_W) ? EMP_VITA_W : (x + w);
    int y1 = (y + h > gClipY1) ? gClipY1 : (y + h);
    if (x0 >= x1 || y0 >= y1) return;

    for (int py = y0; py < y1; py++) {
        u32 *row = &fb[py * EMP_VITA_W];
        for (int px = x0; px < x1; px++) row[px] = col;
    }
}

static void draw_rect(u32 *fb, int x, int y, int w, int h, u32 col) {
    for (int i = 0; i < w; i++) {
        put_px(fb, x + i, y, col);
        put_px(fb, x + i, y + h - 1, col);
    }
    for (int j = 0; j < h; j++) {
        put_px(fb, x, y + j, col);
        put_px(fb, x + w - 1, y + j, col);
    }
}

static void draw_char(u32 *fb, int x, int y, char c, u32 col) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    int idx = (int)c - 32;
    if (idx < 0 || idx > 63) idx = 0;
    const uint8_t *glyph = FONT_5X7[idx];
    for (int colIdx = 0; colIdx < 5; colIdx++) {
        uint8_t bits = glyph[colIdx];
        for (int row = 0; row < 7; row++) {
            if (bits & (1 << row)) put_px(fb, x + colIdx, y + row, col);
        }
    }
}

static void draw_text(u32 *fb, int x, int y, const char *s, u32 col) {
    int cx = x;
    while (*s) {
        draw_char(fb, cx, y, *s, col);
        cx += 6;
        s++;
    }
}

static void draw_text_max(u32 *fb, int x, int y, const char *s, int maxChars, u32 col) {
    int cx = x;
    for (int i = 0; s[i] && i < maxChars; i++) {
        draw_char(fb, cx, y, s[i], col);
        cx += 6;
    }
}

static const uint8_t ISO_SPANS[13] = {0, 2, 4, 6, 8, 10, 12, 10, 8, 6, 4, 2, 0};

static void draw_iso_diamond_fast(u32 *fb, int cx, int topY, u32 col, u32 border) {
    int dy0 = (topY < gClipY0) ? (gClipY0 - topY) : 0;
    int dy1 = (topY + 12 >= gClipY1) ? (gClipY1 - 1 - topY) : 12;
    if (dy0 > dy1) return;

    for (int dy = dy0; dy <= dy1; dy++) {
        int span = ISO_SPANS[dy];
        int rx0 = cx - span;
        int rx1 = cx + span;
        if (rx1 < 0 || rx0 >= EMP_VITA_W) continue;

        u32 *row = &fb[(topY + dy) * EMP_VITA_W];
        int x0 = rx0 < 0 ? 0 : rx0;
        int x1 = rx1 >= EMP_VITA_W ? EMP_VITA_W - 1 : rx1;
        for (int px = x0; px <= x1; px++) {
            row[px] = (px == rx0 || px == rx1) ? border : col;
        }
    }
}

static void draw_iso_diamond_outline(u32 *fb, int cx, int topY, u32 col, u32 border) {
    for (int dy = 0; dy <= 12; dy++) {
        int py = topY + dy;
        if (py < gClipY0 || py >= gClipY1) continue;
        int span = ISO_SPANS[dy];
        int x0 = cx - span, x1 = cx + span;
        put_px(fb, x0, py, border);
        put_px(fb, x1, py, border);
        for (int px = x0 + 1; px < x1; px++) {
            if (((px + py) & 1) == 0) put_px(fb, px, py, col);
        }
    }
}

static u32 faction_color(uint8_t owner) {
    if (owner == FACTION_PLAYER) return C32(52, 152, 255);
    if (owner == FACTION_AI1) return C32(252, 60, 60);
    return C32(255, 198, 42);
}

static void blit_sd_texture(u32 *fb, const SDTexture *tex, int sx, int bottomY, u32 teamCol, uint8_t flipX, uint8_t fogState) {
    int w = tex->width;
    int h = tex->height;
    int x0 = sx - (w >> 1);
    int y0 = bottomY - h + 4;

    int ty0 = (y0 < gClipY0) ? (gClipY0 - y0) : 0;
    int ty1 = (y0 + h > gClipY1) ? (gClipY1 - y0) : h;
    int tx0 = x0 < 0 ? -x0 : 0;
    int tx1 = (x0 + w > EMP_VITA_W) ? (EMP_VITA_W - x0) : w;

    for (int ty = ty0; ty < ty1; ty++) {
        const u32 *srcRow = &tex->pixels[ty * w];
        const uint8_t *alphaRow = &tex->alpha[ty * w];
        u32 *dstRow = &fb[(y0 + ty) * EMP_VITA_W + x0];
        if (flipX) {
            for (int tx = tx0; tx < tx1; tx++) {
                int sIdx = w - 1 - tx;
                if (alphaRow[sIdx]) {
                    u32 px = srcRow[sIdx];
                    dstRow[tx] = (fogState == 1) ? emp_dim50(px) : px;
                }
            }
        } else {
            for (int tx = tx0; tx < tx1; tx++) {
                if (alphaRow[tx]) {
                    u32 px = srcRow[tx];
                    dstRow[tx] = (fogState == 1) ? emp_dim50(px) : px;
                }
            }
        }
    }
    if (teamCol != 0) {
        fill_rect(fb, sx - 3, bottomY - 1, 7, 3, teamCol);
        draw_rect(fb, sx - 3, bottomY - 1, 7, 3, C32(16, 20, 28));
    }
}

static void draw_tree(u32 *fb, int sx, int sy, uint8_t fogState, uint8_t biome) {
    const SDTexture *envTree = textures_get(TEX_ENV_TREE);
    if (envTree) {
        blit_sd_texture(fb, envTree, sx, sy + 2, 0, 0, fogState);
        return;
    }
    uint8_t isSnow = (biome == BIOME_SNOW);
    uint8_t isDesert = (biome == BIOME_DESERT);
    fill_rect(fb, sx - 3, sy + 1, 7, 2, isSnow ? C32(138, 162, 188) : C32(20, 56, 20));
    u32 trunk = fogState == 2 ? C32(124, 76, 36) : C32(60, 38, 20);
    u32 leaf1 = isSnow ? (fogState == 2 ? C32(34, 108, 92) : C32(18, 56, 48))
                       : (isDesert ? (fogState == 2 ? C32(62, 138, 42) : C32(32, 72, 22))
                                   : (fogState == 2 ? C32(28, 134, 46) : C32(14, 68, 24)));
    u32 leaf2 = isSnow ? (fogState == 2 ? C32(50, 142, 120) : C32(26, 74, 64))
                       : (isDesert ? (fogState == 2 ? C32(94, 174, 56) : C32(48, 88, 28))
                                   : (fogState == 2 ? C32(48, 176, 62) : C32(24, 92, 32)));
    u32 leaf3 = isSnow ? (fogState == 2 ? C32(236, 246, 255) : C32(120, 134, 148))
                       : (isDesert ? (fogState == 2 ? C32(128, 204, 72) : C32(64, 102, 36))
                                   : (fogState == 2 ? C32(82, 212, 86) : C32(42, 108, 44)));
    fill_rect(fb, sx - 1, sy - 6, 3, 7, trunk);
    fill_rect(fb, sx - 6, sy - 12, 13, 6, leaf1);
    fill_rect(fb, sx - 4, sy - 16, 9, 5, leaf2);
    fill_rect(fb, sx - 2, sy - 19, 5, 3, leaf3);
    if (isSnow && fogState == 2) {
        put_px(fb, sx - 4, sy - 12, C32(240, 248, 255));
        put_px(fb, sx + 3, sy - 12, C32(240, 248, 255));
    }
}

static void draw_building_sprite(u32 *fb, const Building *b, int sx, int sy, int32_t frame) {
    u32 team = faction_color(b->owner);
    TexSlot slot = (TexSlot)(TEX_BLD_TC + b->type);
    const SDTexture *sdTex = b->built ? textures_get(slot) : textures_get(TEX_BLD_CONSTRUCTION);
    if (!b->built && !sdTex) sdTex = NULL;

    int w = BLD_STATS[b->type].size * 12;
    int h = (b->type == BLD_CASTLE || b->type == BLD_TC) ? 18 : (b->type == BLD_TOWER ? 22 : (b->type == BLD_WALL ? 9 : 13));
    if (b->type == BLD_HOUSE) { w = 13; h = 10; }
    else if (b->type == BLD_FARM) { w = 22; h = 6; }
    else if (b->type == BLD_MILL || b->type == BLD_LUMBER_CAMP || b->type == BLD_MINING_CAMP) { w = 18; h = 13; }

    fill_rect(fb, sx - (w >> 1) + 2, sy, w, 3, C32(20, 28, 20));

    if (sdTex) {
        blit_sd_texture(fb, sdTex, sx, sy, team, 0, 2);
        w = sdTex->width;
        h = sdTex->height;
    } else if (!b->built) {
        fill_rect(fb, sx - (w >> 1), sy - 8, w, 8, C32(148, 114, 62));
        draw_rect(fb, sx - (w >> 1), sy - 8, w, 8, C32(215, 168, 86));
        fill_rect(fb, sx - (w >> 1) + 2, sy - 11, 2, 11, C32(182, 134, 72));
        fill_rect(fb, sx + (w >> 1) - 4, sy - 11, 2, 11, C32(182, 134, 72));
        fill_rect(fb, sx, sy - 14, 1, 6, C32(230, 230, 230));
        fill_rect(fb, sx + 1, sy - 14, 4, 3, team);
    } else if (b->type == BLD_FARM) {
        fill_rect(fb, sx - 11, sy - 7, 22, 8, C32(128, 86, 36));
        for (int r = -9; r <= 7; r += 4) {
            fill_rect(fb, sx + r, sy - 6, 2, 6, C32(218, 186, 60));
        }
        draw_rect(fb, sx - 11, sy - 7, 22, 8, team);
    } else if (b->type == BLD_MILL) {
        fill_rect(fb, sx - 6, sy - 14, 12, 14, C32(218, 200, 162));
        fill_rect(fb, sx - 7, sy - 18, 14, 5, team);
        int arm = (frame >> 3) & 1;
        fill_rect(fb, sx - 8, sy - 13 + arm, 16, 2, C32(238, 224, 186));
        fill_rect(fb, sx - 1, sy - 20 + arm, 2, 16, C32(238, 224, 186));
    } else if (b->type == BLD_LUMBER_CAMP) {
        fill_rect(fb, sx - 8, sy - 11, 16, 11, C32(158, 102, 52));
        fill_rect(fb, sx - 9, sy - 15, 18, 5, team);
        fill_rect(fb, sx - 6, sy - 5, 6, 3, C32(210, 154, 86));
    } else if (b->type == BLD_MINING_CAMP) {
        fill_rect(fb, sx - 8, sy - 11, 16, 11, C32(142, 148, 160));
        fill_rect(fb, sx - 9, sy - 15, 18, 5, team);
        fill_rect(fb, sx - 5, sy - 4, 5, 4, C32(248, 206, 54));
    } else {
        u32 wall = C32(216, 202, 168);
        u32 wallShade = C32(162, 150, 124);
        u32 roof = team;
        if (b->type == BLD_DOCK) wall = C32(148, 102, 58);

        fill_rect(fb, sx - (w >> 1), sy - h, w, h, wall);
        fill_rect(fb, sx, sy - h, w >> 1, h, wallShade);
        fill_rect(fb, sx - (w >> 1) - 1, sy - h - 4, w + 2, 5, roof);
        if (b->type == BLD_CASTLE || b->type == BLD_TOWER || b->type == BLD_TC) {
            for (int m = -(w >> 1); m < (w >> 1); m += 4) {
                fill_rect(fb, sx + m, sy - h - 6, 2, 2, wall);
            }
            fill_rect(fb, sx - 2, sy - 7, 4, 7, C32(64, 44, 28));
        }
        draw_rect(fb, sx - (w >> 1), sy - h, w, h, C32(38, 34, 28));
        fill_rect(fb, sx, sy - h - 11, 1, 6, C32(220, 220, 220));
        fill_rect(fb, sx + 1, sy - h - 11, 4, 3, team);
    }

    if (b->hp < (b->maxHp >> 1)) {
        int flick = (frame >> 2) & 3;
        fill_rect(fb, sx - 4 + flick, sy - h + 2, 3, 4, C32(250, 120, 20));
        fill_rect(fb, sx - 3 + flick, sy - h + 1, 2, 2, C32(255, 230, 60));
    }

    if (b->selected) {
        draw_rect(fb, sx - (w >> 1) - 2, sy - h - 5, w + 4, h + 7, C32(64, 255, 96));
    }
    if (b->hp < b->maxHp) {
        int bw = w > 24 ? 24 : w;
        int filled = (b->hp * bw) / b->maxHp;
        fill_rect(fb, sx - (bw >> 1), sy - h - 8, bw, 2, C32(120, 20, 20));
        fill_rect(fb, sx - (bw >> 1), sy - h - 8, filled, 2, C32(50, 235, 70));
    }
}

static void draw_unit_sprite(u32 *fb, const Unit *u, int sx, int sy) {
    u32 team = faction_color(u->owner);
    TexSlot slot = (TexSlot)(TEX_UNIT_VILLAGER + u->type);
    if (u->type == UNIT_SCOUT && textures_get(TEX_UNIT_KNIGHT)) {
        slot = TEX_UNIT_KNIGHT;
    }
    const SDTexture *sdTex = textures_get(slot);
    int step = ((u->animTick >> 3) & 1) && u->state != USTATE_IDLE ? 1 : 0;
    int dir = u->facingLeft ? -1 : 1;

    fill_rect(fb, sx - 4, sy, 9, 2, C32(22, 30, 22));
    if (u->selected) {
        draw_rect(fb, sx - 6, sy - 2, 13, 5, C32(64, 255, 96));
    }

    if (sdTex) {
        blit_sd_texture(fb, sdTex, sx, sy + step, team, u->facingLeft, 2);
    } else if (u->type == UNIT_FISHING || u->type == UNIT_GALLEY) {
        fill_rect(fb, sx - 7, sy - 4 + step, 14, 4, C32(136, 86, 46));
        put_px(fb, sx + dir * 7, sy - 5 + step, C32(168, 108, 60));
        fill_rect(fb, sx - 1, sy - 13 + step, 1, 9, C32(95, 60, 32));
        int sailX = (dir > 0) ? sx : (sx - 6);
        fill_rect(fb, sailX, sy - 12 + step, 6, 6, u->type == UNIT_GALLEY ? team : C32(236, 236, 224));
    } else if (u->type == UNIT_RAM || u->type == UNIT_MANGONEL) {
        fill_rect(fb, sx - 6, sy - 6 + step, 12, 5, C32(140, 92, 48));
        fill_rect(fb, sx - 5, sy - 2, 3, 3, C32(65, 42, 24));
        fill_rect(fb, sx + 2, sy - 2, 3, 3, C32(65, 42, 24));
        if (u->type == UNIT_MANGONEL) {
            fill_rect(fb, sx - 1, sy - 11 + step, 2, 6, C32(110, 74, 38));
            fill_rect(fb, sx + (dir > 0 ? -1 : -3), sy - 12 + step, 4, 2, C32(180, 185, 195));
        } else {
            fill_rect(fb, sx - 7, sy - 7 + step, 14, 3, team);
            fill_rect(fb, sx + dir * 6, sy - 5 + step, 3, 2, C32(185, 195, 205));
        }
    } else if (u->type == UNIT_SCOUT) {
        fill_rect(fb, sx - 5, sy - 5 + step, 10, 4, C32(168, 112, 62));
        fill_rect(fb, sx - 4, sy - 1 + step, 2, 2, C32(120, 78, 40));
        fill_rect(fb, sx + 2, sy - 1 + step, 2, 2, C32(120, 78, 40));
        int hx = (dir > 0) ? (sx + 3) : (sx - 6);
        fill_rect(fb, hx, sy - 9 + step, 3, 4, C32(152, 98, 52));
        put_px(fb, (dir > 0) ? (sx + 6) : (sx - 7), sy - 8 + step, C32(132, 82, 42));
        fill_rect(fb, sx - 2, sy - 10 + step, 4, 5, team);
        fill_rect(fb, sx - 1, sy - 13 + step, 3, 3, C32(235, 205, 170));
        fill_rect(fb, sx - dir * 3, sy - 15 + step, 1, 7, C32(200, 200, 200));
        fill_rect(fb, sx - dir * 3 + (dir > 0 ? -3 : 1), sy - 15 + step, 3, 2, C32(250, 215, 70));
    } else if (u->type == UNIT_KNIGHT || u->type == UNIT_UNIQUE) {
        fill_rect(fb, sx - 5, sy - 6 + step, 10, 5, C32(145, 96, 56));
        int hx = (dir > 0) ? (sx + 4) : (sx - 6);
        fill_rect(fb, hx, sy - 9 + step, 2, 4, C32(125, 82, 46));
        fill_rect(fb, sx - 2, sy - 11 + step, 5, 6, team);
        fill_rect(fb, sx - 1, sy - 14 + step, 3, 3, C32(235, 205, 170));
        fill_rect(fb, sx + dir * 4, sy - 13 + step, 1, 7, C32(215, 225, 240));
    } else {
        fill_rect(fb, sx - 2, sy - 7 + step, 5, 6, team);
        fill_rect(fb, sx - 1, sy - 10 + step, 3, 3, C32(235, 205, 170));
        put_px(fb, sx + dir, sy - 9 + step, C32(40, 30, 25));
        if (u->type == UNIT_ARCHER || u->type == UNIT_SKIRMISHER) {
            put_px(fb, sx + dir * 3, sy - 7 + step, C32(180, 130, 60));
            put_px(fb, sx + dir * 3, sy - 5 + step, C32(180, 130, 60));
        } else if (u->type == UNIT_MILITIA || u->type == UNIT_SPEARMAN) {
            fill_rect(fb, sx + dir * 3, sy - 11 + step, 1, 7, C32(210, 220, 235));
        }
    }

    if (u->hp < u->maxHp) {
        int filled = (u->hp * 8) / u->maxHp;
        fill_rect(fb, sx - 4, sy - 17, 8, 2, C32(140, 20, 20));
        fill_rect(fb, sx - 4, sy - 17, filled, 2, C32(60, 235, 70));
    }
}

static void draw_btn(u32 *fb, int x, int y, int w, int h, const char *label, u32 bg, u32 brd) {
    fill_rect(fb, x, y, w, h, bg);
    draw_rect(fb, x, y, w, h, brd);
    if (w > 4 && h > 4) {
        fill_rect(fb, x + 1, y + 1, w - 2, 1, C32(215, 228, 245));
        fill_rect(fb, x + 1, y + 1, 1, h - 2, C32(215, 228, 245));
        fill_rect(fb, x + 1, y + h - 2, w - 2, 1, C32(12, 16, 26));
        fill_rect(fb, x + w - 2, y + 1, 1, h - 2, C32(12, 16, 26));
    }
    int maxChars = (w - 4) / 6;
    if (maxChars > 0) draw_text_max(fb, x + 3, y + ((h - 7) >> 1), label, maxChars, C32(245, 248, 255));
}

static void draw_pause_overlay(const GameState *g, u32 *fb) {
    set_clip_y(0, EMP_VITA_H);
    int ox = 128, oy = 32, ow = 224, oh = 208;
    fill_rect(fb, ox, oy, ow, oh, C32(14, 20, 32));
    draw_rect(fb, ox, oy, ow, oh, C32(230, 185, 70));
    draw_rect(fb, ox + 2, oy + 2, ow - 4, oh - 4, C32(85, 115, 160));
    draw_text(fb, ox + 78, oy + 9, "MENU PAUSA", C32(255, 220, 95));

    char musMuteLbl[32];
    char musTrackLbl[32];
    snprintf(musMuteLbl, sizeof(musMuteLbl), "MUSICA: %s", music_is_muted() ? "SILENCIO" : "ACTIVA");
    snprintf(musTrackLbl, sizeof(musTrackLbl), "PISTA: %s", music_status_label());
    const char *items[6] = {
        "REANUDAR PARTIDA",
        "GUARDAR EN UX0",
        "CARGAR DE UX0",
        musMuteLbl,
        musTrackLbl,
        "SALIR AL MENU"
    };

    for (int i = 0; i < 6; i++) {
        int y = 58 + i * 24;
        uint8_t sel = (g->pauseSel == i);
        u32 bg = sel ? C32(42, 74, 118) : C32(22, 32, 48);
        u32 brd = sel ? C32(245, 205, 85) : C32(65, 88, 122);
        fill_rect(fb, 140, y, 200, 20, bg);
        draw_rect(fb, 140, y, 200, 20, brd);
        draw_text(fb, 148, y + 6, items[i], sel ? C32(255, 245, 175) : C32(205, 220, 238));
    }

    if (g->statusTimer > 0 && g->statusMsg[0]) {
        fill_rect(fb, 140, 208, 200, 18, C32(20, 48, 34));
        draw_rect(fb, 140, 208, 200, 18, C32(80, 185, 115));
        draw_text(fb, 148, 214, g->statusMsg, C32(135, 250, 155));
    } else {
        draw_text(fb, 144, 214, "X:ELEGIR   O:VOLVER", C32(170, 190, 215));
    }
}

static void draw_res_icon(u32 *fb, int x, int y, int kind) {
    if (kind == 0) {
        fill_rect(fb, x, y + 1, 6, 4, C32(145, 92, 48));
        fill_rect(fb, x + 4, y + 1, 2, 4, C32(198, 148, 86));
    } else if (kind == 1) {
        fill_rect(fb, x + 1, y + 1, 4, 5, C32(220, 52, 58));
        put_px(fb, x + 2, y, C32(72, 200, 72));
    } else if (kind == 2) {
        fill_rect(fb, x + 1, y + 1, 4, 4, C32(245, 200, 48));
        put_px(fb, x + 2, y + 2, C32(255, 246, 170));
    } else if (kind == 3) {
        fill_rect(fb, x, y + 1, 5, 4, C32(160, 168, 178));
        put_px(fb, x + 1, y + 2, C32(215, 222, 232));
    } else {
        fill_rect(fb, x + 1, y + 1, 4, 3, C32(105, 225, 130));
        fill_rect(fb, x, y + 4, 6, 2, C32(70, 165, 95));
    }
}

static u32 gMiniCache[MAP_SIZE * MAP_SIZE];
static int32_t gMiniCacheFrame = -999;

void render_invalidate_minimap(void) { gMiniCacheFrame = -999; }

static void refresh_minimap_cache(const GameState *g) {
    u32 bg = C32(8, 12, 18);
    for (int i = 0; i < MAP_SIZE * MAP_SIZE; i++) gMiniCache[i] = bg;

    for (int y = 0; y < MAP_SIZE; y++) {
        u32 *row = &gMiniCache[y * MAP_SIZE];
        for (int x = 0; x < MAP_SIZE; x++) {
            if (g->fog[y][x] == 0) continue;
            uint8_t t = g->tiles[y][x];
            u32 mc = C32(56, 146, 48);
            if (t == TILE_WATER) mc = C32(34, 114, 212);
            else if (t == TILE_SAND) mc = C32(216, 188, 112);
            else if (t == TILE_SNOW) mc = C32(228, 240, 252);
            else if (t == TILE_ROCK) mc = C32(124, 118, 112);
            else if (t == TILE_FOREST) mc = (g->activeBiome == BIOME_SNOW) ? C32(34, 108, 92) : C32(22, 92, 28);
            else if (t == TILE_GOLD) mc = C32(252, 206, 42);
            else if (t == TILE_STONE) mc = C32(174, 182, 192);
            row[x] = mc;
        }
    }
    gMiniCacheFrame = g->frameCount;
}

static const char *MAP_NAMES[MAP_COUNT] = {
    "LLANURA",
    "ISLAS",
    "PASO MONT.",
    "TUNDRA",
    "SEMILLA"
};

static const char *BIOME_NAMES[BIOME_COUNT] = {
    "PRADERA",
    "DESIERTO",
    "NIEVE"
};

static const char *DIFF_NAMES[DIFF_COUNT] = {
    "FACIL",
    "NORMAL",
    "DIFICIL",
    "PACIFICO"
};

static void draw_royal_crest(u32 *fb, int cx, int cy, int pulse) {
    u32 gold = pulse ? C32(255, 224, 90) : C32(235, 190, 62);
    fill_rect(fb, cx - 26, cy - 26, 52, 52, C32(24, 38, 68));
    draw_rect(fb, cx - 26, cy - 26, 52, 52, gold);
    draw_rect(fb, cx - 24, cy - 24, 48, 48, C32(130, 42, 46));
    fill_rect(fb, cx - 16, cy - 4, 32, 5, gold);
    fill_rect(fb, cx - 2, cy - 18, 5, 36, C32(228, 238, 252));
    fill_rect(fb, cx - 10, cy - 12, 20, 3, gold);
    fill_rect(fb, cx - 7, cy + 6, 14, 12, C32(216, 172, 64));
}

static void render_menu_screen(const GameState *g, u32 *fb) {
    set_clip_y(0, EMP_VITA_H);
    fill_screen_fast(fb, C32(10, 16, 30));
    draw_rect(fb, 4, 4, EMP_VITA_W - 8, EMP_VITA_H - 8, C32(238, 192, 68));
    draw_rect(fb, 7, 7, EMP_VITA_W - 14, EMP_VITA_H - 14, C32(64, 96, 148));

    if (g->screen == SCREEN_INTRO) {
        int bar = (g->introTimer * 240) / 150;
        if (bar > 240) bar = 240;
        draw_royal_crest(fb, EMP_VITA_W >> 1, 92, (g->frameCount >> 4) & 1);
        draw_text(fb, 188, 134, "EMPIRES CHRONICLE", C32(255, 224, 96));
        draw_text(fb, 176, 152, "EDICION PS VITA", C32(150, 210, 255));
        fill_rect(fb, 120, 184, 240, 10, C32(18, 26, 46));
        draw_rect(fb, 120, 184, 240, 10, C32(215, 172, 74));
        fill_rect(fb, 122, 186, bar, 6, C32(80, 230, 135));
        return;
    }

    if (g->screen == SCREEN_TITLE) {
        fill_rect(fb, 20, 16, EMP_VITA_W - 40, 42, C32(24, 38, 68));
        draw_rect(fb, 20, 16, EMP_VITA_W - 40, 42, C32(238, 192, 68));
        draw_text(fb, 176, 26, "EMPIRES PS VITA", C32(255, 228, 105));
        draw_text(fb, 170, 42, "EDICION DEFINITIVA", C32(145, 215, 255));
        draw_royal_crest(fb, EMP_VITA_W >> 1, 112, (g->frameCount >> 4) & 1);
        if ((g->frameCount >> 4) & 1) {
            draw_text(fb, 156, 166, "TOCA LA PANTALLA O PULSA X", C32(255, 240, 140));
        }
        draw_btn(fb, 140, 188, 200, 38, "   TOCA PARA EMPEZAR", C32(36, 126, 68), C32(255, 218, 86));
        char info[48];
        snprintf(info, sizeof(info), "UX0:OK   TEX:%d/%d   MUS:%s",
                 textures_loaded_count(), TEX_SLOT_COUNT, music_status_label());
        draw_text(fb, 134, 240, info, C32(135, 228, 185));
        return;
    }

    fill_rect(fb, 8, 8, EMP_VITA_W - 16, 22, C32(26, 42, 74));
    draw_text(fb, 16, 14, "EMPIRES PS VITA", C32(255, 224, 96));
    char hwbuf[48];
    snprintf(hwbuf, sizeof(hwbuf), "UX0:OK  TEX:%d/%d  MUS:%s",
             textures_loaded_count(), TEX_SLOT_COUNT, music_status_label());
    draw_text(fb, 228, 14, hwbuf, C32(140, 228, 185));

    if (g->lan.state != LAN_NONE) {
        fill_rect(fb, 40, 48, 400, 182, C32(20, 30, 46));
        draw_rect(fb, 40, 48, 400, 182, C32(80, 180, 245));
        draw_text(fb, 60, 62,
                  g->lan.isHost ? "SALA WIFI CROSS-PLAY (HOST)" : "BUSCAR PARTIDA WIFI (DS/3DS/VITA)",
                  C32(255, 232, 110));
        draw_text(fb, 60, 86, g->lan.statusText, C32(120, 245, 165));
        if (g->lan.myIpStr[0]) {
            char ipb[48];
            snprintf(ipb, sizeof(ipb), "IP VITA: %s", g->lan.myIpStr);
            draw_text(fb, 60, 108, ipb, C32(200, 225, 245));
        }
        if (g->lan.peerFound) {
            char pb[48];
            snprintf(pb, sizeof(pb), "RIVAL: %s (%s)", g->lan.peerIpStr, CIV_DEFS[g->lan.peerCiv % CIV_COUNT].name);
            draw_text(fb, 60, 128, pb, C32(250, 208, 105));
        }
        draw_btn(fb, 60, 182, 160, 30, "O: VOLVER AL MENU", C32(118, 42, 46), C32(235, 120, 120));
        if (g->lan.peerFound) {
            draw_btn(fb, 260, 182, 160, 30,
                     g->lan.isHost ? "START: EMPEZAR!" : "X: UNIRSE!",
                     C32(36, 124, 68), C32(120, 250, 155));
        }
        return;
    }

    const char *tabNames[MENU_TAB_COUNT] = {"MAPA", "JUEGO", "PAIS", "ONLINE", "START"};
    for (int i = 0; i < MENU_TAB_COUNT; i++) {
        int y0 = 34 + i * 44;
        uint8_t active = (g->menuTab == i);
        u32 bg = (i == MENU_TAB_START) ? C32(36, 126, 68) : (active ? C32(48, 86, 146) : C32(24, 36, 58));
        u32 brd = (i == MENU_TAB_START) ? C32(125, 255, 160) : (active ? C32(255, 215, 86) : C32(78, 108, 152));
        draw_btn(fb, 12, y0, 136, 38, tabNames[i], bg, brd);
    }

    fill_rect(fb, 158, 34, 308, 220, C32(18, 28, 48));
    draw_rect(fb, 158, 34, 308, 220, C32(82, 118, 172));
    fill_rect(fb, 158, 34, 308, 18, C32(32, 52, 88));
    draw_text(fb, 168, 39, tabNames[g->menuTab % MENU_TAB_COUNT], C32(255, 224, 96));

    char rowLbl[3][44];
    rowLbl[0][0] = rowLbl[1][0] = rowLbl[2][0] = '\0';
    if (g->menuTab == MENU_TAB_MAPA) {
        snprintf(rowLbl[0], sizeof(rowLbl[0]), "< MAPA: %s >", MAP_NAMES[g->menuMap % MAP_COUNT]);
        if (g->menuMap == MAP_SEED) {
            snprintf(rowLbl[1], sizeof(rowLbl[1]), "SEMILLA:%06X (%s)", (unsigned)(g->mapSeed & 0xFFFFFFu), BIOME_NAMES[g->menuBiome % BIOME_COUNT]);
        } else {
            snprintf(rowLbl[1], sizeof(rowLbl[1]), "BIOMA: %s", g->menuMap == MAP_SNOW ? "NIEVE" : "PRADERA");
        }
        snprintf(rowLbl[2], sizeof(rowLbl[2]), "INICIAR PARTIDA AHORA!");
    } else if (g->menuTab == MENU_TAB_JUEGO) {
        snprintf(rowLbl[0], sizeof(rowLbl[0]), "< RIVALES IA: %d >", g->rivalCount);
        snprintf(rowLbl[1], sizeof(rowLbl[1]), "< DIFICULTAD: %s >", DIFF_NAMES[g->difficulty % DIFF_COUNT]);
        snprintf(rowLbl[2], sizeof(rowLbl[2]), "%s", g->hasSaveFile ? "CARGAR PARTIDA (UX0 OK)" : "UX0 SIN PARTIDA");
    } else if (g->menuTab == MENU_TAB_PAIS) {
        const CivDef *c = &CIV_DEFS[g->menuCiv % CIV_COUNT];
        snprintf(rowLbl[0], sizeof(rowLbl[0]), "< TU PAIS: %s >", c->name);
        snprintf(rowLbl[1], sizeof(rowLbl[1]), "< RIVAL IA1: %s >", CIV_DEFS[g->aiCiv[1] % CIV_COUNT].name);
        snprintf(rowLbl[2], sizeof(rowLbl[2]), "< RIVAL IA2: %s >", CIV_DEFS[g->aiCiv[2] % CIV_COUNT].name);
    } else {
        snprintf(rowLbl[0], sizeof(rowLbl[0]), "ONLINE WIFI: %s", g->onlineEnabled ? "SI (ACTIVO)" : "NO (LOCAL)");
        snprintf(rowLbl[1], sizeof(rowLbl[1]), "ROL: %s", g->onlineHostMode ? "CREAR SALA (HOST)" : "UNIRSE A SALA");
        snprintf(rowLbl[2], sizeof(rowLbl[2]), "CONECTAR SALA WIFI (UDP)");
    }

    for (int r = 0; r < 3; r++) {
        int ry = 56 + r * 54;
        uint8_t sel = (g->menuRow == r + 1);
        draw_btn(fb, 164, ry, 296, 42, rowLbl[r],
                 sel ? C32(46, 82, 134) : C32(26, 40, 66),
                 sel ? C32(255, 215, 86) : C32(78, 110, 158));
    }

    const CivDef *c = &CIV_DEFS[g->menuCiv % CIV_COUNT];
    char sum[52];
    snprintf(sum, sizeof(sum), "%s | %s | UNICA: %s", c->name, c->bonusShort, c->uniqueName);
    draw_text_max(fb, 166, 224, sum, 48, C32(140, 235, 175));
    if (g->statusTimer > 0 && g->statusMsg[0]) {
        draw_text_max(fb, 166, 238, g->statusMsg, 48, C32(255, 236, 120));
    } else {
        draw_text(fb, 166, 238, "TRIANGULO:PANT  START:JUGAR", C32(180, 210, 238));
    }
}

void render_vita_frame(const GameState *g, u32 *fb) {
    if (g->inMenu) {
        render_menu_screen(g, fb);
        return;
    }

    // 1. Top Resource & Status Bar (y = 0..17)
    set_clip_y(0, EMP_VITA_H);
    fill_rect(fb, 0, 0, EMP_VITA_W, EMP_TOPBAR_H, C32(22, 32, 48));
    fill_rect(fb, 0, EMP_TOPBAR_H - 1, EMP_VITA_W, 1, C32(215, 172, 74));

    const FactionState *f = &g->factions[g->localFaction];
    char buf[48];

    draw_res_icon(fb, 3, 5, 0);
    snprintf(buf, sizeof(buf), "%d", f->wood);
    draw_text(fb, 11, 5, buf, C32(235, 195, 135));

    draw_res_icon(fb, 52, 5, 1);
    snprintf(buf, sizeof(buf), "%d", f->food);
    draw_text(fb, 60, 5, buf, C32(255, 160, 160));

    draw_res_icon(fb, 102, 5, 2);
    snprintf(buf, sizeof(buf), "%d", f->gold);
    draw_text(fb, 110, 5, buf, C32(255, 225, 95));

    draw_res_icon(fb, 150, 5, 3);
    snprintf(buf, sizeof(buf), "%d", f->stone);
    draw_text(fb, 158, 5, buf, C32(195, 208, 224));

    draw_res_icon(fb, 198, 5, 4);
    snprintf(buf, sizeof(buf), "%d/%d", f->pop, f->popCap);
    draw_text(fb, 206, 5, buf, C32(140, 235, 160));

    const char *ageShort[4] = {"ALTA", "FEUD", "CAST", "IMPE"};
    snprintf(buf, sizeof(buf), "%s %s", CIV_DEFS[f->civ].name, ageShort[f->age]);
    draw_text_max(fb, 256, 5, buf, 14, C32(135, 215, 255));

    snprintf(buf, sizeof(buf), "B:%d T:%d/%d", f->kills, textures_loaded_count(), TEX_SLOT_COUNT);
    draw_text(fb, 344, 5, buf, C32(220, 228, 238));

    draw_btn(fb, 428, 1, 50, 15, "PAUSA", C32(55, 72, 102), C32(215, 175, 85));

    // 2. Widescreen Isometric Battlefield (x = 0..479, y = 18..203)
    set_clip_y(EMP_VIEW_Y, EMP_HUD_Y);
    fill_rect(fb, 0, EMP_VIEW_Y, EMP_VITA_W, EMP_VIEW_H, C32(10, 16, 24));

    int camX = g->camX;
    int camY = g->camY;
    int halfW = EMP_VIEW_W >> 1;
    int centerY = EMP_VIEW_Y + (EMP_VIEW_H >> 1);
    int wyMin = camY - (EMP_VIEW_H >> 1) - 30;
    int wyMax = camY + (EMP_VIEW_H >> 1) + 30;
    int wxMin = camX - halfW - 38;
    int wxMax = camX + halfW + 38;

    int sumMin = (wyMin / 6) - 2;
    int sumMax = (wyMax / 6) + 2;
    int diffMin = (wxMin / 12) - 2;
    int diffMax = (wxMax / 12) + 2;

    if (sumMin < 0) sumMin = 0;
    if (sumMax > (MAP_SIZE - 1) * 2) sumMax = (MAP_SIZE - 1) * 2;

    int waterTick = (g->frameCount >> 4);
    for (int sum = sumMin; sum <= sumMax; sum++) {
        int txMin = (sum + diffMin - 1) >> 1;
        int txMax = (sum + diffMax + 1) >> 1;
        int loClamp = sum - (MAP_SIZE - 1);
        if (loClamp < 0) loClamp = 0;
        int hiClamp = (sum < MAP_SIZE - 1) ? sum : (MAP_SIZE - 1);
        if (txMin < loClamp) txMin = loClamp;
        if (txMax > hiClamp) txMax = hiClamp;

        int baseSy = sum * 6 - camY + centerY;
        if (baseSy < EMP_VIEW_Y - 24 || baseSy >= EMP_HUD_Y + 24) continue;

        for (int tx = txMin; tx <= txMax; tx++) {
            int ty = sum - tx;
            uint8_t fog = g->fog[ty][tx];
            if (fog == 0) continue;

            int sx = (tx - ty) * 12 - camX + halfW;
            if (sx < -20 || sx >= EMP_VITA_W + 20) continue;

            uint8_t t = g->tiles[ty][tx];
            int checker = (tx + ty) & 1;
            u32 col = checker ? C32(72, 164, 56) : C32(62, 150, 48);
            u32 brd = C32(52, 128, 42);
            if (t == TILE_DIRT) {
                col = C32(154, 126, 78); brd = C32(130, 104, 64);
            } else if (t == TILE_SAND) {
                col = checker ? C32(230, 200, 124) : C32(216, 186, 112);
                brd = C32(188, 160, 96);
            } else if (t == TILE_SNOW) {
                col = checker ? C32(236, 246, 255) : C32(220, 234, 248);
                brd = C32(184, 204, 228);
            } else if (t == TILE_ROCK) {
                col = C32(124, 118, 112);
                brd = C32(82, 78, 74);
            } else if (t == TILE_WATER) {
                if (g->activeBiome == BIOME_SNOW) {
                    col = (waterTick + tx + ty) & 1 ? C32(48, 138, 220) : C32(64, 156, 236);
                    brd = C32(36, 110, 188);
                } else {
                    col = (waterTick + tx + ty) & 1 ? C32(34, 118, 212) : C32(46, 136, 230);
                    brd = C32(26, 94, 178);
                }
            } else if (g->activeBiome == BIOME_DESERT) {
                col = checker ? C32(226, 194, 112) : C32(212, 180, 102);
                brd = C32(184, 154, 86);
            } else if (g->activeBiome == BIOME_SNOW) {
                col = checker ? C32(224, 238, 252) : C32(208, 224, 242);
                brd = C32(174, 194, 218);
            }
            if (fog == 1) {
                col = emp_dim50(col);
                brd = emp_dim50(brd);
            }
            draw_iso_diamond_fast(fb, sx, baseSy, col, brd);

            if (t == TILE_FOREST) {
                draw_tree(fb, sx, baseSy + 6, fog, g->activeBiome);
            } else if (t == TILE_ROCK) {
                const SDTexture *et = textures_get(TEX_ENV_ROCK);
                if (et) blit_sd_texture(fb, et, sx, baseSy + 6, 0, 0, fog);
                else {
                    u32 rk = fog == 2 ? C32(146, 138, 132) : C32(74, 70, 66);
                    u32 rkHi = fog == 2 ? ((g->activeBiome == BIOME_SNOW) ? C32(240, 246, 255) : C32(194, 188, 180)) : C32(104, 100, 96);
                    fill_rect(fb, sx - 6, baseSy - 2, 12, 8, rk);
                    fill_rect(fb, sx - 3, baseSy - 5, 6, 4, rkHi);
                }
            } else if (t == TILE_BERRY) {
                const SDTexture *et = textures_get(TEX_ENV_BERRY);
                if (et) blit_sd_texture(fb, et, sx, baseSy + 6, 0, 0, fog);
                else {
                    fill_rect(fb, sx - 4, baseSy + 2, 8, 5, fog == 2 ? C32(36, 156, 56) : C32(20, 78, 30));
                    put_px(fb, sx - 2, baseSy + 3, C32(244, 42, 68));
                    put_px(fb, sx + 1, baseSy + 4, C32(244, 42, 68));
                }
            } else if (t == TILE_GOLD) {
                const SDTexture *et = textures_get(TEX_ENV_GOLD);
                if (et) blit_sd_texture(fb, et, sx, baseSy + 6, 0, 0, fog);
                else {
                    fill_rect(fb, sx - 4, baseSy + 2, 8, 5, fog == 2 ? C32(252, 204, 44) : C32(128, 102, 24));
                    fill_rect(fb, sx - 2, baseSy + 1, 4, 2, C32(255, 244, 140));
                }
            } else if (t == TILE_STONE) {
                const SDTexture *et = textures_get(TEX_ENV_STONE);
                if (et) blit_sd_texture(fb, et, sx, baseSy + 6, 0, 0, fog);
                else {
                    fill_rect(fb, sx - 4, baseSy + 2, 8, 5, fog == 2 ? C32(174, 180, 190) : C32(88, 92, 98));
                    fill_rect(fb, sx - 2, baseSy + 1, 4, 2, C32(214, 220, 228));
                }
            }
        }
    }

    for (int i = 0; i < MAX_BUILDINGS; i++) {
        const Building *b = &g->buildings[i];
        if (!b->active) continue;
        if (b->owner != g->localFaction && g->fog[b->ty][b->tx] == 0) continue;
        int sz = BLD_STATS[b->type].size;
        int sx, sy;
        game_tile_to_screen(g, b->tx * FP_ONE + ((sz * FP_ONE) >> 1), b->ty * FP_ONE + ((sz * FP_ONE) >> 1), &sx, &sy);
        if (sx < -40 || sx >= EMP_VITA_W + 40 || sy < EMP_VIEW_Y - 40 || sy >= EMP_HUD_Y + 40) continue;
        draw_building_sprite(fb, b, sx, sy, g->frameCount);
    }

    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *u = &g->units[i];
        if (!u->active) continue;
        int ux = u->xFp >> FP_SHIFT, uy = u->yFp >> FP_SHIFT;
        if (u->owner != g->localFaction && g->fog[uy][ux] != 2) continue;
        int sx, sy;
        game_tile_to_screen(g, u->xFp, u->yFp, &sx, &sy);
        if (sx < -24 || sx >= EMP_VITA_W + 24 || sy < EMP_VIEW_Y - 24 || sy >= EMP_HUD_Y + 24) continue;
        draw_unit_sprite(fb, u, sx, sy);
    }

    for (int i = 0; i < MAX_PROJ; i++) {
        const Projectile *p = &g->proj[i];
        if (!p->active) continue;
        int sx, sy;
        game_tile_to_screen(g, p->xFp, p->yFp, &sx, &sy);
        if (p->isStone) fill_rect(fb, sx - 1, sy - 6, 3, 3, C32(190, 195, 205));
        else fill_rect(fb, sx - 1, sy - 6, 2, 2, C32(255, 240, 130));
    }

    if (!g->paused && g->buildPlaceType >= 0 && g->buildPlaceType < BLD_TYPE_COUNT) {
        BuildingType bt = (BuildingType)g->buildPlaceType;
        int32_t txFp, tyFp;
        game_screen_to_tile(g, g->cursorX, g->cursorY, &txFp, &tyFp);
        int ptx = txFp >> FP_SHIFT, pty = tyFp >> FP_SHIFT;
        int sz = BLD_STATS[bt].size;
        uint8_t valid = game_can_place_building(g, bt, ptx, pty);
        u32 fillC = valid ? C32(40, 210, 85) : C32(215, 45, 45);
        u32 brdC  = valid ? C32(135, 255, 160) : C32(255, 120, 120);

        for (int dy = 0; dy < sz; dy++) {
            for (int dx = 0; dx < sz; dx++) {
                int sx, sy;
                game_tile_to_screen(g, (ptx + dx) * FP_ONE, (pty + dy) * FP_ONE, &sx, &sy);
                draw_iso_diamond_outline(fb, sx, sy, fillC, brdC);
            }
        }
        int csx, csy;
        game_tile_to_screen(g, ptx * FP_ONE + ((sz * FP_ONE) >> 1), pty * FP_ONE + ((sz * FP_ONE) >> 1), &csx, &csy);
        int gw = sz * 12, gh = 14;
        draw_rect(fb, csx - (gw >> 1), csy - gh, gw, gh, brdC);

        char prevLbl[32];
        snprintf(prevLbl, sizeof(prevLbl), "%s M:%d", BLD_STATS[bt].name, BLD_STATS[bt].costWood);
        int lw = (int)strlen(prevLbl) * 6 + 6;
        int lx = csx - (lw >> 1), ly = csy - gh - 14;
        if (lx < 2) lx = 2;
        if (lx + lw > EMP_VITA_W - 2) lx = EMP_VITA_W - 2 - lw;
        if (ly < EMP_VIEW_Y + 2) ly = csy + 6;
        fill_rect(fb, lx, ly, lw, 11, C32(12, 18, 28));
        draw_rect(fb, lx, ly, lw, 11, brdC);
        draw_text(fb, lx + 3, ly + 2, prevLbl, brdC);
    }

    if (g->pingTimer > 0) {
        int px, py;
        game_tile_to_screen(g, g->pingXFp, g->pingYFp, &px, &py);
        int rad = 2 + ((28 - g->pingTimer) >> 2);
        draw_rect(fb, px - rad, py - (rad >> 1), rad << 1, rad, C32(80, 255, 130));
    }

    int cx = g->cursorX, cy = g->cursorY;
    u32 curCol = g->buildPlaceType >= 0 ? C32(80, 255, 110) : C32(255, 240, 120);
    fill_rect(fb, cx - 5, cy, 4, 1, curCol);
    fill_rect(fb, cx + 2, cy, 4, 1, curCol);
    fill_rect(fb, cx, cy - 5, 1, 4, curCol);
    fill_rect(fb, cx, cy + 2, 1, 4, curCol);

    if (g->hoverMsg[0] && g->buildPlaceType < 0 && !g->paused) {
        int lw = (int)strlen(g->hoverMsg) * 6 + 6;
        int lx = cx - (lw >> 1), ly = cy - 16;
        if (lx < 2) lx = 2;
        if (lx + lw > EMP_VITA_W - 2) lx = EMP_VITA_W - 2 - lw;
        if (ly < EMP_VIEW_Y + 2) ly = cy + 8;
        fill_rect(fb, lx, ly, lw, 11, C32(14, 20, 30));
        draw_rect(fb, lx, ly, lw, 11, C32(110, 150, 200));
        draw_text(fb, lx + 3, ly + 2, g->hoverMsg, C32(245, 245, 255));
    }

    if (g->dragging) {
        int x0 = g->dragStartX < g->dragCurX ? g->dragStartX : g->dragCurX;
        int x1 = g->dragStartX > g->dragCurX ? g->dragStartX : g->dragCurX;
        int y0 = g->dragStartY < g->dragCurY ? g->dragStartY : g->dragCurY;
        int y1 = g->dragStartY > g->dragCurY ? g->dragStartY : g->dragCurY;
        draw_rect(fb, x0, y0, x1 - x0 + 1, y1 - y0 + 1, C32(80, 255, 120));
    }

    if (g->statusTimer > 0 && g->statusMsg[0]) {
        int sw = (int)strlen(g->statusMsg) * 6 + 8;
        fill_rect(fb, 4, EMP_VIEW_Y + 4, sw, 13, C32(15, 22, 34));
        draw_rect(fb, 4, EMP_VIEW_Y + 4, sw, 13, C32(210, 175, 75));
        draw_text(fb, 8, EMP_VIEW_Y + 7, g->statusMsg, C32(255, 240, 160));
    }

    // 3. Bottom AoE2 HUD Bar (y = 204..271)
    set_clip_y(EMP_HUD_Y, EMP_VITA_H);
    fill_rect(fb, 0, EMP_HUD_Y, EMP_VITA_W, EMP_HUD_H, C32(14, 20, 30));
    fill_rect(fb, 0, EMP_HUD_Y, EMP_VITA_W, 1, C32(215, 172, 74));

    // Minimap (64x64 inside 66x66 frame at x=2..67, y=205..270)
    draw_rect(fb, 2, EMP_HUD_Y + 1, 66, 66, C32(215, 172, 74));
    if (g->frameCount < gMiniCacheFrame || (g->frameCount - gMiniCacheFrame) >= 12) {
        refresh_minimap_cache(g);
    }
    for (int py = 0; py < MAP_SIZE; py++) {
        memcpy(&fb[(EMP_HUD_Y + 2 + py) * EMP_VITA_W + 3], &gMiniCache[py * MAP_SIZE], MAP_SIZE * sizeof(u32));
    }
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (!g->buildings[i].active) continue;
        if (g->buildings[i].owner != g->localFaction && g->fog[g->buildings[i].ty][g->buildings[i].tx] == 0) continue;
        int px = 3 + g->buildings[i].tx;
        int py = EMP_HUD_Y + 2 + g->buildings[i].ty;
        fill_rect(fb, px, py, 2, 2, faction_color(g->buildings[i].owner));
    }
    for (int i = 0; i < MAX_UNITS; i++) {
        if (!g->units[i].active) continue;
        int ux = g->units[i].xFp >> FP_SHIFT, uy = g->units[i].yFp >> FP_SHIFT;
        if (g->units[i].owner != g->localFaction && g->fog[uy][ux] != 2) continue;
        put_px(fb, 3 + ux, EMP_HUD_Y + 2 + uy, faction_color(g->units[i].owner));
    }
    {
        int32_t camTxFp, camTyFp;
        game_screen_to_tile(g, EMP_VIEW_W >> 1, EMP_VIEW_Y + (EMP_VIEW_H >> 1), &camTxFp, &camTyFp);
        int vx = 3 + (camTxFp >> FP_SHIFT) - 7;
        int vy = EMP_HUD_Y + 2 + (camTyFp >> FP_SHIFT) - 5;
        if (vx < 3) vx = 3;
        if (vx > 3 + MAP_SIZE - 14) vx = 3 + MAP_SIZE - 14;
        if (vy < EMP_HUD_Y + 2) vy = EMP_HUD_Y + 2;
        if (vy > EMP_HUD_Y + 2 + MAP_SIZE - 10) vy = EMP_HUD_Y + 2 + MAP_SIZE - 10;
        draw_rect(fb, vx, vy, 14, 10, C32(255, 255, 255));
    }

    // Center Info Panel (x = 70..235, y = 206..270)
    fill_rect(fb, 70, EMP_HUD_Y + 2, 165, 64, C32(20, 28, 42));
    draw_rect(fb, 70, EMP_HUD_Y + 2, 165, 64, C32(64, 86, 120));

    if (g->selectedBuilding >= 0 && g->buildings[g->selectedBuilding].active) {
        const Building *sb = &g->buildings[g->selectedBuilding];
        draw_text(fb, 75, EMP_HUD_Y + 6, BLD_STATS[sb->type].name, C32(255, 230, 120));
        snprintf(buf, sizeof(buf), "HP: %d/%d", sb->hp, sb->maxHp);
        draw_text(fb, 75, EMP_HUD_Y + 18, buf, C32(150, 230, 160));
        if (sb->queueType >= 0) {
            snprintf(buf, sizeof(buf), "COLA: %ds", sb->queueTimer / 6);
            draw_text(fb, 75, EMP_HUD_Y + 30, buf, C32(140, 240, 180));
            fill_rect(fb, 75, EMP_HUD_Y + 42, 152, 8, C32(14, 20, 30));
            draw_rect(fb, 75, EMP_HUD_Y + 42, 152, 8, C32(100, 160, 210));
            int pct = 150 - (sb->queueTimer > 200 ? 142 : (sb->queueTimer * 150) / 260);
            if (pct < 8) pct = 8;
            if (pct > 150) pct = 150;
            fill_rect(fb, 76, EMP_HUD_Y + 43, pct, 6, C32(70, 210, 130));
        } else {
            draw_text(fb, 75, EMP_HUD_Y + 34, "LISTO PARA PRODUCIR", C32(165, 185, 215));
        }
        draw_text(fb, 75, EMP_HUD_Y + 55,
                  g->lan.state == LAN_PLAYING ? "LAN CONECTADO" : "VITA UX0/EMPDS",
                  C32(130, 185, 225));
    } else {
        int selCnt = 0, firstU = -1;
        for (int i = 0; i < MAX_UNITS; i++) {
            if (g->units[i].active && g->units[i].selected) {
                selCnt++;
                if (firstU < 0) firstU = i;
            }
        }
        snprintf(buf, sizeof(buf), "SEL:%d %s", selCnt,
                 firstU >= 0 ? UNIT_STATS[g->units[firstU].type].name : "");
        draw_text_max(fb, 75, EMP_HUD_Y + 6, buf, 25, C32(210, 230, 250));
        if (firstU >= 0) {
            snprintf(buf, sizeof(buf), "HP %d/%d", g->units[firstU].hp, g->units[firstU].maxHp);
            draw_text(fb, 75, EMP_HUD_Y + 17, buf, C32(125, 240, 145));
        } else {
            snprintf(buf, sizeof(buf), "MUS: %s", music_status_label());
            draw_text_max(fb, 75, EMP_HUD_Y + 17, buf, 25, C32(160, 225, 175));
        }
        draw_btn(fb, 75, EMP_HUD_Y + 28, 154, 18,
                 g->touchActionMode ? "MODO (^): ATACAR" : "MODO (^): INTELIG.",
                 g->touchActionMode ? C32(120, 38, 38) : C32(38, 72, 118),
                 C32(205, 215, 235));
        draw_text(fb, 75, EMP_HUD_Y + 52, "X:SEL(2X) O:CANC []:CU", C32(175, 190, 210));
    }

    // Right Action Panel (x = 238..477, y = 205..270)
    fill_rect(fb, 238, EMP_HUD_Y + 2, 240, 64, C32(18, 26, 40));
    draw_btn(fb, 238, EMP_HUD_Y + 2, 58, 17, "ALD?", C32(45, 58, 76), C32(130, 165, 210));
    draw_btn(fb, 298, EMP_HUD_Y + 2, 58, 17, "CU",   C32(45, 58, 76), C32(130, 165, 210));
    draw_btn(fb, 358, EMP_HUD_Y + 2, 58, 17, "OBRA", C32(68, 56, 36), C32(215, 175, 90));
    draw_btn(fb, 418, EMP_HUD_Y + 2, 58, 17,
             g->touchActionMode ? "ATAC" : "INTL",
             g->touchActionMode ? C32(115, 42, 42) : C32(36, 72, 120),
             C32(185, 210, 240));

    if (g->buildMenuOpen) {
        for (int slot = 0; slot < 7; slot++) {
            int b = g->buildPage * 7 + slot;
            if (b >= BLD_TYPE_COUNT) break;
            int bx = 238 + (slot & 3) * 60;
            int by = EMP_HUD_Y + 22 + (slot >> 2) * 23;
            draw_btn(fb, bx, by, 58, 21, BLD_STATS[b].name, C32(44, 66, 98), C32(120, 165, 222));
        }
        draw_btn(fb, 238 + 3 * 60, EMP_HUD_Y + 22 + 23, 58, 21,
                 g->buildPage == 2 ? "< VOLV" : "MAS >", C32(58, 78, 114), C32(150, 195, 245));
    } else if (g->selectedBuilding >= 0 && g->buildings[g->selectedBuilding].active) {
        const Building *sb = &g->buildings[g->selectedBuilding];
        int by0 = EMP_HUD_Y + 22;
        if (sb->type == BLD_TC) {
            draw_btn(fb, 238, by0, 118, 21, "ALDEANO (50C)", C32(36, 86, 56), C32(95, 215, 135));
            draw_btn(fb, 358, by0, 118, 21, "AVANZAR EDAD", C32(84, 62, 36), C32(225, 175, 85));
        } else if (sb->type == BLD_BARRACKS) {
            draw_btn(fb, 238, by0, 118, 21, "MILICIA", C32(88, 44, 44), C32(215, 105, 105));
            draw_btn(fb, 358, by0, 118, 21, "LANCERO", C32(88, 56, 44), C32(215, 135, 105));
        } else if (sb->type == BLD_RANGE) {
            draw_btn(fb, 238, by0, 118, 21, "ARQUERO", C32(42, 78, 42), C32(105, 205, 105));
            draw_btn(fb, 358, by0, 118, 21, "GUERRILLERO", C32(42, 78, 62), C32(105, 205, 165));
        } else if (sb->type == BLD_STABLE) {
            draw_btn(fb, 238, by0, 118, 21, "EXPLORADOR", C32(46, 78, 62), C32(125, 220, 155));
            draw_btn(fb, 358, by0, 118, 21, "CABALLERO", C32(42, 58, 96), C32(115, 160, 235));
        } else if (sb->type == BLD_SIEGE) {
            draw_btn(fb, 238, by0, 118, 21, "ARIETE", C32(84, 62, 38), C32(210, 155, 88));
            draw_btn(fb, 358, by0, 118, 21, "MANGONEL", C32(94, 66, 38), C32(230, 165, 88));
        } else if (sb->type == BLD_DOCK) {
            draw_btn(fb, 238, by0, 118, 21, "PESQUERO", C32(34, 74, 108), C32(95, 185, 240));
            draw_btn(fb, 358, by0, 118, 21, "GALERA", C32(34, 62, 118), C32(95, 155, 248));
        } else if (sb->type == BLD_CASTLE) {
            draw_btn(fb, 238, by0, 118, 21, CIV_DEFS[f->civ].uniqueName, C32(96, 54, 104), C32(225, 140, 242));
        } else if (sb->type == BLD_BLACKSMITH) {
            draw_btn(fb, 238, by0, 118, 21, "+1 ATAQUE", C32(88, 48, 44), C32(225, 120, 100));
            draw_btn(fb, 358, by0, 118, 21, "+1 ARMADURA", C32(48, 62, 88), C32(135, 175, 230));
        }
        draw_text(fb, 242, EMP_HUD_Y + 49, "TOCA BOTON PARA PRODUCIR", C32(165, 185, 210));
    } else {
        draw_text(fb, 242, EMP_HUD_Y + 26, "STICK IZQ: CAMARA  DER: CURSOR", C32(135, 220, 255));
        draw_text(fb, 242, EMP_HUD_Y + 39, "TOCA MAPA: TELETRANSPORTAR CAM.", C32(180, 200, 225));
        draw_text(fb, 242, EMP_HUD_Y + 52, "START: PAUSA / GUARDAR UX0", C32(230, 195, 95));
    }

    if (g->paused) draw_pause_overlay(g, fb);
    if (g->gameOver) {
        set_clip_y(0, EMP_VITA_H);
        if (!g->spectateWorld) {
            int ox = 120, oy = 76;
            fill_rect(fb, ox, oy, 240, 112, C32(14, 20, 34));
            draw_rect(fb, ox, oy, 240, 112, g->playerWon ? C32(255, 210, 60) : C32(245, 58, 58));
            draw_text(fb, ox + 52, oy + 16, g->playerWon ? "!VICTORIA!" : "PERDISTE - CU DESTR.",
                      g->playerWon ? C32(255, 232, 95) : C32(255, 118, 118));
            draw_text(fb, ox + 40, oy + 36, "ELIGE UNA OPCION PARA SEGUIR", C32(190, 210, 235));
            draw_btn(fb, 134, 136, 100, 34, "VER MUNDO",
                     g->gameOverSel == 0 ? C32(42, 112, 72) : C32(28, 44, 68),
                     g->gameOverSel == 0 ? C32(125, 255, 165) : C32(95, 130, 180));
            draw_btn(fb, 246, 136, 100, 34, "VOLVER AL MENU",
                     g->gameOverSel == 1 ? C32(118, 44, 48) : C32(28, 44, 68),
                     g->gameOverSel == 1 ? C32(255, 155, 155) : C32(95, 130, 180));
        } else {
            draw_btn(fb, 0, 240, EMP_VITA_W, 32, "   MODO OBSERVAR - O / START / TOCAR: VOLVER AL MENU",
                     C32(28, 44, 72), C32(245, 200, 75));
        }
    }
    set_clip_y(0, EMP_VITA_H);
}
