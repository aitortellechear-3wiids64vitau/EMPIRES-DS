#include "game.h"
#include "font.h"
#include "png_loader.h"
#include "music.h"
#include <stdio.h>
#include <string.h>

#define C15(r, g, b) ((u16)(RGB15((r) >> 3, (g) >> 3, (b) >> 3) | BIT(15)))

static inline void put_px(u16 *fb, int x, int y, u16 col) {
    if ((unsigned)x < DS_W && (unsigned)y < DS_H) {
        fb[y * DS_W + x] = col;
    }
}

static void fill_screen_fast(u16 *fb, u16 col) {
    for (int i = 0; i < DS_W * DS_H; i++) {
        fb[i] = col;
    }
}

static void fill_rect(u16 *fb, int x, int y, int w, int h, u16 col) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w > DS_W) ? DS_W : (x + w);
    int y1 = (y + h > DS_H) ? DS_H : (y + h);
    if (x0 >= x1 || y0 >= y1) return;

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

static void draw_text_max(u16 *fb, int x, int y, const char *s, int maxChars, u16 col) {
    int cx = x;
    for (int i = 0; s[i] && i < maxChars; i++) {
        draw_char(fb, cx, y, s[i], col);
        cx += 6;
    }
}

static int render_zoom_num(const GameState *g) {
    if (g->zoomLevel == 0) return 7;
    if (g->zoomLevel == 2) return 15;
    return 10;
}

// Precomputed spans for ISO_TW=24 (halfW=12), ISO_TH=12 (halfH=6)
static const uint8_t ISO_SPANS[13] = {0, 2, 4, 6, 8, 10, 12, 10, 8, 6, 4, 2, 0};

static void draw_iso_diamond_fast(u16 *fb, int cx, int topY, u16 col, u16 border) {
    int dy0 = (topY < 0) ? -topY : 0;
    int dy1 = (topY + 12 >= DS_H) ? (DS_H - 1 - topY) : 12;
    if (dy0 > dy1) return;

    for (int dy = dy0; dy <= dy1; dy++) {
        int span = ISO_SPANS[dy];
        int rx0 = cx - span;
        int rx1 = cx + span;
        if (rx1 < 0 || rx0 >= DS_W) continue;

        u16 *row = &fb[(topY + dy) * DS_W];
        int x0 = rx0 < 0 ? 0 : rx0;
        int x1 = rx1 >= DS_W ? DS_W - 1 : rx1;
        for (int px = x0; px <= x1; px++) {
            row[px] = (px == rx0 || px == rx1) ? border : col;
        }
    }
}

static void draw_iso_diamond_zoom(u16 *fb, int cx, int topY, int halfTw, int halfTh, u16 col, u16 border) {
    int th = halfTh * 2;
    if (th <= 0 || halfTh <= 0) return;
    int dy0 = (topY < 0) ? -topY : 0;
    int dy1 = (topY + th >= DS_H) ? (DS_H - 1 - topY) : th;
    if (dy0 > dy1) return;

    for (int dy = dy0; dy <= dy1; dy++) {
        int d = (dy <= halfTh) ? dy : (th - dy);
        int span = (halfTw * d) / halfTh;
        int rx0 = cx - span;
        int rx1 = cx + span;
        if (rx1 < 0 || rx0 >= DS_W) continue;
        u16 *row = &fb[(topY + dy) * DS_W];
        int x0 = rx0 < 0 ? 0 : rx0;
        int x1 = rx1 >= DS_W ? DS_W - 1 : rx1;
        for (int px = x0; px <= x1; px++) {
            row[px] = (px == rx0 || px == rx1) ? border : col;
        }
    }
}

static void draw_iso_diamond_outline_zoom(u16 *fb, int cx, int topY, int halfTw, int halfTh, u16 col, u16 border) {
    int th = halfTh * 2;
    if (th <= 0 || halfTh <= 0) return;
    for (int dy = 0; dy <= th; dy++) {
        int py = topY + dy;
        if ((unsigned)py >= DS_H) continue;
        int d = (dy <= halfTh) ? dy : (th - dy);
        int span = (halfTw * d) / halfTh;
        int x0 = cx - span;
        int x1 = cx + span;
        put_px(fb, x0, py, border);
        put_px(fb, x1, py, border);
        for (int px = x0 + 1; px < x1; px++) {
            if (((px + py) & 1) == 0) put_px(fb, px, py, col);
        }
    }
}

static void blit_iso_tile(u16 *fb, int cx, int topY, const IsoTileData *iso) {
    int halfTw = iso->halfTw;
    int halfTh = iso->halfTh;
    int th = halfTh * 2;
    int w = iso->width;
    if (th <= 0 || halfTh <= 0) return;
    int dy0 = (topY < 0) ? -topY : 0;
    int dy1 = (topY + th >= DS_H) ? (DS_H - 1 - topY) : th;
    if (dy0 > dy1) return;

    for (int dy = dy0; dy <= dy1; dy++) {
        int d = (dy <= halfTh) ? dy : (th - dy);
        int span = (halfTw * d) / halfTh;
        int rx0 = cx - span;
        int rx1 = cx + span;
        if (rx1 < 0 || rx0 >= DS_W) continue;
        const u16 *srcRow = &iso->pixels[dy * w + halfTw];
        u16 *dstRow = &fb[(topY + dy) * DS_W + cx];
        int dx0 = (rx0 < 0) ? -cx : -span;
        int dx1 = (rx1 >= DS_W) ? (DS_W - 1 - cx) : span;
        for (int dx = dx0; dx <= dx1; dx++) {
            u16 c = srcRow[dx];
            if (c) dstRow[dx] = c;
        }
    }
}

static TexSlot terrain_slot_for_tile(uint8_t t, uint8_t biome) {
    if (t == TILE_WATER) return TEX_TERRAIN_WATER;
    if (t == TILE_SAND)  return TEX_TERRAIN_SAND;
    if (t == TILE_SNOW)  return TEX_TERRAIN_SNOW;
    if (t == TILE_DIRT)  return TEX_TERRAIN_DIRT;
    if (biome == BIOME_DESERT) return TEX_TERRAIN_SAND;
    if (biome == BIOME_SNOW)   return TEX_TERRAIN_SNOW;
    return TEX_TERRAIN_GRASS;
}

static u16 faction_color(uint8_t owner) {
    if (owner == FACTION_PLAYER) return C15(40, 152, 255);
    if (owner == FACTION_AI1) return C15(248, 52, 56);
    return C15(255, 200, 28);
}

static void blit_sd_texture_zoom(u16 *fb, const SDTexture *tex, int sx, int bottomY,
                                 u16 teamCol, uint8_t flipX, uint8_t fogState, int zNum) {
    int w = tex->width;
    int h = tex->height;
    if (zNum == 10) {
        int x0 = sx - (w >> 1);
        int y0 = bottomY - h + (int)tex->bottomTrim + 4;

        int ty0 = y0 < 0 ? -y0 : 0;
        int ty1 = (y0 + h > DS_H) ? (DS_H - y0) : h;
        int tx0 = x0 < 0 ? -x0 : 0;
        int tx1 = (x0 + w > DS_W) ? (DS_W - x0) : w;

        for (int ty = ty0; ty < ty1; ty++) {
            const u16 *srcRow = &tex->pixels[ty * w];
            u16 *dstRow = &fb[(y0 + ty) * DS_W + x0];
            if (flipX) {
                for (int tx = tx0; tx < tx1; tx++) {
                    u16 c = srcRow[w - 1 - tx];
                    if (c) dstRow[tx] = (fogState == 1) ? (u16)(((c >> 1) & 0x3DEF) | BIT(15)) : c;
                }
            } else {
                for (int tx = tx0; tx < tx1; tx++) {
                    u16 c = srcRow[tx];
                    if (c) dstRow[tx] = (fogState == 1) ? (u16)(((c >> 1) & 0x3DEF) | BIT(15)) : c;
                }
            }
        }
    } else {
        int dw = (w * zNum + 5) / 10;
        int dh = (h * zNum + 5) / 10;
        if (dw < 2) dw = 2;
        if (dh < 2) dh = 2;
        int trimDst = ((int)tex->bottomTrim * zNum) / 10;
        int x0 = sx - (dw >> 1);
        int y0 = bottomY - dh + trimDst + ((4 * zNum + 5) / 10);

        int dy0 = y0 < 0 ? -y0 : 0;
        int dy1 = (y0 + dh > DS_H) ? (DS_H - y0) : dh;
        int dx0 = x0 < 0 ? -x0 : 0;
        int dx1 = (x0 + dw > DS_W) ? (DS_W - x0) : dw;

        for (int dy = dy0; dy < dy1; dy++) {
            int sy = (dy * h) / dh;
            const u16 *srcRow = &tex->pixels[sy * w];
            u16 *dstRow = &fb[(y0 + dy) * DS_W + x0];
            for (int dx = dx0; dx < dx1; dx++) {
                int sIdx = (dx * w) / dw;
                if (flipX) sIdx = w - 1 - sIdx;
                u16 c = srcRow[sIdx];
                if (c) dstRow[dx] = (fogState == 1) ? (u16)(((c >> 1) & 0x3DEF) | BIT(15)) : c;
            }
        }
    }
    if (teamCol) {
        fill_rect(fb, sx - 3, bottomY - 1, 7, 3, teamCol);
        draw_rect(fb, sx - 3, bottomY - 1, 7, 3, C15(16, 20, 28));
    }
}

static void blit_tex_box(u16 *fb, const SDTexture *tex, int x, int y, int sz) {
    if (!tex || !tex->loaded || !tex->pixels || tex->width == 0 || tex->height == 0 || sz <= 0) return;
    int w = (int)tex->width;
    int h = (int)tex->height;
    for (int dy = 0; dy < sz; dy++) {
        int sy = (dy * h) / sz;
        const u16 *srcRow = &tex->pixels[sy * w];
        for (int dx = 0; dx < sz; dx++) {
            int sx = (dx * w) / sz;
            u16 c = srcRow[sx];
            if (c) put_px(fb, x + dx, y + dy, c);
        }
    }
}

static void draw_ui_icon(u16 *fb, int x, int y, int sz, IconSlot slot) {
    const SDTexture *ic = icons_get(slot);
    if (ic) {
        blit_tex_box(fb, ic, x, y, sz);
        return;
    }
    switch (slot) {
        case ICON_WOOD:
            fill_rect(fb, x, y + 1, sz, sz - 2, C15(156, 94, 44));
            fill_rect(fb, x + sz - 2, y + 1, 2, sz - 2, C15(218, 162, 92));
            break;
        case ICON_FOOD:
            fill_rect(fb, x + 1, y + 1, sz - 2, sz - 1, C15(235, 56, 62));
            put_px(fb, x + (sz >> 1), y, C15(82, 224, 82));
            break;
        case ICON_GOLD:
            fill_rect(fb, x + 1, y + 1, sz - 2, sz - 2, C15(255, 208, 42));
            put_px(fb, x + 2, y + 2, C15(255, 250, 185));
            break;
        case ICON_STONE:
            fill_rect(fb, x, y + 1, sz - 1, sz - 2, C15(168, 178, 192));
            fill_rect(fb, x + 1, y + 1, 2, 2, C15(230, 238, 246));
            break;
        case ICON_POP:
            fill_rect(fb, x + 1, y, sz - 2, 3, C15(240, 210, 170));
            fill_rect(fb, x, y + 3, sz, sz - 3, C15(95, 225, 130));
            break;
        case ICON_AGE:
            fill_rect(fb, x + 1, y + 2, sz - 2, sz - 2, C15(230, 186, 62));
            fill_rect(fb, x + 1, y + 1, 2, 2, C15(255, 232, 120));
            fill_rect(fb, x + sz - 3, y + 1, 2, 2, C15(255, 232, 120));
            break;
        case ICON_ATK:
            for (int k = 0; k < sz - 1; k++) put_px(fb, x + k, y + sz - 1 - k, C15(225, 236, 248));
            fill_rect(fb, x, y + sz - 3, 3, 2, C15(212, 154, 58));
            break;
        case ICON_ARM:
            fill_rect(fb, x + 1, y, sz - 2, sz - 1, C15(130, 175, 228));
            draw_rect(fb, x + 1, y, sz - 2, sz - 1, C15(225, 236, 248));
            break;
        case ICON_BELL:
            fill_rect(fb, x + 1, y + 1, sz - 2, sz - 2, C15(248, 206, 68));
            put_px(fb, x + (sz >> 1), y + sz - 1, C15(255, 240, 150));
            break;
        case ICON_EMERGENCY:
            fill_rect(fb, x + 1, y + 1, sz - 2, sz - 2, C15(235, 52, 52));
            fill_rect(fb, x + (sz >> 1), y + 2, 1, sz - 4, C15(255, 240, 140));
            break;
        case ICON_IDLE_VIL:
            fill_rect(fb, x + 2, y + 1, 3, 3, C15(238, 205, 172));
            fill_rect(fb, x + 1, y + 4, 5, 3, C15(64, 158, 245));
            break;
        case ICON_TC:
            fill_rect(fb, x + 1, y + 2, sz - 2, sz - 2, C15(218, 202, 168));
            fill_rect(fb, x, y + 1, sz, 2, C15(52, 148, 240));
            break;
        case ICON_BUILD:
            fill_rect(fb, x + 1, y + 1, sz - 2, 3, C15(215, 175, 86));
            fill_rect(fb, x + (sz >> 1), y + 3, 2, sz - 3, C15(168, 110, 56));
            break;
        case ICON_ECO:
            fill_rect(fb, x + 1, y + 2, sz - 2, sz - 2, C15(62, 198, 108));
            fill_rect(fb, x + 2, y + 1, 3, 2, C15(245, 212, 72));
            break;
        case ICON_ATK_MODE:
            fill_rect(fb, x + 1, y + 1, sz - 2, sz - 2, C15(225, 62, 62));
            put_px(fb, x + (sz >> 1), y + (sz >> 1), C15(255, 235, 120));
            break;
        case ICON_SMART_MODE:
            fill_rect(fb, x + 1, y + 1, sz - 2, sz - 2, C15(68, 165, 240));
            put_px(fb, x + (sz >> 1), y + (sz >> 1), C15(240, 250, 255));
            break;
        case ICON_SCREEN:
            draw_rect(fb, x, y, sz, sz - 1, C15(130, 205, 255));
            fill_rect(fb, x + 1, y + 2, sz - 2, 1, C15(240, 200, 88));
            break;
        case ICON_ZOOM:
            draw_rect(fb, x, y, sz - 1, sz - 1, C15(145, 238, 185));
            put_px(fb, x + sz - 1, y + sz - 1, C15(245, 210, 90));
            break;
        default:
            fill_rect(fb, x + 1, y + 1, sz - 2, sz - 2, C15(180, 200, 225));
            break;
    }
}

static void draw_slot_mini_icon(u16 *fb, int x, int y, int sz, TexSlot texSlot, IconSlot fallback) {
    const SDTexture *t = textures_get(texSlot);
    if (t) blit_tex_box(fb, t, x, y, sz);
    else draw_ui_icon(fb, x, y, sz, fallback);
}

static void draw_tree(u16 *fb, int sx, int sy, uint8_t fogState, uint8_t biome, int zNum) {
    uint8_t isSnow = (biome == BIOME_SNOW);
    uint8_t isDesert = (biome == BIOME_DESERT);
    int sc = zNum;
    fill_rect(fb, sx - (3 * sc) / 10, sy + 1, (7 * sc) / 10 + 1, 2,
              isSnow ? C15(140, 162, 188) : (isDesert ? C15(150, 120, 62) : C15(24, 62, 22)));
    u16 trunk = fogState == 2 ? C15(126, 78, 38) : C15(64, 40, 20);
    if (isDesert) {
        u16 palm1 = fogState == 2 ? C15(44, 178, 56) : C15(22, 92, 28);
        u16 palm2 = fogState == 2 ? C15(92, 212, 72) : C15(46, 108, 36);
        int th = (12 * sc) / 10; if (th < 6) th = 6;
        fill_rect(fb, sx - 1, sy - th + 1, 3, th, trunk);
        fill_rect(fb, sx - (7 * sc) / 10, sy - (14 * sc) / 10, (15 * sc) / 10, (4 * sc) / 10 + 1, palm1);
        fill_rect(fb, sx - (4 * sc) / 10, sy - (17 * sc) / 10, (9 * sc) / 10, (4 * sc) / 10 + 1, palm2);
        return;
    }
    u16 leaf1 = isSnow ? (fogState == 2 ? C15(28, 114, 96) : C15(16, 58, 48))
                       : (fogState == 2 ? C15(32, 148, 44) : C15(16, 74, 24));
    u16 leaf2 = isSnow ? (fogState == 2 ? C15(48, 152, 128) : C15(24, 78, 66))
                       : (fogState == 2 ? C15(56, 192, 66) : C15(28, 98, 34));
    u16 leaf3 = isSnow ? (fogState == 2 ? C15(234, 246, 255) : C15(118, 130, 144))
                       : (fogState == 2 ? C15(92, 224, 88) : C15(44, 114, 44));
    fill_rect(fb, sx - 1, sy - (6 * sc) / 10, 3, (7 * sc) / 10, trunk);
    fill_rect(fb, sx - (6 * sc) / 10, sy - (12 * sc) / 10, (13 * sc) / 10, (6 * sc) / 10 + 1, leaf1);
    fill_rect(fb, sx - (4 * sc) / 10, sy - (16 * sc) / 10, (9 * sc) / 10, (5 * sc) / 10 + 1, leaf2);
    fill_rect(fb, sx - (2 * sc) / 10, sy - (19 * sc) / 10, (5 * sc) / 10, (3 * sc) / 10 + 1, leaf3);
    if (isSnow && fogState == 2) {
        put_px(fb, sx - (4 * sc) / 10, sy - (12 * sc) / 10, C15(240, 248, 255));
        put_px(fb, sx + (3 * sc) / 10, sy - (12 * sc) / 10, C15(240, 248, 255));
    }
}

static void draw_animal_sprite(u16 *fb, const Animal *a, int sx, int sy, uint8_t fogState, int zNum) {
    TexSlot slot = TEX_ANIMAL_SHEEP;
    if (a->type == ANIMAL_COW) slot = TEX_ANIMAL_COW;
    else if (a->type == ANIMAL_DEER) slot = TEX_ANIMAL_DEER;
    const SDTexture *sdTex = textures_get(slot);
    int step = ((a->animTick >> 4) & 1);
    int dir = a->facingLeft ? -1 : 1;

    fill_rect(fb, sx - 4, sy, 8, 2, C15(22, 30, 22));
    if (sdTex) {
        blit_sd_texture_zoom(fb, sdTex, sx, sy + step, 0, a->facingLeft, fogState, zNum);
        return;
    }

    int bw = (a->type == ANIMAL_COW ? 11 : 8) * zNum / 10;
    int bh = (a->type == ANIMAL_COW ? 6 : 5) * zNum / 10;
    if (bw < 5) bw = 5;
    if (bh < 3) bh = 3;

    if (a->type == ANIMAL_SHEEP) {
        u16 wool = fogState == 2 ? C15(246, 244, 232) : C15(126, 126, 118);
        u16 head = fogState == 2 ? C15(52, 48, 54) : C15(28, 26, 30);
        fill_rect(fb, sx - (bw >> 1), sy - bh - 2 + step, bw, bh, wool);
        fill_rect(fb, sx + dir * ((bw >> 1) - 1) - 1, sy - bh - 1 + step, 3, 3, head);
        fill_rect(fb, sx - 3, sy - 2, 1, 2, head);
        fill_rect(fb, sx + 2, sy - 2, 1, 2, head);
    } else if (a->type == ANIMAL_COW) {
        u16 body = fogState == 2 ? C15(240, 236, 226) : C15(122, 120, 114);
        u16 spot = fogState == 2 ? C15(64, 48, 38) : C15(34, 26, 20);
        fill_rect(fb, sx - (bw >> 1), sy - bh - 3 + step, bw, bh, body);
        fill_rect(fb, sx - 2, sy - bh - 2 + step, 4, 3, spot);
        fill_rect(fb, sx + dir * ((bw >> 1)), sy - bh - 3 + step, 3, 4, spot);
        fill_rect(fb, sx - 4, sy - 3, 2, 3, spot);
        fill_rect(fb, sx + 2, sy - 3, 2, 3, spot);
    } else {
        u16 fur = fogState == 2 ? C15(184, 122, 64) : C15(94, 62, 32);
        u16 horn = fogState == 2 ? C15(228, 204, 152) : C15(116, 102, 76);
        fill_rect(fb, sx - (bw >> 1), sy - bh - 4 + step, bw, bh - 1, fur);
        fill_rect(fb, sx + dir * ((bw >> 1) - 1), sy - bh - 7 + step, 2, 5, fur);
        put_px(fb, sx + dir * (bw >> 1), sy - bh - 9 + step, horn);
        put_px(fb, sx + dir * ((bw >> 1) + 1), sy - bh - 8 + step, horn);
        fill_rect(fb, sx - 3, sy - 4, 1, 4, fur);
        fill_rect(fb, sx + 2, sy - 4, 1, 4, fur);
    }
}

static void draw_building_sprite(u16 *fb, const Building *b, int sx, int sy, int32_t frame, int zNum) {
    u16 team = faction_color(b->owner);
    TexSlot slot = b->built ? (TexSlot)(TEX_BLD_TC + b->type) : TEX_BLD_CONSTRUCTION;
    const SDTexture *sdTex = textures_get(slot);

    int w = (BLD_STATS[b->type].size * 12 * zNum) / 10;
    int baseH = (b->type == BLD_CASTLE || b->type == BLD_TC) ? 18 :
                (b->type == BLD_TOWER ? 22 : (b->type == BLD_WALL ? 9 : (b->type == BLD_FARM ? 10 : 14)));
    int h = (baseH * zNum) / 10;
    if (b->type == BLD_HOUSE) { w = (13 * zNum) / 10; h = (10 * zNum) / 10; }
    if (w < 6) w = 6;
    if (h < 5) h = 5;

    fill_rect(fb, sx - (w >> 1) + 2, sy, w, 3, C15(18, 26, 18));

    if (sdTex) {
        blit_sd_texture_zoom(fb, sdTex, sx, sy, team, 0, 2, zNum);
        w = (sdTex->width * zNum) / 10;
        h = (sdTex->height * zNum) / 10;
    } else if (!b->built) {
        fill_rect(fb, sx - (w >> 1), sy - h, w, h, C15(156, 118, 66));
        fill_rect(fb, sx - (w >> 1) + 2, sy - h + 2, w - 4, h - 4, C15(118, 86, 46));
        fill_rect(fb, sx - (w >> 1), sy - (h >> 1), w, 2, C15(225, 182, 92));
        fill_rect(fb, sx - 1, sy - h - 3, 2, h + 3, C15(225, 182, 92));
        draw_rect(fb, sx - (w >> 1), sy - h, w, h, C15(72, 52, 28));
        fill_rect(fb, sx + 1, sy - h - 5, 4, 3, team);
    } else if (b->type == BLD_FARM) {
        fill_rect(fb, sx - (w >> 1), sy - h, w, h, C15(132, 92, 46));
        draw_rect(fb, sx - (w >> 1), sy - h, w, h, C15(178, 128, 64));
        for (int r = 0; r < 3; r++) {
            int ry = sy - h + 2 + (r * (h - 2)) / 3;
            fill_rect(fb, sx - (w >> 1) + 2, ry, w - 4, 2, (r & 1) ? C15(242, 208, 62) : C15(108, 198, 68));
        }
        fill_rect(fb, sx - (w >> 1) + 1, sy - h - 3, 4, 3, team);
    } else {
        u16 wall = C15(218, 204, 172);
        u16 wallShade = C15(166, 152, 126);
        u16 roof = team;
        if (b->type == BLD_DOCK || b->type == BLD_LUMBER_CAMP) wall = C15(162, 112, 60);
        if (b->type == BLD_MINING_CAMP) wall = C15(146, 152, 162);

        fill_rect(fb, sx - (w >> 1), sy - h, w, h, wall);
        fill_rect(fb, sx, sy - h, w >> 1, h, wallShade);
        fill_rect(fb, sx - (w >> 1) - 1, sy - h - 4, w + 2, 5, roof);
        if (b->type == BLD_MILL) {
            fill_rect(fb, sx - 6, sy - h - 6, 12, 2, C15(245, 232, 195));
            fill_rect(fb, sx - 1, sy - h - 10, 2, 10, C15(245, 232, 195));
        } else if (b->type == BLD_LUMBER_CAMP) {
            fill_rect(fb, sx - 6, sy - 4, 5, 4, C15(126, 76, 36));
            fill_rect(fb, sx + 2, sy - 3, 5, 3, C15(146, 92, 46));
        } else if (b->type == BLD_MINING_CAMP) {
            fill_rect(fb, sx - 4, sy - 6, 8, 6, C15(44, 46, 52));
            fill_rect(fb, sx - 2, sy - 4, 4, 3, C15(250, 204, 48));
        } else if (b->type == BLD_CASTLE || b->type == BLD_TOWER || b->type == BLD_TC) {
            for (int m = -(w >> 1); m < (w >> 1); m += 4) {
                fill_rect(fb, sx + m, sy - h - 6, 2, 2, wall);
            }
            fill_rect(fb, sx - 2, sy - 7, 4, 7, C15(74, 48, 28));
        }
        draw_rect(fb, sx - (w >> 1), sy - h, w, h, C15(38, 34, 28));
        fill_rect(fb, sx, sy - h - 11, 1, 6, C15(235, 235, 235));
        fill_rect(fb, sx + 1, sy - h - 11, 4, 3, team);
    }

    if (b->type == BLD_TC && b->garrisonCount > 0) {
        char gbuf[12];
        snprintf(gbuf, sizeof(gbuf), "G:%d", b->garrisonCount);
        fill_rect(fb, sx - 12, sy - h - 17, 26, 9, C15(14, 24, 38));
        draw_rect(fb, sx - 12, sy - h - 17, 26, 9, C15(255, 220, 86));
        draw_text(fb, sx - 10, sy - h - 16, gbuf, C15(255, 240, 145));
    }

    if (b->hp < (b->maxHp >> 1)) {
        int flick = (frame >> 2) & 3;
        fill_rect(fb, sx - 4 + flick, sy - h + 2, 3, 4, C15(255, 128, 20));
        fill_rect(fb, sx - 3 + flick, sy - h + 1, 2, 2, C15(255, 236, 68));
    }

    if (b->selected) {
        draw_rect(fb, sx - (w >> 1) - 2, sy - h - 5, w + 4, h + 7, C15(64, 255, 96));
    }
    if (b->hp < b->maxHp) {
        int bw = w > 24 ? 24 : w;
        int filled = (b->hp * bw) / b->maxHp;
        fill_rect(fb, sx - (bw >> 1), sy - h - 8, bw, 2, C15(140, 20, 20));
        fill_rect(fb, sx - (bw >> 1), sy - h - 8, filled, 2, C15(56, 245, 76));
    }
}

static void draw_unit_sprite(u16 *fb, const Unit *u, int sx, int sy, int zNum) {
    u16 team = faction_color(u->owner);
    TexSlot slot = (TexSlot)(TEX_UNIT_VILLAGER + u->type);
    if (u->type == UNIT_SCOUT && textures_get(TEX_UNIT_KNIGHT)) {
        slot = TEX_UNIT_KNIGHT;
    }
    const SDTexture *sdTex = textures_get(slot);
    int step = ((u->animTick >> 3) & 1) && u->state != USTATE_IDLE ? 1 : 0;
    int dir = u->facingLeft ? -1 : 1;

    fill_rect(fb, sx - 4, sy, 9, 2, C15(22, 30, 22));
    if (u->selected) {
        draw_rect(fb, sx - 6, sy - 2, 13, 5, C15(64, 255, 96));
    }

    if (sdTex) {
        blit_sd_texture_zoom(fb, sdTex, sx, sy + step, team, u->facingLeft, 2, zNum);
    } else if (u->type == UNIT_FISHING || u->type == UNIT_GALLEY) {
        fill_rect(fb, sx - 7, sy - 4 + step, 14, 4, C15(136, 86, 46));
        put_px(fb, sx + dir * 7, sy - 5 + step, C15(168, 108, 60));
        fill_rect(fb, sx - 1, sy - 13 + step, 1, 9, C15(95, 60, 32));
        int sailX = (dir > 0) ? sx : (sx - 6);
        fill_rect(fb, sailX, sy - 12 + step, 6, 6, u->type == UNIT_GALLEY ? team : C15(236, 236, 224));
    } else if (u->type == UNIT_RAM || u->type == UNIT_MANGONEL) {
        fill_rect(fb, sx - 6, sy - 6 + step, 12, 5, C15(140, 92, 48));
        fill_rect(fb, sx - 5, sy - 2, 3, 3, C15(65, 42, 24));
        fill_rect(fb, sx + 2, sy - 2, 3, 3, C15(65, 42, 24));
        if (u->type == UNIT_MANGONEL) {
            fill_rect(fb, sx - 1, sy - 11 + step, 2, 6, C15(110, 74, 38));
            fill_rect(fb, sx + (dir > 0 ? -1 : -3), sy - 12 + step, 4, 2, C15(180, 185, 195));
        } else {
            fill_rect(fb, sx - 7, sy - 7 + step, 14, 3, team);
            fill_rect(fb, sx + dir * 6, sy - 5 + step, 3, 2, C15(185, 195, 205));
        }
    } else if (u->type == UNIT_SCOUT) {
        fill_rect(fb, sx - 5, sy - 5 + step, 10, 4, C15(168, 112, 62));
        fill_rect(fb, sx - 4, sy - 1 + step, 2, 2, C15(120, 78, 40));
        fill_rect(fb, sx + 2, sy - 1 + step, 2, 2, C15(120, 78, 40));
        int hx = (dir > 0) ? (sx + 3) : (sx - 6);
        fill_rect(fb, hx, sy - 9 + step, 3, 4, C15(152, 98, 52));
        put_px(fb, (dir > 0) ? (sx + 6) : (sx - 7), sy - 8 + step, C15(132, 82, 42));
        fill_rect(fb, sx - 2, sy - 10 + step, 4, 5, team);
        fill_rect(fb, sx - 1, sy - 13 + step, 3, 3, C15(235, 205, 170));
        fill_rect(fb, sx - dir * 3, sy - 15 + step, 1, 7, C15(200, 200, 200));
        fill_rect(fb, sx - dir * 3 + (dir > 0 ? -3 : 1), sy - 15 + step, 3, 2, C15(250, 215, 70));
    } else if (u->type == UNIT_KNIGHT || u->type == UNIT_UNIQUE) {
        fill_rect(fb, sx - 5, sy - 6 + step, 10, 5, C15(145, 96, 56));
        int hx = (dir > 0) ? (sx + 4) : (sx - 6);
        fill_rect(fb, hx, sy - 9 + step, 2, 4, C15(125, 82, 46));
        fill_rect(fb, sx - 2, sy - 11 + step, 5, 6, team);
        fill_rect(fb, sx - 1, sy - 14 + step, 3, 3, C15(235, 205, 170));
        fill_rect(fb, sx + dir * 4, sy - 13 + step, 1, 7, C15(215, 225, 240));
    } else {
        fill_rect(fb, sx - 2, sy - 7 + step, 5, 6, team);
        fill_rect(fb, sx - 1, sy - 10 + step, 3, 3, C15(235, 205, 170));
        put_px(fb, sx + dir, sy - 9 + step, C15(40, 30, 25));
        if (u->type == UNIT_ARCHER || u->type == UNIT_SKIRMISHER) {
            put_px(fb, sx + dir * 3, sy - 7 + step, C15(180, 130, 60));
            put_px(fb, sx + dir * 3, sy - 5 + step, C15(180, 130, 60));
        } else if (u->type == UNIT_MILITIA || u->type == UNIT_SPEARMAN) {
            fill_rect(fb, sx + dir * 3, sy - 11 + step, 1, 7, C15(210, 220, 235));
        }
    }

    if (u->hp < u->maxHp) {
        int filled = (u->hp * 8) / u->maxHp;
        fill_rect(fb, sx - 4, sy - 17, 8, 2, C15(140, 20, 20));
        fill_rect(fb, sx - 4, sy - 17, filled, 2, C15(60, 235, 70));
    }
}

static void draw_res_amount_badge(u16 *fb, int sx, int sy, int amt, u16 col) {
    if (amt <= 0) return;
    char nbuf[12];
    snprintf(nbuf, sizeof(nbuf), "%d", amt);
    int lw = (int)strlen(nbuf) * 6 + 4;
    int lx = sx - (lw >> 1);
    int ly = sy - 15;
    if (lx < 1) lx = 1;
    if (lx + lw >= DS_W) lx = DS_W - lw - 1;
    if (ly < 1) ly = sy + 2;
    if (ly + 10 >= DS_H) ly = DS_H - 11;
    fill_rect(fb, lx, ly, lw, 9, C15(12, 18, 28));
    draw_rect(fb, lx, ly, lw, 9, col);
    draw_text(fb, lx + 2, ly + 1, nbuf, col);
}

static void draw_btn(u16 *fb, int x, int y, int w, int h, const char *label, u16 bg, u16 brd) {
    fill_rect(fb, x, y, w, h, bg);
    draw_rect(fb, x, y, w, h, brd);
    if (w > 4 && h > 4) {
        fill_rect(fb, x + 1, y + 1, w - 2, 1, C15(215, 228, 245));
        fill_rect(fb, x + 1, y + 1, 1, h - 2, C15(215, 228, 245));
        fill_rect(fb, x + 1, y + h - 2, w - 2, 1, C15(12, 16, 26));
        fill_rect(fb, x + w - 2, y + 1, 1, h - 2, C15(12, 16, 26));
    }
    int maxChars = (w - 4) / 6;
    if (maxChars > 0) draw_text_max(fb, x + 4, y + ((h - 7) >> 1), label, maxChars, C15(245, 248, 255));
}

static void draw_icon_btn_2line(u16 *fb, int x, int y, int w, int h,
                                TexSlot tSlot, IconSlot iSlot,
                                const char *l1, const char *l2,
                                u16 bg, u16 brd, u16 c1, u16 c2) {
    fill_rect(fb, x, y, w, h, bg);
    draw_rect(fb, x, y, w, h, brd);
    if (w > 4 && h > 4) {
        fill_rect(fb, x + 1, y + 1, w - 2, 1, C15(200, 215, 238));
        fill_rect(fb, x + 1, y + h - 2, w - 2, 1, C15(12, 16, 26));
    }
    draw_slot_mini_icon(fb, x + 3, y + 3, 10, tSlot, iSlot);
    int maxC1 = (w - 16) / 6;
    if (maxC1 > 0 && l1 && l1[0]) draw_text_max(fb, x + 15, y + 3, l1, maxC1, c1);
    int maxC2 = (w - 6) / 6;
    if (maxC2 > 0 && l2 && l2[0]) draw_text_max(fb, x + 3, y + h - 10, l2, maxC2, c2);
}

static void draw_controls_overlay(u16 *fb) {
    int ox = 20, oy = 12, ow = 216, oh = 168;
    fill_rect(fb, ox, oy, ow, oh, C15(12, 18, 30));
    draw_rect(fb, ox, oy, ow, oh, C15(235, 190, 72));
    draw_rect(fb, ox + 2, oy + 2, ow - 4, oh - 4, C15(75, 110, 165));
    draw_text(fb, ox + 46, oy + 7, "CONTROLES NINTENDO DS", C15(255, 224, 98));
    draw_text(fb, ox + 10, oy + 24, "PAD: MOVER CURSOR / CAMARA", C15(195, 228, 255));
    draw_text(fb, ox + 10, oy + 38, "SELECT + PAD: MOVER CAMARA", C15(195, 228, 255));
    draw_text(fb, ox + 10, oy + 52, "SELECT: ABRIR MENU DE OBRAS", C15(195, 228, 255));
    draw_text(fb, ox + 10, oy + 66, "A: SELEC. (2X=GRUPO) / ORD.", C15(195, 228, 255));
    draw_text(fb, ox + 10, oy + 80, "B: CANCELAR / DESELECC.", C15(195, 228, 255));
    draw_text(fb, ox + 10, oy + 94, "Y: ZOOM + MENU ECON/MILITAR", C15(135, 248, 165));
    draw_text(fb, ox + 10, oy + 108, "X: CAMBIAR PANTALLA ARRIBA/AB.", C15(195, 228, 255));
    draw_text(fb, ox + 10, oy + 122, "START: PAUSA   TACTIL: HUD", C15(195, 228, 255));
    draw_text(fb, ox + 10, oy + 136, "MINIMAPA: TELETRANSP. CAMARA", C15(195, 228, 255));
    draw_text(fb, ox + 34, oy + 153, "A / B O TOCAR PARA VOLVER", C15(255, 205, 105));
}

static void draw_y_menu_overlay(const GameState *g, u16 *fb) {
    static const char *ECO_NAMES[ECO_COUNT] = {
        "MANUAL", "EQUILIBR.", "MAD/ORO 50", "COM/MAD",
        "COM/ORO", "PIE/ORO", "NAVAL", "SOLO COM.",
        "SOLO MAD.", "CONSTR."
    };
    int ox = 16, oy = 22, ow = 224, oh = 160;
    fill_rect(fb, ox, oy, ow, oh, C15(14, 22, 36));
    draw_rect(fb, ox, oy, ow, oh, C15(110, 225, 145));
    draw_rect(fb, ox + 2, oy + 2, ow - 4, oh - 4, C15(58, 92, 138));
    draw_ui_icon(fb, ox + 14, oy + 6, 9, ICON_ECO);
    draw_text(fb, ox + 28, oy + 7, "OPCIONES RAPIDAS (Y)", C15(145, 250, 165));

    char rows[7][36];
    snprintf(rows[0], sizeof(rows[0]), "AUTO-EXPLORAR: %s", g->autoExplore ? "SI" : "NO");
    snprintf(rows[1], sizeof(rows[1]), "ECON: < %s >", ECO_NAMES[g->ecoPreset % ECO_COUNT]);
    snprintf(rows[2], sizeof(rows[2]), "AUTO-GRANJAS: %s", g->autoFarms ? "SI (25M)" : "NO");
    snprintf(rows[3], sizeof(rows[3]), "POSTURA: %s", g->milStance == STANCE_CHILL ? "CHIL" : "AGRESIVO");
    snprintf(rows[4], sizeof(rows[4]), "IR AL CENTRO URBANO");
    snprintf(rows[5], sizeof(rows[5]), "SELEC. ALDEANO INACTIVO");
    snprintf(rows[6], sizeof(rows[6]), "ZOOM: < %s >",
             g->zoomLevel == 0 ? "70%" : (g->zoomLevel == 2 ? "150%" : "100%"));

    static const IconSlot rowIcons[7] = {
        ICON_ZOOM, ICON_ECO, ICON_FOOD, ICON_ATK_MODE, ICON_TC, ICON_IDLE_VIL, ICON_ZOOM
    };
    for (int r = 0; r < 7; r++) {
        int ry = 44 + r * 16;
        uint8_t sel = (g->yMenuSel == r);
        fill_rect(fb, 24, ry, 208, 14, sel ? C15(42, 82, 118) : C15(22, 34, 52));
        draw_rect(fb, 24, ry, 208, 14, sel ? C15(135, 250, 165) : C15(66, 94, 132));
        draw_ui_icon(fb, 27, ry + 3, 8, rowIcons[r]);
        draw_text_max(fb, 38, ry + 3, rows[r], 31, sel ? C15(255, 245, 170) : C15(205, 224, 242));
    }
    draw_text(fb, ox + 28, oy + 148, "PAD: CAMBIAR  B/Y: CERRAR", C15(165, 195, 225));
}

static void draw_pause_overlay(const GameState *g, u16 *fb) {
    if (g->controlsOpen) {
        draw_controls_overlay(fb);
        return;
    }
    fill_rect(fb, 36, 12, 184, 174, C15(14, 20, 32));
    draw_rect(fb, 36, 12, 184, 174, C15(230, 185, 70));
    draw_rect(fb, 38, 14, 180, 170, C15(85, 115, 160));
    draw_text(fb, 94, 17, "MENU PAUSA", C15(255, 220, 95));

    char musMuteLbl[32];
    char musTrackLbl[32];
    snprintf(musMuteLbl, sizeof(musMuteLbl), "MUSICA: %s", music_is_muted() ? "SILENCIO" : "ACTIVA");
    snprintf(musTrackLbl, sizeof(musTrackLbl), "PISTA: %s", music_status_label());
    const char *items[8] = {
        "REANUDAR PARTIDA",
        "GUARDAR EN SD",
        "CARGAR DE SD",
        musMuteLbl,
        musTrackLbl,
        g->gameOnBottom ? "PANTALLA: ABAJO (X)" : "PANTALLA: ARRIBA (X)",
        "CONTROLES",
        "SALIR AL MENU"
    };

    for (int i = 0; i < 8; i++) {
        int y = 26 + i * 18;
        uint8_t sel = (g->pauseSel == i);
        u16 bg = sel ? C15(42, 74, 118) : C15(22, 32, 48);
        u16 brd = sel ? C15(245, 205, 85) : C15(65, 88, 122);
        fill_rect(fb, 46, y, 164, 15, bg);
        draw_rect(fb, 46, y, 164, 15, brd);
        draw_text(fb, 52, y + 4, items[i], sel ? C15(255, 245, 175) : C15(205, 220, 238));
    }

    if (g->statusTimer > 0 && g->statusMsg[0]) {
        fill_rect(fb, 46, 171, 164, 11, C15(20, 48, 34));
        draw_text(fb, 50, 173, g->statusMsg, C15(135, 250, 155));
    }
}

void render_game_screen(const GameState *g, u16 *fb) {
    fill_screen_fast(fb, C15(10, 16, 24));

    int zNum = render_zoom_num(g);
    int halfTw = (12 * zNum + 5) / 10;
    int halfTh = (6 * zNum + 5) / 10;
    int camX = g->camX;
    int camY = g->camY;
    int wyMin = camY - (((DS_H >> 1) + 32) * 10) / zNum;
    int wyMax = camY + (((DS_H >> 1) + 32) * 10) / zNum;
    int wxMin = camX - (((DS_W >> 1) + 38) * 10) / zNum;
    int wxMax = camX + (((DS_W >> 1) + 38) * 10) / zNum;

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

        int baseSy = ((((sum * 6) - camY) * zNum) / 10) + (DS_H >> 1);
        if (baseSy < -28 || baseSy >= DS_H + 28) continue;

        for (int tx = txMin; tx <= txMax; tx++) {
            int ty = sum - tx;
            uint8_t fog = g->fog[ty][tx];
            if (fog == 0) continue;

            int sx = (((((tx - ty) * 12) - camX) * zNum) / 10) + (DS_W >> 1);
            if (sx < -28 || sx >= DS_W + 28) continue;

            uint8_t t = g->tiles[ty][tx];
            TexSlot tSlot = terrain_slot_for_tile(t, g->activeBiome);
            const IsoTileData *iso = textures_get_iso_tile(tSlot, halfTw, halfTh, fog);
            if (iso) {
                blit_iso_tile(fb, sx, baseSy, iso);
            } else {
                int checker = (tx + ty) & 1;
                u16 col = checker ? C15(74, 178, 56) : C15(64, 164, 48);
                u16 brd = C15(48, 136, 38);
                if (t == TILE_DIRT) {
                    col = C15(162, 128, 76); brd = C15(134, 104, 58);
                } else if (t == TILE_SAND) {
                    col = checker ? C15(234, 198, 108) : C15(222, 184, 96);
                    brd = C15(192, 156, 76);
                } else if (t == TILE_SNOW) {
                    col = checker ? C15(236, 246, 255) : C15(218, 234, 248);
                    brd = C15(176, 200, 226);
                } else if (t == TILE_ROCK) {
                    col = C15(120, 114, 108);
                    brd = C15(80, 76, 72);
                } else if (t == TILE_WATER) {
                    if (g->activeBiome == BIOME_SNOW) {
                        col = (waterTick + tx + ty) & 1 ? C15(52, 156, 236) : C15(68, 176, 250);
                        brd = C15(36, 122, 198);
                    } else {
                        col = (waterTick + tx + ty) & 1 ? C15(34, 132, 226) : C15(46, 152, 242);
                        brd = C15(24, 104, 188);
                    }
                }
                if (fog == 1) {
                    col = ((col >> 1) & 0x3DEF) | BIT(15);
                    brd = ((brd >> 1) & 0x3DEF) | BIT(15);
                }
                if (zNum == 10) draw_iso_diamond_fast(fb, sx, baseSy, col, brd);
                else draw_iso_diamond_zoom(fb, sx, baseSy, halfTw, halfTh, col, brd);
            }

            int groundY = baseSy + halfTh;
            if (t == TILE_FOREST) {
                const SDTexture *et = textures_get(TEX_ENV_TREE);
                if (et) blit_sd_texture_zoom(fb, et, sx, groundY, 0, 0, fog, zNum);
                else draw_tree(fb, sx, groundY, fog, g->activeBiome, zNum);
            } else if (t == TILE_ROCK) {
                const SDTexture *et = textures_get(TEX_ENV_ROCK);
                if (et) blit_sd_texture_zoom(fb, et, sx, groundY, 0, 0, fog, zNum);
                else {
                    u16 rk = fog == 2 ? C15(146, 140, 134) : C15(72, 68, 64);
                    u16 rkHi = fog == 2 ? ((g->activeBiome == BIOME_SNOW) ? C15(242, 248, 255) : C15(196, 190, 184)) : C15(100, 96, 94);
                    fill_rect(fb, sx - 6, groundY - 8, 12, 8, rk);
                    fill_rect(fb, sx - 3, groundY - 11, 6, 4, rkHi);
                }
            } else if (t == TILE_BERRY) {
                const SDTexture *et = textures_get(TEX_ENV_BERRY);
                if (et) blit_sd_texture_zoom(fb, et, sx, groundY, 0, 0, fog, zNum);
                else {
                    fill_rect(fb, sx - 4, groundY - 4, 8, 5, fog == 2 ? C15(34, 166, 58) : C15(18, 84, 30));
                    put_px(fb, sx - 2, groundY - 3, C15(248, 36, 72));
                    put_px(fb, sx + 1, groundY - 2, C15(248, 36, 72));
                }
            } else if (t == TILE_GOLD) {
                const SDTexture *et = textures_get(TEX_ENV_GOLD);
                if (et) blit_sd_texture_zoom(fb, et, sx, groundY, 0, 0, fog, zNum);
                else {
                    fill_rect(fb, sx - 4, groundY - 4, 8, 5, fog == 2 ? C15(255, 206, 28) : C15(128, 102, 18));
                    fill_rect(fb, sx - 2, groundY - 5, 4, 2, C15(255, 248, 144));
                }
            } else if (t == TILE_STONE) {
                const SDTexture *et = textures_get(TEX_ENV_STONE);
                if (et) blit_sd_texture_zoom(fb, et, sx, groundY, 0, 0, fog, zNum);
                else {
                    fill_rect(fb, sx - 4, groundY - 4, 8, 5, fog == 2 ? C15(174, 182, 194) : C15(88, 92, 98));
                    fill_rect(fb, sx - 2, groundY - 5, 4, 2, C15(224, 232, 242));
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
        if (sx < -44 || sx >= DS_W + 44 || sy < -44 || sy >= DS_H + 44) continue;
        draw_building_sprite(fb, b, sx, sy, g->frameCount, zNum);
    }

    for (int i = 0; i < MAX_ANIMALS; i++) {
        const Animal *a = &g->animals[i];
        if (!a->active || a->foodLeft <= 0) continue;
        int ax = a->xFp >> FP_SHIFT, ay = a->yFp >> FP_SHIFT;
        if (ax < 0 || ax >= MAP_SIZE || ay < 0 || ay >= MAP_SIZE) continue;
        uint8_t fog = g->fog[ay][ax];
        if (fog == 0) continue;
        int sx, sy;
        game_tile_to_screen(g, a->xFp, a->yFp, &sx, &sy);
        if (sx < -24 || sx >= DS_W + 24 || sy < -24 || sy >= DS_H + 24) continue;
        draw_animal_sprite(fb, a, sx, sy, fog, zNum);
    }

    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *u = &g->units[i];
        if (!u->active) continue;
        if (u->state == USTATE_GARRISON && u->targetEntity >= 1000) continue;
        int ux = u->xFp >> FP_SHIFT, uy = u->yFp >> FP_SHIFT;
        if (u->owner != g->localFaction && g->fog[uy][ux] != 2) continue;
        int sx, sy;
        game_tile_to_screen(g, u->xFp, u->yFp, &sx, &sy);
        if (sx < -28 || sx >= DS_W + 28 || sy < -28 || sy >= DS_H + 28) continue;
        draw_unit_sprite(fb, u, sx, sy, zNum);
    }

    for (int i = 0; i < MAX_PROJ; i++) {
        const Projectile *p = &g->proj[i];
        if (!p->active) continue;
        int sx, sy;
        game_tile_to_screen(g, p->xFp, p->yFp, &sx, &sy);
        if (p->isStone) fill_rect(fb, sx - 1, sy - 6, 3, 3, C15(190, 195, 205));
        else fill_rect(fb, sx - 1, sy - 6, 2, 2, C15(255, 240, 130));
    }

    // Remaining resource counters over hovered or actively gathered tiles, farms, and animals
    if (!g->paused && !g->yMenuOpen) {
        int32_t hTxFp, hTyFp;
        game_screen_to_tile(g, g->cursorX, g->cursorY, &hTxFp, &hTyFp);
        int htx = hTxFp >> FP_SHIFT, hty = hTyFp >> FP_SHIFT;

        uint8_t farmShown[MAX_BUILDINGS];
        uint8_t animalShown[MAX_ANIMALS];
        int tileShownX[12], tileShownY[12];
        int tileShownCnt = 0;
        memset(farmShown, 0, sizeof(farmShown));
        memset(animalShown, 0, sizeof(animalShown));

        for (int i = 0; i < MAX_UNITS; i++) {
            const Unit *u = &g->units[i];
            if (!u->active || u->type != UNIT_VILLAGER || u->state != USTATE_GATHER) continue;
            if (u->targetEntity >= 3000) {
                int aIdx = u->targetEntity - 3000;
                if (aIdx >= 0 && aIdx < MAX_ANIMALS && g->animals[aIdx].active &&
                    g->animals[aIdx].foodLeft > 0 && !animalShown[aIdx]) {
                    int ax = g->animals[aIdx].xFp >> FP_SHIFT, ay = g->animals[aIdx].yFp >> FP_SHIFT;
                    if (g->fog[ay][ax] > 0) {
                        int sx, sy;
                        game_tile_to_screen(g, g->animals[aIdx].xFp, g->animals[aIdx].yFp, &sx, &sy);
                        draw_res_amount_badge(fb, sx, sy, g->animals[aIdx].foodLeft, C15(255, 190, 130));
                        animalShown[aIdx] = 1;
                    }
                }
            } else if (u->targetEntity >= 1000) {
                int bIdx = u->targetEntity - 1000;
                if (bIdx >= 0 && bIdx < MAX_BUILDINGS && g->buildings[bIdx].active &&
                    g->buildings[bIdx].type == BLD_FARM && g->buildings[bIdx].foodLeft > 0 && !farmShown[bIdx]) {
                    int sz = BLD_STATS[BLD_FARM].size;
                    int sx, sy;
                    game_tile_to_screen(g, g->buildings[bIdx].tx * FP_ONE + ((sz * FP_ONE) >> 1),
                                        g->buildings[bIdx].ty * FP_ONE + ((sz * FP_ONE) >> 1), &sx, &sy);
                    draw_res_amount_badge(fb, sx, sy, g->buildings[bIdx].foodLeft, C15(255, 224, 115));
                    farmShown[bIdx] = 1;
                }
            } else {
                int rtx = u->targetTx, rty = u->targetTy;
                if (rtx >= 0 && rtx < MAP_SIZE && rty >= 0 && rty < MAP_SIZE &&
                    g->fog[rty][rtx] > 0 && g->resLeft[rty][rtx] > 0) {
                    uint8_t dup = 0;
                    for (int k = 0; k < tileShownCnt; k++) {
                        if (tileShownX[k] == rtx && tileShownY[k] == rty) { dup = 1; break; }
                    }
                    if (!dup && tileShownCnt < 12) {
                        tileShownX[tileShownCnt] = rtx;
                        tileShownY[tileShownCnt++] = rty;
                        int sx, sy;
                        game_tile_to_screen(g, rtx * FP_ONE + (FP_ONE >> 1), rty * FP_ONE + (FP_ONE >> 1), &sx, &sy);
                        uint8_t rt = g->tiles[rty][rtx];
                        u16 rc = (rt == TILE_GOLD) ? C15(255, 228, 72) :
                                 (rt == TILE_STONE ? C15(215, 224, 238) :
                                 (rt == TILE_BERRY ? C15(255, 130, 145) : C15(135, 245, 130)));
                        draw_res_amount_badge(fb, sx, sy, (int)g->resLeft[rty][rtx], rc);
                    }
                }
            }
        }

        if (htx >= 0 && htx < MAP_SIZE && hty >= 0 && hty < MAP_SIZE && g->fog[hty][htx] > 0 && g->resLeft[hty][htx] > 0) {
            uint8_t dup = 0;
            for (int k = 0; k < tileShownCnt; k++) {
                if (tileShownX[k] == htx && tileShownY[k] == hty) { dup = 1; break; }
            }
            if (!dup) {
                int sx, sy;
                game_tile_to_screen(g, htx * FP_ONE + (FP_ONE >> 1), hty * FP_ONE + (FP_ONE >> 1), &sx, &sy);
                uint8_t rt = g->tiles[hty][htx];
                u16 rc = (rt == TILE_GOLD) ? C15(255, 228, 72) :
                         (rt == TILE_STONE ? C15(215, 224, 238) :
                         (rt == TILE_BERRY ? C15(255, 130, 145) : C15(135, 245, 130)));
                draw_res_amount_badge(fb, sx, sy, (int)g->resLeft[hty][htx], rc);
            }
        }
    }

    if (!g->paused && g->buildPlaceType >= 0 && g->buildPlaceType < BLD_TYPE_COUNT) {
        BuildingType bt = (BuildingType)g->buildPlaceType;
        int32_t txFp, tyFp;
        game_screen_to_tile(g, g->cursorX, g->cursorY, &txFp, &tyFp);
        int ptx = txFp >> FP_SHIFT;
        int pty = tyFp >> FP_SHIFT;
        int sz = BLD_STATS[bt].size;
        uint8_t valid = game_can_place_building(g, bt, ptx, pty);
        u16 fillC = valid ? C15(40, 210, 85) : C15(215, 45, 45);
        u16 brdC  = valid ? C15(135, 255, 160) : C15(255, 120, 120);

        for (int dy = 0; dy < sz; dy++) {
            for (int dx = 0; dx < sz; dx++) {
                int sx, sy;
                game_tile_to_screen(g, (ptx + dx) * FP_ONE, (pty + dy) * FP_ONE, &sx, &sy);
                draw_iso_diamond_outline_zoom(fb, sx, sy, halfTw, halfTh, fillC, brdC);
            }
        }
        int csx, csy;
        game_tile_to_screen(g, ptx * FP_ONE + ((sz * FP_ONE) >> 1), pty * FP_ONE + ((sz * FP_ONE) >> 1), &csx, &csy);
        int gw = (sz * 12 * zNum) / 10;
        int gh = (14 * zNum) / 10;
        draw_rect(fb, csx - (gw >> 1), csy - gh, gw, gh, brdC);

        char prevLbl[36];
        if (BLD_STATS[bt].costStone > 0) {
            snprintf(prevLbl, sizeof(prevLbl), "%s %dM %dP", BLD_STATS[bt].name, BLD_STATS[bt].costWood, BLD_STATS[bt].costStone);
        } else {
            snprintf(prevLbl, sizeof(prevLbl), "%s %dM", BLD_STATS[bt].name, BLD_STATS[bt].costWood);
        }
        int lw = (int)strlen(prevLbl) * 6 + 6;
        int lx = csx - (lw >> 1);
        int ly = csy - gh - 14;
        if (lx < 2) lx = 2;
        if (lx + lw > DS_W - 2) lx = DS_W - 2 - lw;
        if (ly < 2) ly = csy + 6;
        fill_rect(fb, lx, ly, lw, 11, C15(12, 18, 28));
        draw_rect(fb, lx, ly, lw, 11, brdC);
        draw_text(fb, lx + 3, ly + 2, prevLbl, brdC);
    }

    if (g->pingTimer > 0) {
        int px, py;
        game_tile_to_screen(g, g->pingXFp, g->pingYFp, &px, &py);
        int rad = 2 + ((28 - g->pingTimer) >> 2);
        draw_rect(fb, px - rad, py - (rad >> 1), rad << 1, rad, C15(80, 255, 130));
    }

    int cx = g->cursorX, cy = g->cursorY;
    u16 curCol = g->buildPlaceType >= 0 ? C15(80, 255, 110) : C15(255, 240, 120);
    fill_rect(fb, cx - 5, cy, 4, 1, curCol);
    fill_rect(fb, cx + 2, cy, 4, 1, curCol);
    fill_rect(fb, cx, cy - 5, 1, 4, curCol);
    fill_rect(fb, cx, cy + 2, 1, 4, curCol);

    if (g->hoverMsg[0] && !g->gameOnBottom && g->buildPlaceType < 0 && !g->paused && !g->yMenuOpen) {
        int lw = (int)strlen(g->hoverMsg) * 6 + 6;
        int lx = cx - (lw >> 1);
        int ly = cy - 18;
        if (lx < 2) lx = 2;
        if (lx + lw > DS_W - 2) lx = DS_W - 2 - lw;
        if (ly < 18) ly = cy + 8;
        fill_rect(fb, lx, ly, lw, 11, C15(14, 20, 30));
        draw_rect(fb, lx, ly, lw, 11, C15(110, 150, 200));
        draw_text(fb, lx + 3, ly + 2, g->hoverMsg, C15(245, 245, 255));
    }

    if (g->dragging) {
        int x0 = g->dragStartX < g->dragCurX ? g->dragStartX : g->dragCurX;
        int x1 = g->dragStartX > g->dragCurX ? g->dragStartX : g->dragCurX;
        int y0 = g->dragStartY < g->dragCurY ? g->dragStartY : g->dragCurY;
        int y1 = g->dragStartY > g->dragCurY ? g->dragStartY : g->dragCurY;
        draw_rect(fb, x0, y0, x1 - x0 + 1, y1 - y0 + 1, C15(80, 255, 120));
    }

    if (g->statusTimer > 0) {
        int sw = (int)strlen(g->statusMsg) * 6 + 8;
        fill_rect(fb, 4, 4, sw, 13, C15(15, 22, 34));
        draw_rect(fb, 4, 4, sw, 13, C15(210, 175, 75));
        draw_text(fb, 8, 7, g->statusMsg, C15(255, 240, 160));
    }

    if (g->yMenuOpen && g->gameOnBottom) {
        draw_y_menu_overlay(g, fb);
    }
    if (g->paused) {
        draw_pause_overlay(g, fb);
    }
    if (g->gameOver) {
        if (!g->spectateWorld) {
            fill_rect(fb, 34, 66, 188, 84, C15(14, 20, 34));
            draw_rect(fb, 34, 66, 188, 84, g->playerWon ? C15(255, 210, 60) : C15(245, 58, 58));
            draw_rect(fb, 36, 68, 184, 80, C15(85, 115, 165));
            draw_text(fb, 56, 78, g->playerWon ? "!VICTORIA!" : "PERDISTE - CU DESTR.",
                      g->playerWon ? C15(255, 232, 95) : C15(255, 118, 118));
            draw_text(fb, 58, 92, "FIN DE LA PARTIDA", C15(205, 222, 242));
            draw_btn(fb, 42, 110, 82, 32, "VER MUNDO",
                     g->gameOverSel == 0 ? C15(42, 112, 72) : C15(28, 44, 68),
                     g->gameOverSel == 0 ? C15(125, 255, 165) : C15(95, 130, 180));
            draw_btn(fb, 132, 110, 82, 32, "AL MENU",
                     g->gameOverSel == 1 ? C15(118, 44, 48) : C15(28, 44, 68),
                     g->gameOverSel == 1 ? C15(255, 155, 155) : C15(95, 130, 180));
        } else {
            fill_rect(fb, 4, 174, 248, 14, C15(14, 22, 36));
            draw_rect(fb, 4, 174, 248, 14, C15(245, 200, 75));
            draw_text(fb, 14, 178, "MODO OBSERVAR - B/START: MENU", C15(255, 236, 125));
        }
    }
}

// Cached 72x72 minimap terrain buffer
static u16 gMiniCache[72 * 72];
static int32_t gMiniCacheFrame = -999;

void render_invalidate_minimap(void) {
    gMiniCacheFrame = -999;
}

static void refresh_minimap_cache(const GameState *g) {
    u16 bg16 = C15(8, 12, 18);
    for (int i = 0; i < 72 * 72; i++) gMiniCache[i] = bg16;

    for (int y = 0; y < MAP_SIZE; y++) {
        int py = (y * 72) >> 6;
        u16 *row = &gMiniCache[py * 72];
        for (int x = 0; x < MAP_SIZE; x++) {
            if (g->fog[y][x] == 0) continue;
            uint8_t t = g->tiles[y][x];
            u16 mc = C15(62, 152, 48);
            if (t == TILE_WATER) mc = C15(34, 128, 224);
            else if (t == TILE_SAND) mc = C15(226, 188, 98);
            else if (t == TILE_SNOW) mc = C15(232, 244, 255);
            else if (t == TILE_ROCK) mc = C15(120, 114, 108);
            else if (t == TILE_FOREST) mc = (g->activeBiome == BIOME_SNOW) ? C15(34, 122, 98) : C15(24, 104, 32);
            else if (t == TILE_GOLD) mc = C15(255, 206, 28);
            else if (t == TILE_STONE) mc = C15(172, 180, 192);
            int px = (x * 72) >> 6;
            row[px] = mc;
        }
    }
    gMiniCacheFrame = g->frameCount;
}

static void format_unit_cost(const FactionState *f, UnitType uType, char *out, int outSz, uint8_t locked, uint8_t reqAge) {
    if (locked) {
        snprintf(out, (size_t)outSz, reqAge == AGE_FEUDAL ? "REQ:FEUDAL" : "REQ:CASTIL");
        return;
    }
    int cf = UNIT_STATS[uType].costFood;
    int cw = UNIT_STATS[uType].costWood;
    int cg = UNIT_STATS[uType].costGold;
    if (uType == UNIT_ARCHER || uType == UNIT_SKIRMISHER) {
        cw = (cw * (100 - CIV_DEFS[f->civ].archDiscountPct)) / 100;
        cg = (cg * (100 - CIV_DEFS[f->civ].archDiscountPct)) / 100;
    }
    cg = (cg * (100 - CIV_DEFS[f->civ].goldDiscountPct)) / 100;
    if (cf > 0 && cg > 0) snprintf(out, (size_t)outSz, "%dC %dO", cf, cg);
    else if (cw > 0 && cg > 0) snprintf(out, (size_t)outSz, "%dM %dO", cw, cg);
    else if (cw > 0 && cf > 0) snprintf(out, (size_t)outSz, "%dM %dC", cw, cf);
    else if (cf > 0) snprintf(out, (size_t)outSz, "%dC", cf);
    else snprintf(out, (size_t)outSz, "%dM", cw);
}

static void draw_unit_prod_btn(u16 *fb, const FactionState *f, int x, int y, int w, int h,
                               const char *label, UnitType ut, u16 bg, u16 brd) {
    uint8_t reqAge = game_unit_min_age(ut);
    uint8_t locked = ((uint8_t)f->age < reqAge);
    char cost[20];
    format_unit_cost(f, ut, cost, sizeof(cost), locked, reqAge);
    u16 useBg = locked ? C15(26, 30, 38) : bg;
    u16 useBrd = locked ? C15(135, 84, 72) : brd;
    u16 c1 = locked ? C15(165, 160, 155) : C15(245, 248, 255);
    u16 c2 = locked ? C15(248, 128, 112) : C15(255, 224, 128);
    draw_icon_btn_2line(fb, x, y, w, h, (TexSlot)(TEX_UNIT_VILLAGER + ut), ICON_ATK,
                        label, cost, useBg, useBrd, c1, c2);
}

void render_hud_screen(const GameState *g, u16 *fb) {
    fill_screen_fast(fb, C15(14, 20, 30));

    // Top resource bar with icons
    fill_rect(fb, 0, 0, DS_W, 17, C15(24, 34, 50));
    fill_rect(fb, 0, 16, DS_W, 1, C15(215, 172, 74));
    fill_rect(fb, 0, 17, DS_W, 1, C15(12, 16, 24));
    char buf[48];
    const FactionState *f = &g->factions[g->localFaction];

    draw_ui_icon(fb, 2, 4, 8, ICON_WOOD);
    snprintf(buf, sizeof(buf), "%d", f->wood);
    draw_text(fb, 11, 5, buf, C15(235, 195, 135));

    draw_ui_icon(fb, 47, 4, 8, ICON_FOOD);
    snprintf(buf, sizeof(buf), "%d", f->food);
    draw_text(fb, 56, 5, buf, C15(255, 160, 160));

    draw_ui_icon(fb, 93, 4, 8, ICON_GOLD);
    snprintf(buf, sizeof(buf), "%d", f->gold);
    draw_text(fb, 102, 5, buf, C15(255, 225, 95));

    draw_ui_icon(fb, 139, 4, 8, ICON_STONE);
    snprintf(buf, sizeof(buf), "%d", f->stone);
    draw_text(fb, 148, 5, buf, C15(195, 208, 224));

    draw_ui_icon(fb, 195, 4, 8, ICON_POP);
    snprintf(buf, sizeof(buf), "%d/%d", f->pop, f->popCap);
    draw_text(fb, 204, 5, buf, C15(140, 235, 160));

    // Minimap (72x72)
    draw_rect(fb, 2, 18, 76, 76, C15(72, 90, 120));
    draw_rect(fb, 3, 19, 74, 74, C15(215, 172, 74));
    if (g->frameCount < gMiniCacheFrame || (g->frameCount - gMiniCacheFrame) >= 12) {
        refresh_minimap_cache(g);
    }
    for (int py = 0; py < 72; py++) {
        memcpy(&fb[(20 + py) * DS_W + 4], &gMiniCache[py * 72], 72 * sizeof(u16));
    }

    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (!g->buildings[i].active) continue;
        if (g->buildings[i].owner != g->localFaction && g->fog[g->buildings[i].ty][g->buildings[i].tx] == 0) continue;
        int px = 4 + ((g->buildings[i].tx * 72) >> 6);
        int py = 20 + ((g->buildings[i].ty * 72) >> 6);
        fill_rect(fb, px, py, 2, 2, faction_color(g->buildings[i].owner));
    }
    for (int i = 0; i < MAX_UNITS; i++) {
        if (!g->units[i].active) continue;
        if (g->units[i].state == USTATE_GARRISON && g->units[i].targetEntity >= 1000) continue;
        int ux = g->units[i].xFp >> FP_SHIFT, uy = g->units[i].yFp >> FP_SHIFT;
        if (g->units[i].owner != g->localFaction && g->fog[uy][ux] != 2) continue;
        int px = 4 + ((ux * 72) >> 6);
        int py = 20 + ((uy * 72) >> 6);
        put_px(fb, px, py, faction_color(g->units[i].owner));
    }

    {
        int32_t camTxFp, camTyFp;
        game_screen_to_tile(g, DS_W / 2, DS_H / 2, &camTxFp, &camTyFp);
        int cx = 4 + (((camTxFp >> FP_SHIFT) * 72) >> 6) - 7;
        int cy = 20 + (((camTyFp >> FP_SHIFT) * 72) >> 6) - 5;
        if (cx < 4) cx = 4;
        if (cx > 4 + 72 - 14) cx = 4 + 72 - 14;
        if (cy < 20) cy = 20;
        if (cy > 20 + 72 - 10) cy = 20 + 72 - 10;
        draw_rect(fb, cx, cy, 14, 10, C15(255, 255, 255));
    }

    const char *ageNames[4] = {"ALTA EDAD", "FEUDAL", "CASTILLOS", "IMPERIAL"};
    fill_rect(fb, 2, 95, 76, 65, C15(20, 28, 42));
    draw_rect(fb, 2, 95, 76, 65, C15(56, 74, 102));
    draw_text_max(fb, 5, 98, CIV_DEFS[f->civ].name, 11, C15(110, 195, 255));
    draw_ui_icon(fb, 5, 108, 7, ICON_AGE);
    draw_text_max(fb, 14, 108, ageNames[f->age], 10, C15(245, 205, 90));
    snprintf(buf, sizeof(buf), "B:%d A+%d/%d", f->kills, f->atkUpgrade, f->armUpgrade);
    draw_text_max(fb, 5, 119, buf, 12, C15(210, 220, 230));
    draw_ui_icon(fb, 5, 129, 7, ICON_ZOOM);
    snprintf(buf, sizeof(buf), "%s T:%d",
             g->zoomLevel == 0 ? "70%" : (g->zoomLevel == 2 ? "150%" : "100%"),
             textures_loaded_count());
    draw_text_max(fb, 14, 130, buf, 10, C15(140, 220, 185));
    draw_text(fb, 5, 140,
              g->lan.state == LAN_PLAYING ? (g->lan.isNifi ? "NIFI OK" : "LAN OK") :
              (g->isDsiHardware ? "DSI 134M" : "DS MODO"),
              C15(150, 175, 215));
    draw_text(fb, 5, 150, "START:PAUS", C15(230, 195, 95));

    fill_rect(fb, 82, 19, 170, 141, C15(20, 28, 42));
    draw_rect(fb, 82, 19, 170, 141, C15(72, 94, 130));
    if (g->buildMenuOpen) {
        draw_ui_icon(fb, 86, 20, 8, ICON_BUILD);
        snprintf(buf, sizeof(buf), "OBRAS P.%d/3:", (g->buildPage % 3) + 1);
        draw_text(fb, 96, 21, buf, C15(250, 210, 90));
        for (int slot = 0; slot < 7; slot++) {
            int b = g->buildPage * 7 + slot;
            if (b >= BLD_TYPE_COUNT) break;
            int bx = 86 + (slot & 1) * 82;
            int by = 30 + (slot >> 1) * 30;
            uint8_t reqAge = game_building_min_age((BuildingType)b);
            uint8_t locked = ((uint8_t)f->age < reqAge);
            char cBuf[20];
            if (locked) {
                snprintf(cBuf, sizeof(cBuf), "%s %dM",
                         reqAge == AGE_FEUDAL ? "[F]" : "[C]", BLD_STATS[b].costWood);
            } else if (BLD_STATS[b].costStone > 0 && BLD_STATS[b].costWood > 0) {
                snprintf(cBuf, sizeof(cBuf), "%dM %dP", BLD_STATS[b].costWood, BLD_STATS[b].costStone);
            } else if (BLD_STATS[b].costStone > 0) {
                snprintf(cBuf, sizeof(cBuf), "%dP", BLD_STATS[b].costStone);
            } else {
                snprintf(cBuf, sizeof(cBuf), "%dM", BLD_STATS[b].costWood);
            }
            draw_icon_btn_2line(fb, bx, by, 78, 26, (TexSlot)(TEX_BLD_TC + b), ICON_BUILD,
                                BLD_STATS[b].name, cBuf,
                                locked ? C15(28, 32, 42) : C15(40, 60, 88),
                                locked ? C15(138, 86, 72) : C15(120, 160, 215),
                                locked ? C15(170, 165, 160) : C15(245, 248, 255),
                                locked ? C15(248, 128, 112) : C15(255, 220, 115));
        }
        draw_btn(fb, 86 + 82, 30 + 3 * 30, 78, 26,
                 g->buildPage == 2 ? "< VOLV" : "MAS >", C15(55, 76, 108), C15(145, 190, 245));
    } else if (g->selectedBuilding >= 0 && g->buildings[g->selectedBuilding].active) {
        const Building *sb = &g->buildings[g->selectedBuilding];
        draw_slot_mini_icon(fb, 86, 21, 9, (TexSlot)(TEX_BLD_TC + sb->type), ICON_TC);
        draw_text(fb, 98, 22, BLD_STATS[sb->type].name, C15(255, 230, 120));
        int infoY = 66;
        if (sb->type == BLD_TC) {
            draw_unit_prod_btn(fb, f, 86, 32, 78, 26, "ALDEANO", UNIT_VILLAGER, C15(36, 74, 52), C15(80, 190, 120));
            if (f->age >= AGE_IMPERIAL) {
                draw_icon_btn_2line(fb, 168, 32, 78, 26, TEX_BLD_TC, ICON_AGE,
                                    "EDAD MAX", "IMPERIAL", C15(44, 56, 44), C15(135, 225, 145),
                                    C15(220, 250, 220), C15(150, 235, 160));
            } else {
                int fN = 0, gN = 0, hB = 0, nB = 0;
                uint8_t okAge = game_can_advance_age(g, g->localFaction, &fN, &gN, &hB, &nB);
                char ageTop[16], ageCost[20];
                snprintf(ageTop, sizeof(ageTop), "EDAD %d/%d", hB, nB);
                if (gN > 0) snprintf(ageCost, sizeof(ageCost), "%dC %dO", fN, gN);
                else snprintf(ageCost, sizeof(ageCost), "%dC", fN);
                draw_icon_btn_2line(fb, 168, 32, 78, 26, TEX_BLD_CASTLE, ICON_AGE,
                                    ageTop, ageCost,
                                    okAge ? C15(74, 56, 36) : C15(38, 34, 34),
                                    okAge ? C15(210, 165, 80) : C15(155, 86, 72),
                                    C15(255, 236, 155),
                                    okAge ? C15(255, 220, 115) : C15(250, 130, 115));
            }
            draw_icon_btn_2line(fb, 86, 60, 78, 26, TEX_BLD_TOWER, ICON_BELL,
                                sb->garrisonCount > 0 ? "SALIR" : "CAMPANA",
                                sb->garrisonCount > 0 ? "ALDEANOS" : "REFUGIO",
                                sb->garrisonCount > 0 ? C15(38, 92, 118) : C15(112, 76, 32), C15(235, 195, 90),
                                C15(245, 248, 255), C15(225, 210, 145));
            draw_icon_btn_2line(fb, 168, 60, 78, 26, TEX_BLD_CASTLE, ICON_EMERGENCY,
                                "EMERG.", "MILICIA", C15(128, 38, 38), C15(248, 115, 115),
                                C15(255, 235, 235), C15(255, 175, 175));
            snprintf(buf, sizeof(buf), "HP:%d/%d G:%d/50", sb->hp, sb->maxHp, sb->garrisonCount);
            infoY = 92;
        } else {
            if (sb->type == BLD_BARRACKS) {
                draw_unit_prod_btn(fb, f, 86, 32, 78, 28, "MILICIA", UNIT_MILITIA, C15(74, 42, 42), C15(200, 95, 95));
                draw_unit_prod_btn(fb, f, 168, 32, 78, 28, "LANCERO", UNIT_SPEARMAN, C15(74, 52, 42), C15(200, 125, 95));
            } else if (sb->type == BLD_RANGE) {
                draw_unit_prod_btn(fb, f, 86, 32, 78, 28, "ARQUERO", UNIT_ARCHER, C15(42, 68, 42), C15(100, 190, 100));
                draw_unit_prod_btn(fb, f, 168, 32, 78, 28, "GUERRILL", UNIT_SKIRMISHER, C15(42, 68, 56), C15(100, 190, 150));
            } else if (sb->type == BLD_STABLE) {
                draw_unit_prod_btn(fb, f, 86, 32, 78, 28, "EXPLOR.", UNIT_SCOUT, C15(46, 70, 56), C15(120, 210, 145));
                draw_unit_prod_btn(fb, f, 168, 32, 78, 28, "CABALL.", UNIT_KNIGHT, C15(42, 54, 86), C15(105, 145, 225));
            } else if (sb->type == BLD_SIEGE) {
                draw_unit_prod_btn(fb, f, 86, 32, 78, 28, "ARIETE", UNIT_RAM, C15(74, 56, 38), C15(195, 145, 85));
                draw_unit_prod_btn(fb, f, 168, 32, 78, 28, "MANGONEL", UNIT_MANGONEL, C15(84, 60, 38), C15(215, 155, 85));
            } else if (sb->type == BLD_DOCK) {
                draw_unit_prod_btn(fb, f, 86, 32, 78, 28, "PESQUERO", UNIT_FISHING, C15(34, 68, 96), C15(90, 175, 230));
                draw_unit_prod_btn(fb, f, 168, 32, 78, 28, "GALERA", UNIT_GALLEY, C15(34, 56, 106), C15(90, 145, 240));
            } else if (sb->type == BLD_CASTLE) {
                draw_unit_prod_btn(fb, f, 86, 32, 78, 28, CIV_DEFS[f->civ].uniqueName, UNIT_UNIQUE, C15(86, 52, 92), C15(215, 130, 230));
            } else if (sb->type == BLD_BLACKSMITH) {
                uint8_t atkMax = (f->atkUpgrade >= 3);
                uint8_t armMax = (f->armUpgrade >= 3);
                uint8_t atkLock = (!atkMax && f->atkUpgrade >= (int)f->age);
                uint8_t armLock = (!armMax && f->armUpgrade >= (int)f->age);
                draw_icon_btn_2line(fb, 86, 32, 78, 28, TEX_BLD_BLACKSMITH, ICON_ATK,
                                    atkMax ? "ATQ MAX" : "+1 ATAQ",
                                    atkMax ? "NV 3/3" : (atkLock ? "SUBE EDAD" : "150C 100O"),
                                    atkLock ? C15(34, 34, 42) : C15(74, 46, 42),
                                    atkLock ? C15(140, 86, 74) : C15(210, 115, 95),
                                    C15(255, 236, 220), atkLock ? C15(250, 130, 115) : C15(255, 220, 115));
                draw_icon_btn_2line(fb, 168, 32, 78, 28, TEX_BLD_BLACKSMITH, ICON_ARM,
                                    armMax ? "ARM MAX" : "+1 ARMA",
                                    armMax ? "NV 3/3" : (armLock ? "SUBE EDAD" : "150C 100O"),
                                    armLock ? C15(34, 34, 42) : C15(46, 56, 78),
                                    armLock ? C15(140, 86, 74) : C15(125, 160, 215),
                                    C15(225, 236, 255), armLock ? C15(250, 130, 115) : C15(255, 220, 115));
            }
            if (sb->type == BLD_FARM && sb->built) {
                snprintf(buf, sizeof(buf), "COM:%d HP:%d/%d", sb->foodLeft, sb->hp, sb->maxHp);
            } else {
                snprintf(buf, sizeof(buf), "HP:%d/%d", sb->hp, sb->maxHp);
            }
        }
        draw_text(fb, 86, infoY, buf, C15(150, 230, 160));
        if (sb->queueType >= 0) {
            snprintf(buf, sizeof(buf), "COLA:%d", sb->queueTimer / 6);
            draw_text(fb, 86, infoY + 13, buf, C15(140, 240, 180));
            fill_rect(fb, 86, infoY + 24, 160, 8, C15(14, 20, 30));
            draw_rect(fb, 86, infoY + 24, 160, 8, C15(100, 160, 210));
            int pct = 158 - (sb->queueTimer > 200 ? 150 : (sb->queueTimer * 158) / 260);
            if (pct < 8) pct = 8;
            if (pct > 158) pct = 158;
            fill_rect(fb, 87, infoY + 25, pct, 6, C15(70, 210, 130));
        }
    } else {
        int selCnt = 0;
        int firstU = -1;
        for (int i = 0; i < MAX_UNITS; i++) {
            if (g->units[i].active && g->units[i].selected) {
                selCnt++;
                if (firstU < 0) firstU = i;
            }
        }
        if (firstU >= 0) {
            draw_slot_mini_icon(fb, 86, 22, 9, (TexSlot)(TEX_UNIT_VILLAGER + g->units[firstU].type), ICON_POP);
        } else {
            draw_ui_icon(fb, 86, 22, 9, ICON_POP);
        }
        snprintf(buf, sizeof(buf), "SEL:%d %s", selCnt,
                 firstU >= 0 ? UNIT_STATS[g->units[firstU].type].name : "");
        draw_text_max(fb, 97, 23, buf, 24, C15(210, 230, 250));
        if (firstU >= 0) {
            const Unit *su = &g->units[firstU];
            snprintf(buf, sizeof(buf), "HP %d/%d", su->hp, su->maxHp);
            draw_text(fb, 86, 33, buf, C15(125, 240, 145));
        }
        fill_rect(fb, 86, 44, 160, 26, g->touchActionMode ? C15(120, 38, 38) : C15(38, 72, 118));
        draw_rect(fb, 86, 44, 160, 26, C15(205, 215, 235));
        draw_ui_icon(fb, 92, 52, 10, g->touchActionMode ? ICON_ATK_MODE : ICON_SMART_MODE);
        draw_text(fb, 106, 54, g->touchActionMode ? "MODO: ATACAR" : "MODO: INTELIG.", C15(245, 248, 255));

        draw_text(fb, 86, 76, "A: SEL.(2X=GRUPO)/ORD", C15(175, 190, 210));
        draw_text(fb, 86, 89, "Y: ZOOM + ECON/MIL", C15(135, 245, 165));
        snprintf(buf, sizeof(buf), "POST:%s  AF:%s",
                 g->milStance == STANCE_CHILL ? "CHIL" : "AGRES",
                 g->autoFarms ? "SI" : "NO");
        draw_text(fb, 86, 102, buf, C15(135, 220, 255));
        snprintf(buf, sizeof(buf), "MUS: %s", music_status_label());
        draw_text(fb, 86, 117, buf, C15(160, 225, 175));
    }

    // Bottom quick bar with icons
    fill_rect(fb, 2, 164, 44, 24, C15(45, 58, 76)); draw_rect(fb, 2, 164, 44, 24, C15(130, 165, 210));
    draw_ui_icon(fb, 4, 171, 9, ICON_IDLE_VIL); draw_text(fb, 15, 172, "ALD?", C15(245, 248, 255));

    fill_rect(fb, 48, 164, 44, 24, C15(45, 58, 76)); draw_rect(fb, 48, 164, 44, 24, C15(130, 165, 210));
    draw_ui_icon(fb, 51, 171, 9, ICON_TC); draw_text(fb, 63, 172, "CU", C15(245, 248, 255));

    fill_rect(fb, 94, 164, 48, 24, C15(68, 56, 36)); draw_rect(fb, 94, 164, 48, 24, C15(215, 175, 90));
    draw_ui_icon(fb, 96, 171, 9, ICON_BUILD); draw_text(fb, 107, 172, "OBRA", C15(255, 236, 160));

    fill_rect(fb, 144, 164, 56, 24, C15(36, 92, 60)); draw_rect(fb, 144, 164, 56, 24, C15(125, 245, 165));
    draw_ui_icon(fb, 146, 171, 9, ICON_ECO); draw_text(fb, 157, 172, "Y:ECO", C15(235, 255, 240));

    fill_rect(fb, 202, 164, 52, 24, C15(34, 72, 124)); draw_rect(fb, 202, 164, 52, 24, C15(105, 185, 255));
    draw_ui_icon(fb, 204, 171, 9, ICON_SCREEN); draw_text(fb, 215, 172, "X:PAN", C15(235, 248, 255));

    if (g->statusTimer > 0 && g->statusMsg[0] && !g->paused) {
        fill_rect(fb, 84, 144, 166, 13, C15(14, 28, 44));
        draw_rect(fb, 84, 144, 166, 13, C15(215, 172, 74));
        draw_text_max(fb, 88, 147, g->statusMsg, 26, C15(255, 235, 130));
    }

    if (g->yMenuOpen && !g->gameOnBottom) {
        draw_y_menu_overlay(g, fb);
    }
    if (g->paused) {
        draw_pause_overlay(g, fb);
    }
    if (g->gameOver && !g->gameOnBottom) {
        if (!g->spectateWorld) {
            fill_rect(fb, 34, 66, 188, 84, C15(14, 20, 34));
            draw_rect(fb, 34, 66, 188, 84, g->playerWon ? C15(255, 210, 60) : C15(245, 58, 58));
            draw_text(fb, 56, 78, g->playerWon ? "!VICTORIA!" : "PERDISTE - CU DESTR.",
                      g->playerWon ? C15(255, 232, 95) : C15(255, 118, 118));
            draw_btn(fb, 42, 110, 82, 32, "VER MUNDO",
                     g->gameOverSel == 0 ? C15(42, 112, 72) : C15(28, 44, 68),
                     g->gameOverSel == 0 ? C15(125, 255, 165) : C15(95, 130, 180));
            draw_btn(fb, 132, 110, 82, 32, "AL MENU",
                     g->gameOverSel == 1 ? C15(118, 44, 48) : C15(28, 44, 68),
                     g->gameOverSel == 1 ? C15(255, 155, 155) : C15(95, 130, 180));
        } else {
            draw_btn(fb, 2, 164, 252, 24, "MODO OBSERVAR - B/TOCAR: MENU", C15(32, 48, 74), C15(245, 200, 75));
        }
    }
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

static void draw_royal_crest(u16 *fb, int cx, int cy, int pulse) {
    u16 gold = pulse ? C15(255, 224, 90) : C15(235, 190, 62);
    fill_rect(fb, cx - 22, cy - 22, 44, 44, C15(24, 38, 68));
    draw_rect(fb, cx - 22, cy - 22, 44, 44, gold);
    draw_rect(fb, cx - 20, cy - 20, 40, 40, C15(125, 42, 44));
    fill_rect(fb, cx - 14, cy - 4, 28, 4, gold);
    fill_rect(fb, cx - 2, cy - 16, 4, 30, C15(225, 236, 250));
    fill_rect(fb, cx - 8, cy - 10, 16, 3, gold);
    fill_rect(fb, cx - 6, cy + 4, 12, 10, C15(212, 168, 62));
}

void render_menu_top(const GameState *g, u16 *fb) {
    fill_screen_fast(fb, C15(10, 16, 30));
    draw_rect(fb, 4, 4, DS_W - 8, DS_H - 8, C15(238, 192, 68));
    draw_rect(fb, 7, 7, DS_W - 14, DS_H - 14, C15(64, 96, 148));

    if (g->screen == SCREEN_INTRO) {
        int bar = (g->introTimer * 180) / 150;
        if (bar > 180) bar = 180;
        draw_royal_crest(fb, 128, 72, (g->frameCount >> 4) & 1);
        draw_text(fb, 66, 110, "EMPIRES CHRONICLE", C15(255, 224, 96));
        draw_text(fb, 72, 126, "EDICION NINTENDO DS", C15(150, 210, 255));
        fill_rect(fb, 38, 152, 180, 8, C15(18, 26, 46));
        draw_rect(fb, 38, 152, 180, 8, C15(215, 172, 74));
        fill_rect(fb, 40, 154, bar, 4, C15(80, 225, 130));
        return;
    }

    if (g->screen == SCREEN_TITLE) {
        fill_rect(fb, 12, 12, DS_W - 24, 34, C15(24, 38, 68));
        draw_rect(fb, 12, 12, DS_W - 24, 34, C15(238, 192, 68));
        draw_text(fb, 86, 20, "EMPIRES DS", C15(255, 228, 105));
        draw_text(fb, 62, 32, "EDICION DEFINITIVA", C15(145, 215, 255));
        draw_royal_crest(fb, 128, 92, (g->frameCount >> 4) & 1);
        if ((g->frameCount >> 4) & 1) {
            draw_text(fb, 44, 136, "TOCA LA PANTALLA TACTIL", C15(255, 240, 140));
        }
        draw_text(fb, 64, 150, "O PULSA A / START", C15(175, 205, 235));
        char info[42];
        snprintf(info, sizeof(info), "%s SD:%s T:%d I:%d",
                 g->isDsiHardware ? "DSI" : "DS",
                 textures_fat_ok() ? "OK" : "NO",
                 textures_loaded_count(), icons_loaded_count());
        draw_text(fb, 38, 170, info, C15(135, 225, 180));
        return;
    }

    fill_rect(fb, 8, 8, DS_W - 16, 20, C15(26, 42, 74));
    draw_text(fb, 16, 14, "EMPIRES DS", C15(255, 224, 96));
    char hwbuf[32];
    snprintf(hwbuf, sizeof(hwbuf), "TEX:%d/%d %s",
             textures_loaded_count(), TEX_SLOT_COUNT, music_status_label());
    draw_text(fb, 104, 14, hwbuf, C15(140, 228, 185));

    if (g->lan.state != LAN_NONE) {
        fill_rect(fb, 16, 42, 224, 124, C15(18, 28, 48));
        draw_rect(fb, 16, 42, 224, 124, C15(80, 180, 245));
        draw_text(fb, 24, 52,
                  g->lan.isNifi ? (g->lan.isHost ? "NIFI LOCAL (HOST P1)" : "NIFI LOCAL (INVITADO)") :
                  (g->lan.isHost ? "SALA WIFI (HOST)" : "BUSCAR SALA WIFI"),
                  C15(255, 232, 110));
        draw_text(fb, 24, 72, g->lan.statusText, C15(120, 245, 165));
        if (g->lan.myIpStr[0]) {
            char ipb[40];
            snprintf(ipb, sizeof(ipb), "RED: %s", g->lan.myIpStr);
            draw_text(fb, 24, 92, ipb, C15(200, 225, 245));
        }
        if (g->lan.peerFound) {
            char pb[40];
            snprintf(pb, sizeof(pb), "RIVAL: %s (%s)", g->lan.peerIpStr, CIV_DEFS[g->lan.peerCiv % CIV_COUNT].name);
            draw_text(fb, 24, 110, pb, C15(250, 208, 105));
        }
        draw_text(fb, 24, 138, "B: VOLVER  START/A: IR", C15(240, 160, 160));
        return;
    }

    const CivDef *c = &CIV_DEFS[g->menuCiv];
    fill_rect(fb, 12, 34, 232, 54, C15(20, 32, 54));
    draw_rect(fb, 12, 34, 232, 54, C15(95, 152, 225));
    draw_text(fb, 18, 39, "PAIS:", C15(160, 192, 220));
    draw_text(fb, 54, 39, c->name, C15(255, 236, 130));
    draw_text(fb, 18, 52, "BONO:", C15(160, 192, 220));
    draw_text(fb, 54, 52, c->bonusShort, C15(120, 245, 155));
    draw_text(fb, 18, 65, "UNICA:", C15(160, 192, 220));
    draw_text(fb, 60, 65, c->uniqueName, C15(235, 155, 255));
    char aiLine[40];
    snprintf(aiLine, sizeof(aiLine), "IA1:%-8.8s IA2:%-8.8s",
             CIV_DEFS[g->aiCiv[1] % CIV_COUNT].name, CIV_DEFS[g->aiCiv[2] % CIV_COUNT].name);
    draw_text(fb, 18, 76, aiLine, C15(180, 205, 235));

    fill_rect(fb, 12, 92, 232, 46, C15(22, 38, 60));
    draw_rect(fb, 12, 92, 232, 46, C15(215, 172, 74));
    char mapLine[40];
    if (g->menuMap == MAP_SEED) {
        snprintf(mapLine, sizeof(mapLine), "MAPA: SEMILLA (%s)", BIOME_NAMES[g->menuBiome % BIOME_COUNT]);
    } else {
        snprintf(mapLine, sizeof(mapLine), "MAPA: %s", MAP_NAMES[g->menuMap % MAP_COUNT]);
    }
    draw_text(fb, 18, 97, mapLine, C15(255, 232, 125));
    char cfgLine[40];
    snprintf(cfgLine, sizeof(cfgLine), "RIVALES:%d  %s", g->rivalCount, DIFF_NAMES[g->difficulty % DIFF_COUNT]);
    draw_text(fb, 18, 110, cfgLine, C15(140, 235, 175));
    char netLine[40];
    snprintf(netLine, sizeof(netLine), "ONLINE:%s %s",
             g->onlineEnabled ? "SI" : "NO",
             g->onlineEnabled ? (g->onlineIsWifi ? "WIFI" : "NIFI") : "LOCAL");
    draw_text(fb, 18, 123, netLine, C15(145, 215, 255));

    fill_rect(fb, 12, 144, 232, 34, C15(18, 28, 46));
    draw_rect(fb, 12, 144, 232, 34, C15(64, 96, 142));
    if (g->statusTimer > 0 && g->statusMsg[0]) {
        draw_text(fb, 18, 157, g->statusMsg, C15(255, 236, 120));
    } else {
        draw_text(fb, 18, 150, "TOCA UNA PESTANA O USA PAD", C15(205, 220, 240));
        draw_text(fb, 18, 163, "X:PANTALLA  START:EMPEZAR", C15(145, 220, 255));
    }
}

void render_menu_bottom(const GameState *g, u16 *fb) {
    fill_screen_fast(fb, C15(14, 22, 38));
    draw_rect(fb, 4, 4, DS_W - 8, DS_H - 8, C15(225, 180, 68));

    if (g->screen == SCREEN_INTRO) {
        draw_text(fb, 84, 90, "CARGANDO...", C15(220, 230, 248));
        return;
    }

    if (g->screen == SCREEN_TITLE) {
        fill_rect(fb, 16, 20, 224, 152, C15(20, 32, 54));
        draw_rect(fb, 16, 20, 224, 152, C15(88, 132, 198));
        draw_royal_crest(fb, 128, 66, (g->frameCount >> 4) & 1);
        draw_btn(fb, 28, 114, 200, 40, "  TOCA PARA EMPEZAR",
                 C15(36, 124, 68), C15(255, 218, 86));
        return;
    }

    if (g->lan.state != LAN_NONE) {
        fill_rect(fb, 14, 22, 228, 110, C15(20, 32, 54));
        draw_rect(fb, 14, 22, 228, 110, C15(85, 168, 235));
        draw_text(fb, 24, 34, g->lan.isNifi ? "CONEXION NIFI SIN WIFI" : "CONEXION WIFI UDP 47777",
                  C15(255, 226, 98));
        draw_text(fb, 24, 56, g->lan.statusText, C15(130, 245, 165));
        if (g->lan.peerFound) {
            draw_text(fb, 24, 80, "RIVAL LISTO PARA JUGAR!", C15(255, 235, 130));
        } else {
            draw_text(fb, 24, 80, "BUSCANDO JUGADOR CERCANO...", C15(180, 205, 230));
        }
        draw_btn(fb, 14, 148, 104, 30, "VOLVER (B)", C15(118, 42, 46), C15(235, 120, 120));
        draw_btn(fb, 134, 148, 108, 30,
                 g->lan.peerFound ? (g->lan.isHost ? "EMPEZAR!" : "UNIRSE!") : "ESPERANDO",
                 g->lan.peerFound ? C15(36, 124, 68) : C15(38, 52, 78),
                 g->lan.peerFound ? C15(120, 250, 155) : C15(110, 135, 175));
        return;
    }

    const char *tabNames[MENU_TAB_COUNT] = {"MAPA", "JUEGO", "PAIS", "ONLINE", "START"};
    for (int i = 0; i < MENU_TAB_COUNT; i++) {
        int y0 = 10 + i * 35;
        uint8_t active = ((int)g->menuTab == i);
        u16 bg = (i == MENU_TAB_START) ? C15(36, 126, 68) : (active ? C15(48, 86, 146) : C15(24, 36, 58));
        u16 brd = (i == MENU_TAB_START) ? C15(125, 255, 160) : (active ? C15(255, 215, 86) : C15(78, 108, 152));
        draw_btn(fb, 8, y0, 76, 31, tabNames[i], bg, brd);
    }

    fill_rect(fb, 92, 8, 156, 176, C15(18, 28, 48));
    draw_rect(fb, 92, 8, 156, 176, C15(82, 118, 172));
    fill_rect(fb, 92, 8, 156, 20, C15(32, 52, 88));
    draw_text(fb, 100, 14, tabNames[g->menuTab % MENU_TAB_COUNT], C15(255, 224, 96));

    char rowLbl[3][32];
    rowLbl[0][0] = rowLbl[1][0] = rowLbl[2][0] = '\0';
    if (g->menuTab == MENU_TAB_MAPA) {
        snprintf(rowLbl[0], sizeof(rowLbl[0]), "< %s >", MAP_NAMES[g->menuMap % MAP_COUNT]);
        if (g->menuMap == MAP_SEED) {
            snprintf(rowLbl[1], sizeof(rowLbl[1]), "SEM:%04X %s", (unsigned)(g->mapSeed & 0xFFFFu), BIOME_NAMES[g->menuBiome % BIOME_COUNT]);
        } else {
            snprintf(rowLbl[1], sizeof(rowLbl[1]), "BIOMA: %s", g->menuMap == MAP_SNOW ? "NIEVE" : "PRADERA");
        }
        snprintf(rowLbl[2], sizeof(rowLbl[2]), "EMPEZAR PARTIDA!");
    } else if (g->menuTab == MENU_TAB_JUEGO) {
        snprintf(rowLbl[0], sizeof(rowLbl[0]), "< RIVALES: %d >", g->rivalCount);
        snprintf(rowLbl[1], sizeof(rowLbl[1]), "< %s >", DIFF_NAMES[g->difficulty % DIFF_COUNT]);
        snprintf(rowLbl[2], sizeof(rowLbl[2]), "%s", g->hasSaveFile ? "CARGAR SD (OK)" : "SD SIN PARTIDA");
    } else if (g->menuTab == MENU_TAB_PAIS) {
        snprintf(rowLbl[0], sizeof(rowLbl[0]), "< TU:%s >", CIV_DEFS[g->menuCiv % CIV_COUNT].name);
        snprintf(rowLbl[1], sizeof(rowLbl[1]), "< IA1:%s >", CIV_DEFS[g->aiCiv[1] % CIV_COUNT].name);
        snprintf(rowLbl[2], sizeof(rowLbl[2]), "< IA2:%s >", CIV_DEFS[g->aiCiv[2] % CIV_COUNT].name);
    } else {
        snprintf(rowLbl[0], sizeof(rowLbl[0]), "ONLINE: %s", g->onlineEnabled ? "SI" : "NO");
        snprintf(rowLbl[1], sizeof(rowLbl[1]), "RED: %s", g->onlineIsWifi ? "WIFI UDP" : "NIFI DS");
        snprintf(rowLbl[2], sizeof(rowLbl[2]), "ROL: %s", g->onlineHostMode ? "HOST" : "UNIRSE");
    }

    for (int r = 0; r < 3; r++) {
        int ry = 34 + r * 40;
        uint8_t sel = (g->menuRow == r + 1);
        draw_btn(fb, 94, ry, 152, 32, rowLbl[r],
                 sel ? C15(46, 82, 134) : C15(26, 40, 66),
                 sel ? C15(255, 215, 86) : C15(78, 110, 158));
    }

    if (g->menuTab == MENU_TAB_JUEGO) {
        draw_btn(fb, 94, 152, 152, 26,
                 g->gameOnBottom ? "PANTALLA: ABAJO" : "PANTALLA: ARRIBA",
                 C15(34, 62, 102), C15(110, 182, 248));
    }
}
