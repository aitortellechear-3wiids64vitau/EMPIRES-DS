#include "game.h"
#include "font.h"
#include "png_loader.h"
#include "music.h"
#include <stdio.h>
#include <string.h>

#define C16(r, g, b) emp_rgb24((u8)(r), (u8)(g), (u8)(b))

static inline void put_px(u16 *fb, int fbW, int fbH, int x, int y, u16 col) {
    if ((unsigned)x < (unsigned)fbW && (unsigned)y < (unsigned)fbH) {
        fb[y * fbW + x] = col;
    }
}

static void fill_screen_fast(u16 *fb, int fbW, int fbH, u16 col) {
    int total = fbW * fbH;
    for (int i = 0; i < total; i++) fb[i] = col;
}

static void fill_rect(u16 *fb, int fbW, int fbH, int x, int y, int w, int h, u16 col) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w > fbW) ? fbW : (x + w);
    int y1 = (y + h > fbH) ? fbH : (y + h);
    if (x0 >= x1 || y0 >= y1) return;

    for (int py = y0; py < y1; py++) {
        u16 *row = &fb[py * fbW];
        for (int px = x0; px < x1; px++) row[px] = col;
    }
}

static void draw_rect(u16 *fb, int fbW, int fbH, int x, int y, int w, int h, u16 col) {
    for (int i = 0; i < w; i++) {
        put_px(fb, fbW, fbH, x + i, y, col);
        put_px(fb, fbW, fbH, x + i, y + h - 1, col);
    }
    for (int j = 0; j < h; j++) {
        put_px(fb, fbW, fbH, x, y + j, col);
        put_px(fb, fbW, fbH, x + w - 1, y + j, col);
    }
}

static void draw_char(u16 *fb, int fbW, int fbH, int x, int y, char c, u16 col) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    int idx = (int)c - 32;
    if (idx < 0 || idx > 63) idx = 0;
    const uint8_t *glyph = FONT_5X7[idx];
    for (int colIdx = 0; colIdx < 5; colIdx++) {
        uint8_t bits = glyph[colIdx];
        for (int row = 0; row < 7; row++) {
            if (bits & (1 << row)) put_px(fb, fbW, fbH, x + colIdx, y + row, col);
        }
    }
}

static void draw_text(u16 *fb, int fbW, int fbH, int x, int y, const char *s, u16 col) {
    int cx = x;
    while (*s) {
        draw_char(fb, fbW, fbH, cx, y, *s, col);
        cx += 6;
        s++;
    }
}

static void draw_text_max(u16 *fb, int fbW, int fbH, int x, int y, const char *s, int maxChars, u16 col) {
    int cx = x;
    for (int i = 0; s[i] && i < maxChars; i++) {
        draw_char(fb, fbW, fbH, cx, y, s[i], col);
        cx += 6;
    }
}

static const uint8_t ISO_SPANS[13] = {0, 2, 4, 6, 8, 10, 12, 10, 8, 6, 4, 2, 0};

static void draw_iso_diamond_fast(u16 *fb, int fbW, int fbH, int cx, int topY, u16 col, u16 border) {
    int dy0 = (topY < 0) ? -topY : 0;
    int dy1 = (topY + 12 >= fbH) ? (fbH - 1 - topY) : 12;
    if (dy0 > dy1) return;

    for (int dy = dy0; dy <= dy1; dy++) {
        int span = ISO_SPANS[dy];
        int rx0 = cx - span;
        int rx1 = cx + span;
        if (rx1 < 0 || rx0 >= fbW) continue;

        u16 *row = &fb[(topY + dy) * fbW];
        int x0 = rx0 < 0 ? 0 : rx0;
        int x1 = rx1 >= fbW ? fbW - 1 : rx1;
        for (int px = x0; px <= x1; px++) {
            row[px] = (px == rx0 || px == rx1) ? border : col;
        }
    }
}

static int render_zoom_num(const GameState *g) {
    if (g->zoomLevel == 0) return 7;
    if (g->zoomLevel == 2) return 15;
    return 10;
}

static void draw_iso_diamond_zoom(u16 *fb, int fbW, int fbH, int cx, int topY, int halfTw, int halfTh, u16 col, u16 border) {
    int th = halfTh * 2;
    if (th <= 0 || halfTh <= 0) return;
    int dy0 = (topY < 0) ? -topY : 0;
    int dy1 = (topY + th >= fbH) ? (fbH - 1 - topY) : th;
    if (dy0 > dy1) return;

    for (int dy = dy0; dy <= dy1; dy++) {
        int d = (dy <= halfTh) ? dy : (th - dy);
        int span = (halfTw * d) / halfTh;
        int rx0 = cx - span;
        int rx1 = cx + span;
        if (rx1 < 0 || rx0 >= fbW) continue;
        u16 *row = &fb[(topY + dy) * fbW];
        int x0 = rx0 < 0 ? 0 : rx0;
        int x1 = rx1 >= fbW ? fbW - 1 : rx1;
        for (int px = x0; px <= x1; px++) {
            row[px] = (px == rx0 || px == rx1) ? border : col;
        }
    }
}

static void draw_iso_diamond_outline_zoom(u16 *fb, int fbW, int fbH, int cx, int topY, int halfTw, int halfTh, u16 col, u16 border) {
    int th = halfTh * 2;
    if (th <= 0 || halfTh <= 0) return;
    for (int dy = 0; dy <= th; dy++) {
        int py = topY + dy;
        if ((unsigned)py >= (unsigned)fbH) continue;
        int d = (dy <= halfTh) ? dy : (th - dy);
        int span = (halfTw * d) / halfTh;
        int x0 = cx - span, x1 = cx + span;
        put_px(fb, fbW, fbH, x0, py, border);
        put_px(fb, fbW, fbH, x1, py, border);
        for (int px = x0 + 1; px < x1; px++) {
            if (((px + py) & 1) == 0) put_px(fb, fbW, fbH, px, py, col);
        }
    }
}

static void blit_iso_tile(u16 *fb, int fbW, int fbH, int cx, int topY, const IsoTileData *iso) {
    int halfTw = iso->halfTw;
    int halfTh = iso->halfTh;
    int th = halfTh * 2;
    int w = iso->width;
    if (th <= 0 || halfTh <= 0) return;
    int dy0 = (topY < 0) ? -topY : 0;
    int dy1 = (topY + th >= fbH) ? (fbH - 1 - topY) : th;
    if (dy0 > dy1) return;

    for (int dy = dy0; dy <= dy1; dy++) {
        int d = (dy <= halfTh) ? dy : (th - dy);
        int span = (halfTw * d) / halfTh;
        int rx0 = cx - span;
        int rx1 = cx + span;
        if (rx1 < 0 || rx0 >= fbW) continue;
        const u16 *srcRow = &iso->pixels[dy * w + halfTw];
        u16 *dstRow = &fb[(topY + dy) * fbW + cx];
        int dx0 = (rx0 < 0) ? -cx : -span;
        int dx1 = (rx1 >= fbW) ? (fbW - 1 - cx) : span;
        for (int dx = dx0; dx <= dx1; dx++) {
            dstRow[dx] = srcRow[dx];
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
    if (owner == FACTION_PLAYER) return C16(40, 152, 255);
    if (owner == FACTION_AI1) return C16(248, 52, 56);
    return C16(255, 200, 28);
}

static void blit_sd_texture_zoom(u16 *fb, int fbW, int fbH, const SDTexture *tex, int sx, int bottomY,
                                 u16 teamCol, uint8_t flipX, uint8_t fogState, int zNum) {
    int w = tex->width;
    int h = tex->height;
    if (zNum == 10) {
        int x0 = sx - (w >> 1);
        int y0 = bottomY - h + (int)tex->bottomTrim + 4;

        int ty0 = y0 < 0 ? -y0 : 0;
        int ty1 = (y0 + h > fbH) ? (fbH - y0) : h;
        int tx0 = x0 < 0 ? -x0 : 0;
        int tx1 = (x0 + w > fbW) ? (fbW - x0) : w;

        for (int ty = ty0; ty < ty1; ty++) {
            const u16 *srcRow = &tex->pixels[ty * w];
            const uint8_t *alphaRow = &tex->alpha[ty * w];
            u16 *dstRow = &fb[(y0 + ty) * fbW + x0];
            if (flipX) {
                for (int tx = tx0; tx < tx1; tx++) {
                    int sIdx = w - 1 - tx;
                    if (alphaRow[sIdx]) {
                        u16 c = srcRow[sIdx];
                        dstRow[tx] = (fogState == 1) ? (u16)((c >> 1) & 0x7BEFu) : c;
                    }
                }
            } else {
                for (int tx = tx0; tx < tx1; tx++) {
                    if (alphaRow[tx]) {
                        u16 c = srcRow[tx];
                        dstRow[tx] = (fogState == 1) ? (u16)((c >> 1) & 0x7BEFu) : c;
                    }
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
        int dy1 = (y0 + dh > fbH) ? (fbH - y0) : dh;
        int dx0 = x0 < 0 ? -x0 : 0;
        int dx1 = (x0 + dw > fbW) ? (fbW - x0) : dw;

        for (int dy = dy0; dy < dy1; dy++) {
            int sy = (dy * h) / dh;
            const u16 *srcRow = &tex->pixels[sy * w];
            const uint8_t *alphaRow = &tex->alpha[sy * w];
            u16 *dstRow = &fb[(y0 + dy) * fbW + x0];
            for (int dx = dx0; dx < dx1; dx++) {
                int sIdx = (dx * w) / dw;
                if (flipX) sIdx = w - 1 - sIdx;
                if (alphaRow[sIdx]) {
                    u16 c = srcRow[sIdx];
                    dstRow[dx] = (fogState == 1) ? (u16)((c >> 1) & 0x7BEFu) : c;
                }
            }
        }
    }
    if (teamCol) {
        fill_rect(fb, fbW, fbH, sx - 3, bottomY - 1, 7, 3, teamCol);
        draw_rect(fb, fbW, fbH, sx - 3, bottomY - 1, 7, 3, C16(16, 20, 28));
    }
}

static void blit_tex_box(u16 *fb, int fbW, int fbH, const SDTexture *tex, int x, int y, int sz) {
    if (!tex || !tex->loaded || !tex->pixels || tex->width == 0 || tex->height == 0 || sz <= 0) return;
    int w = (int)tex->width;
    int h = (int)tex->height;
    for (int dy = 0; dy < sz; dy++) {
        int sy = (dy * h) / sz;
        const u16 *srcRow = &tex->pixels[sy * w];
        const uint8_t *alphaRow = tex->alpha ? &tex->alpha[sy * w] : NULL;
        for (int dx = 0; dx < sz; dx++) {
            int sx = (dx * w) / sz;
            if (alphaRow ? alphaRow[sx] : (srcRow[sx] != 0)) {
                put_px(fb, fbW, fbH, x + dx, y + dy, srcRow[sx]);
            }
        }
    }
}

static void draw_ui_icon(u16 *fb, int fbW, int fbH, int x, int y, int sz, IconSlot slot) {
    const SDTexture *ic = icons_get(slot);
    if (ic) {
        blit_tex_box(fb, fbW, fbH, ic, x, y, sz);
        return;
    }
    switch (slot) {
        case ICON_WOOD:
            fill_rect(fb, fbW, fbH, x, y + 1, sz, sz - 2, C16(156, 94, 44));
            fill_rect(fb, fbW, fbH, x + sz - 2, y + 1, 2, sz - 2, C16(218, 162, 92));
            break;
        case ICON_FOOD:
            fill_rect(fb, fbW, fbH, x + 1, y + 1, sz - 2, sz - 1, C16(235, 56, 62));
            put_px(fb, fbW, fbH, x + (sz >> 1), y, C16(82, 224, 82));
            break;
        case ICON_GOLD:
            fill_rect(fb, fbW, fbH, x + 1, y + 1, sz - 2, sz - 2, C16(255, 208, 42));
            put_px(fb, fbW, fbH, x + 2, y + 2, C16(255, 250, 185));
            break;
        case ICON_STONE:
            fill_rect(fb, fbW, fbH, x, y + 1, sz - 1, sz - 2, C16(168, 178, 192));
            fill_rect(fb, fbW, fbH, x + 1, y + 1, 2, 2, C16(230, 238, 246));
            break;
        case ICON_POP:
            fill_rect(fb, fbW, fbH, x + 1, y, sz - 2, 3, C16(240, 210, 170));
            fill_rect(fb, fbW, fbH, x, y + 3, sz, sz - 3, C16(95, 225, 130));
            break;
        case ICON_AGE:
            fill_rect(fb, fbW, fbH, x + 1, y + 2, sz - 2, sz - 2, C16(230, 186, 62));
            fill_rect(fb, fbW, fbH, x + 1, y + 1, 2, 2, C16(255, 232, 120));
            fill_rect(fb, fbW, fbH, x + sz - 3, y + 1, 2, 2, C16(255, 232, 120));
            break;
        case ICON_ATK:
            for (int k = 0; k < sz - 1; k++) put_px(fb, fbW, fbH, x + k, y + sz - 1 - k, C16(225, 236, 248));
            fill_rect(fb, fbW, fbH, x, y + sz - 3, 3, 2, C16(212, 154, 58));
            break;
        case ICON_ARM:
            fill_rect(fb, fbW, fbH, x + 1, y, sz - 2, sz - 1, C16(130, 175, 228));
            draw_rect(fb, fbW, fbH, x + 1, y, sz - 2, sz - 1, C16(225, 236, 248));
            break;
        case ICON_BELL:
            fill_rect(fb, fbW, fbH, x + 1, y + 1, sz - 2, sz - 2, C16(248, 206, 68));
            put_px(fb, fbW, fbH, x + (sz >> 1), y + sz - 1, C16(255, 240, 150));
            break;
        case ICON_EMERGENCY:
            fill_rect(fb, fbW, fbH, x + 1, y + 1, sz - 2, sz - 2, C16(235, 52, 52));
            fill_rect(fb, fbW, fbH, x + (sz >> 1), y + 2, 1, sz - 4, C16(255, 240, 140));
            break;
        case ICON_IDLE_VIL:
            fill_rect(fb, fbW, fbH, x + 2, y + 1, 3, 3, C16(238, 205, 172));
            fill_rect(fb, fbW, fbH, x + 1, y + 4, 5, 3, C16(64, 158, 245));
            break;
        case ICON_TC:
            fill_rect(fb, fbW, fbH, x + 1, y + 2, sz - 2, sz - 2, C16(218, 202, 168));
            fill_rect(fb, fbW, fbH, x, y + 1, sz, 2, C16(52, 148, 240));
            break;
        case ICON_BUILD:
            fill_rect(fb, fbW, fbH, x + 1, y + 1, sz - 2, 3, C16(215, 175, 86));
            fill_rect(fb, fbW, fbH, x + (sz >> 1), y + 3, 2, sz - 3, C16(168, 110, 56));
            break;
        case ICON_ECO:
            fill_rect(fb, fbW, fbH, x + 1, y + 2, sz - 2, sz - 2, C16(62, 198, 108));
            fill_rect(fb, fbW, fbH, x + 2, y + 1, 3, 2, C16(245, 212, 72));
            break;
        case ICON_ATK_MODE:
            fill_rect(fb, fbW, fbH, x + 1, y + 1, sz - 2, sz - 2, C16(225, 62, 62));
            put_px(fb, fbW, fbH, x + (sz >> 1), y + (sz >> 1), C16(255, 235, 120));
            break;
        case ICON_SMART_MODE:
            fill_rect(fb, fbW, fbH, x + 1, y + 1, sz - 2, sz - 2, C16(68, 165, 240));
            put_px(fb, fbW, fbH, x + (sz >> 1), y + (sz >> 1), C16(240, 250, 255));
            break;
        case ICON_SCREEN:
            draw_rect(fb, fbW, fbH, x, y, sz, sz - 1, C16(130, 205, 255));
            fill_rect(fb, fbW, fbH, x + 1, y + 2, sz - 2, 1, C16(240, 200, 88));
            break;
        case ICON_ZOOM:
            draw_rect(fb, fbW, fbH, x, y, sz - 1, sz - 1, C16(145, 238, 185));
            put_px(fb, fbW, fbH, x + sz - 1, y + sz - 1, C16(245, 210, 90));
            break;
        default:
            fill_rect(fb, fbW, fbH, x + 1, y + 1, sz - 2, sz - 2, C16(180, 200, 225));
            break;
    }
}

static void draw_slot_mini_icon(u16 *fb, int fbW, int fbH, int x, int y, int sz, TexSlot texSlot, IconSlot fallback) {
    const SDTexture *t = textures_get(texSlot);
    if (t) blit_tex_box(fb, fbW, fbH, t, x, y, sz);
    else draw_ui_icon(fb, fbW, fbH, x, y, sz, fallback);
}

static void draw_tree(u16 *fb, int fbW, int fbH, int sx, int sy, uint8_t fogState, uint8_t biome) {
    uint8_t isSnow = (biome == BIOME_SNOW);
    uint8_t isDesert = (biome == BIOME_DESERT);
    fill_rect(fb, fbW, fbH, sx - 3, sy + 1, 7, 2, isSnow ? C16(140, 162, 188) : (isDesert ? C16(150, 120, 62) : C16(24, 62, 22)));
    u16 trunk = fogState == 2 ? C16(126, 78, 38) : C16(64, 40, 20);
    if (isDesert) {
        u16 palm1 = fogState == 2 ? C16(44, 178, 56) : C16(22, 92, 28);
        u16 palm2 = fogState == 2 ? C16(92, 212, 72) : C16(46, 108, 36);
        fill_rect(fb, fbW, fbH, sx - 1, sy - 11, 3, 12, trunk);
        fill_rect(fb, fbW, fbH, sx - 7, sy - 14, 15, 4, palm1);
        fill_rect(fb, fbW, fbH, sx - 4, sy - 17, 9, 4, palm2);
        return;
    }
    u16 leaf1 = isSnow ? (fogState == 2 ? C16(28, 114, 96) : C16(16, 58, 48))
                       : (fogState == 2 ? C16(32, 148, 44) : C16(16, 74, 24));
    u16 leaf2 = isSnow ? (fogState == 2 ? C16(48, 152, 128) : C16(24, 78, 66))
                       : (fogState == 2 ? C16(56, 192, 66) : C16(28, 98, 34));
    u16 leaf3 = isSnow ? (fogState == 2 ? C16(234, 246, 255) : C16(118, 130, 144))
                       : (fogState == 2 ? C16(92, 224, 88) : C16(44, 114, 44));
    fill_rect(fb, fbW, fbH, sx - 1, sy - 6, 3, 7, trunk);
    fill_rect(fb, fbW, fbH, sx - 6, sy - 12, 13, 6, leaf1);
    fill_rect(fb, fbW, fbH, sx - 4, sy - 16, 9, 5, leaf2);
    fill_rect(fb, fbW, fbH, sx - 2, sy - 19, 5, 3, leaf3);
    if (isSnow && fogState == 2) {
        put_px(fb, fbW, fbH, sx - 4, sy - 12, C16(240, 248, 255));
        put_px(fb, fbW, fbH, sx + 3, sy - 12, C16(240, 248, 255));
    }
}

static void draw_animal_sprite(u16 *fb, int fbW, int fbH, const Animal *a, int sx, int sy, uint8_t fogState, int zNum) {
    TexSlot slot = TEX_ANIMAL_SHEEP;
    if (a->type == ANIMAL_COW) slot = TEX_ANIMAL_COW;
    else if (a->type == ANIMAL_DEER) slot = TEX_ANIMAL_DEER;
    const SDTexture *sdTex = textures_get(slot);
    int step = ((a->animTick >> 4) & 1);
    int dir = a->facingLeft ? -1 : 1;

    fill_rect(fb, fbW, fbH, sx - 4, sy, 8, 2, C16(22, 30, 22));
    if (sdTex) {
        blit_sd_texture_zoom(fb, fbW, fbH, sdTex, sx, sy + step, 0, a->facingLeft, fogState, zNum);
        return;
    }

    int bw = (a->type == ANIMAL_COW ? 11 : 8) * zNum / 10;
    int bh = (a->type == ANIMAL_COW ? 6 : 5) * zNum / 10;
    if (bw < 5) bw = 5;
    if (bh < 3) bh = 3;

    if (a->type == ANIMAL_SHEEP) {
        u16 wool = fogState == 2 ? C16(246, 244, 232) : C16(126, 126, 118);
        u16 head = fogState == 2 ? C16(52, 48, 54) : C16(28, 26, 30);
        fill_rect(fb, fbW, fbH, sx - (bw >> 1), sy - bh - 2 + step, bw, bh, wool);
        fill_rect(fb, fbW, fbH, sx + dir * ((bw >> 1) - 1) - 1, sy - bh - 1 + step, 3, 3, head);
        fill_rect(fb, fbW, fbH, sx - 3, sy - 2, 1, 2, head);
        fill_rect(fb, fbW, fbH, sx + 2, sy - 2, 1, 2, head);
    } else if (a->type == ANIMAL_COW) {
        u16 body = fogState == 2 ? C16(240, 236, 226) : C16(122, 120, 114);
        u16 spot = fogState == 2 ? C16(64, 48, 38) : C16(34, 26, 20);
        fill_rect(fb, fbW, fbH, sx - (bw >> 1), sy - bh - 3 + step, bw, bh, body);
        fill_rect(fb, fbW, fbH, sx - 2, sy - bh - 2 + step, 4, 3, spot);
        fill_rect(fb, fbW, fbH, sx + dir * ((bw >> 1)), sy - bh - 3 + step, 3, 4, spot);
        fill_rect(fb, fbW, fbH, sx - 4, sy - 3, 2, 3, spot);
        fill_rect(fb, fbW, fbH, sx + 2, sy - 3, 2, 3, spot);
    } else {
        u16 fur = fogState == 2 ? C16(184, 122, 64) : C16(94, 62, 32);
        u16 horn = fogState == 2 ? C16(228, 204, 152) : C16(116, 102, 76);
        fill_rect(fb, fbW, fbH, sx - (bw >> 1), sy - bh - 4 + step, bw, bh - 1, fur);
        fill_rect(fb, fbW, fbH, sx + dir * ((bw >> 1) - 1), sy - bh - 7 + step, 2, 5, fur);
        put_px(fb, fbW, fbH, sx + dir * (bw >> 1), sy - bh - 9 + step, horn);
        put_px(fb, fbW, fbH, sx + dir * ((bw >> 1) + 1), sy - bh - 8 + step, horn);
        fill_rect(fb, fbW, fbH, sx - 3, sy - 4, 1, 4, fur);
        fill_rect(fb, fbW, fbH, sx + 2, sy - 4, 1, 4, fur);
    }
}

static void draw_building_sprite(u16 *fb, int fbW, int fbH, const Building *b, int sx, int sy, int32_t frame, int zNum) {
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

    fill_rect(fb, fbW, fbH, sx - (w >> 1) + 2, sy, w, 3, C16(18, 26, 18));

    if (sdTex) {
        blit_sd_texture_zoom(fb, fbW, fbH, sdTex, sx, sy, team, 0, 2, zNum);
        w = (sdTex->width * zNum) / 10;
        h = (sdTex->height * zNum) / 10;
    } else if (!b->built) {
        fill_rect(fb, fbW, fbH, sx - (w >> 1), sy - h, w, h, C16(156, 118, 66));
        fill_rect(fb, fbW, fbH, sx - (w >> 1) + 2, sy - h + 2, w - 4, h - 4, C16(118, 86, 46));
        fill_rect(fb, fbW, fbH, sx - (w >> 1), sy - (h >> 1), w, 2, C16(225, 182, 92));
        fill_rect(fb, fbW, fbH, sx - 1, sy - h - 3, 2, h + 3, C16(225, 182, 92));
        draw_rect(fb, fbW, fbH, sx - (w >> 1), sy - h, w, h, C16(72, 52, 28));
        fill_rect(fb, fbW, fbH, sx + 1, sy - h - 5, 4, 3, team);
    } else if (b->type == BLD_FARM) {
        fill_rect(fb, fbW, fbH, sx - (w >> 1), sy - h, w, h, C16(132, 92, 46));
        draw_rect(fb, fbW, fbH, sx - (w >> 1), sy - h, w, h, C16(178, 128, 64));
        for (int r = 0; r < 3; r++) {
            int ry = sy - h + 2 + (r * (h - 2)) / 3;
            fill_rect(fb, fbW, fbH, sx - (w >> 1) + 2, ry, w - 4, 2, (r & 1) ? C16(242, 208, 62) : C16(108, 198, 68));
        }
        fill_rect(fb, fbW, fbH, sx - (w >> 1) + 1, sy - h - 3, 4, 3, team);
    } else {
        u16 wall = C16(218, 204, 172);
        u16 wallShade = C16(166, 152, 126);
        u16 roof = team;
        if (b->type == BLD_DOCK || b->type == BLD_LUMBER_CAMP) wall = C16(162, 112, 60);
        if (b->type == BLD_MINING_CAMP) wall = C16(146, 152, 162);

        fill_rect(fb, fbW, fbH, sx - (w >> 1), sy - h, w, h, wall);
        fill_rect(fb, fbW, fbH, sx, sy - h, w >> 1, h, wallShade);
        fill_rect(fb, fbW, fbH, sx - (w >> 1) - 1, sy - h - 4, w + 2, 5, roof);
        if (b->type == BLD_MILL) {
            fill_rect(fb, fbW, fbH, sx - 6, sy - h - 6, 12, 2, C16(245, 232, 195));
            fill_rect(fb, fbW, fbH, sx - 1, sy - h - 10, 2, 10, C16(245, 232, 195));
        } else if (b->type == BLD_LUMBER_CAMP) {
            fill_rect(fb, fbW, fbH, sx - 6, sy - 4, 5, 4, C16(126, 76, 36));
            fill_rect(fb, fbW, fbH, sx + 2, sy - 3, 5, 3, C16(146, 92, 46));
        } else if (b->type == BLD_MINING_CAMP) {
            fill_rect(fb, fbW, fbH, sx - 4, sy - 6, 8, 6, C16(44, 46, 52));
            fill_rect(fb, fbW, fbH, sx - 2, sy - 4, 4, 3, C16(250, 204, 48));
        } else if (b->type == BLD_CASTLE || b->type == BLD_TOWER || b->type == BLD_TC) {
            for (int m = -(w >> 1); m < (w >> 1); m += 4) {
                fill_rect(fb, fbW, fbH, sx + m, sy - h - 6, 2, 2, wall);
            }
            fill_rect(fb, fbW, fbH, sx - 2, sy - 7, 4, 7, C16(74, 48, 28));
        }
        draw_rect(fb, fbW, fbH, sx - (w >> 1), sy - h, w, h, C16(38, 34, 28));
        fill_rect(fb, fbW, fbH, sx, sy - h - 11, 1, 6, C16(235, 235, 235));
        fill_rect(fb, fbW, fbH, sx + 1, sy - h - 11, 4, 3, team);
    }

    if (b->type == BLD_TC && b->garrisonCount > 0) {
        char gbuf[12];
        snprintf(gbuf, sizeof(gbuf), "G:%d", b->garrisonCount);
        fill_rect(fb, fbW, fbH, sx - 12, sy - h - 17, 26, 9, C16(14, 24, 38));
        draw_rect(fb, fbW, fbH, sx - 12, sy - h - 17, 26, 9, C16(255, 220, 86));
        draw_text(fb, fbW, fbH, sx - 10, sy - h - 16, gbuf, C16(255, 240, 145));
    }

    if (b->hp < (b->maxHp >> 1)) {
        int flick = (frame >> 2) & 3;
        fill_rect(fb, fbW, fbH, sx - 4 + flick, sy - h + 2, 3, 4, C16(255, 128, 20));
        fill_rect(fb, fbW, fbH, sx - 3 + flick, sy - h + 1, 2, 2, C16(255, 236, 68));
    }

    if (b->selected) {
        draw_rect(fb, fbW, fbH, sx - (w >> 1) - 2, sy - h - 5, w + 4, h + 7, C16(64, 255, 96));
    }
    if (b->hp < b->maxHp) {
        int bw = w > 24 ? 24 : w;
        int filled = (b->hp * bw) / b->maxHp;
        fill_rect(fb, fbW, fbH, sx - (bw >> 1), sy - h - 8, bw, 2, C16(140, 20, 20));
        fill_rect(fb, fbW, fbH, sx - (bw >> 1), sy - h - 8, filled, 2, C16(56, 245, 76));
    }
}

static void draw_unit_sprite(u16 *fb, int fbW, int fbH, const Unit *u, int sx, int sy, int zNum) {
    u16 team = faction_color(u->owner);
    TexSlot slot = (TexSlot)(TEX_UNIT_VILLAGER + u->type);
    if (u->type == UNIT_SCOUT && textures_get(TEX_UNIT_KNIGHT)) {
        slot = TEX_UNIT_KNIGHT;
    }
    const SDTexture *sdTex = textures_get(slot);
    int step = ((u->animTick >> 3) & 1) && u->state != USTATE_IDLE ? 1 : 0;
    int dir = u->facingLeft ? -1 : 1;

    fill_rect(fb, fbW, fbH, sx - 4, sy, 9, 2, C16(22, 30, 22));
    if (u->selected) {
        draw_rect(fb, fbW, fbH, sx - 6, sy - 2, 13, 5, C16(64, 255, 96));
    }

    if (sdTex) {
        blit_sd_texture_zoom(fb, fbW, fbH, sdTex, sx, sy + step, team, u->facingLeft, 2, zNum);
    } else if (u->type == UNIT_FISHING || u->type == UNIT_GALLEY) {
        fill_rect(fb, fbW, fbH, sx - 7, sy - 4 + step, 14, 4, C16(136, 86, 46));
        put_px(fb, fbW, fbH, sx + dir * 7, sy - 5 + step, C16(168, 108, 60));
        fill_rect(fb, fbW, fbH, sx - 1, sy - 13 + step, 1, 9, C16(95, 60, 32));
        int sailX = (dir > 0) ? sx : (sx - 6);
        fill_rect(fb, fbW, fbH, sailX, sy - 12 + step, 6, 6, u->type == UNIT_GALLEY ? team : C16(236, 236, 224));
    } else if (u->type == UNIT_RAM || u->type == UNIT_MANGONEL) {
        fill_rect(fb, fbW, fbH, sx - 6, sy - 6 + step, 12, 5, C16(140, 92, 48));
        fill_rect(fb, fbW, fbH, sx - 5, sy - 2, 3, 3, C16(65, 42, 24));
        fill_rect(fb, fbW, fbH, sx + 2, sy - 2, 3, 3, C16(65, 42, 24));
        if (u->type == UNIT_MANGONEL) {
            fill_rect(fb, fbW, fbH, sx - 1, sy - 11 + step, 2, 6, C16(110, 74, 38));
            fill_rect(fb, fbW, fbH, sx + (dir > 0 ? -1 : -3), sy - 12 + step, 4, 2, C16(180, 185, 195));
        } else {
            fill_rect(fb, fbW, fbH, sx - 7, sy - 7 + step, 14, 3, team);
            fill_rect(fb, fbW, fbH, sx + dir * 6, sy - 5 + step, 3, 2, C16(185, 195, 205));
        }
    } else if (u->type == UNIT_SCOUT) {
        fill_rect(fb, fbW, fbH, sx - 5, sy - 5 + step, 10, 4, C16(168, 112, 62));
        fill_rect(fb, fbW, fbH, sx - 4, sy - 1 + step, 2, 2, C16(120, 78, 40));
        fill_rect(fb, fbW, fbH, sx + 2, sy - 1 + step, 2, 2, C16(120, 78, 40));
        int hx = (dir > 0) ? (sx + 3) : (sx - 6);
        fill_rect(fb, fbW, fbH, hx, sy - 9 + step, 3, 4, C16(152, 98, 52));
        put_px(fb, fbW, fbH, (dir > 0) ? (sx + 6) : (sx - 7), sy - 8 + step, C16(132, 82, 42));
        fill_rect(fb, fbW, fbH, sx - 2, sy - 10 + step, 4, 5, team);
        fill_rect(fb, fbW, fbH, sx - 1, sy - 13 + step, 3, 3, C16(235, 205, 170));
        fill_rect(fb, fbW, fbH, sx - dir * 3, sy - 15 + step, 1, 7, C16(200, 200, 200));
        fill_rect(fb, fbW, fbH, sx - dir * 3 + (dir > 0 ? -3 : 1), sy - 15 + step, 3, 2, C16(250, 215, 70));
    } else if (u->type == UNIT_KNIGHT || u->type == UNIT_UNIQUE) {
        fill_rect(fb, fbW, fbH, sx - 5, sy - 6 + step, 10, 5, C16(145, 96, 56));
        int hx = (dir > 0) ? (sx + 4) : (sx - 6);
        fill_rect(fb, fbW, fbH, hx, sy - 9 + step, 2, 4, C16(125, 82, 46));
        fill_rect(fb, fbW, fbH, sx - 2, sy - 11 + step, 5, 6, team);
        fill_rect(fb, fbW, fbH, sx - 1, sy - 14 + step, 3, 3, C16(235, 205, 170));
        fill_rect(fb, fbW, fbH, sx + dir * 4, sy - 13 + step, 1, 7, C16(215, 225, 240));
    } else {
        fill_rect(fb, fbW, fbH, sx - 2, sy - 7 + step, 5, 6, team);
        fill_rect(fb, fbW, fbH, sx - 1, sy - 10 + step, 3, 3, C16(235, 205, 170));
        put_px(fb, fbW, fbH, sx + dir, sy - 9 + step, C16(40, 30, 25));
        if (u->type == UNIT_ARCHER || u->type == UNIT_SKIRMISHER) {
            put_px(fb, fbW, fbH, sx + dir * 3, sy - 7 + step, C16(180, 130, 60));
            put_px(fb, fbW, fbH, sx + dir * 3, sy - 5 + step, C16(180, 130, 60));
        } else if (u->type == UNIT_MILITIA || u->type == UNIT_SPEARMAN) {
            fill_rect(fb, fbW, fbH, sx + dir * 3, sy - 11 + step, 1, 7, C16(210, 220, 235));
        }
    }

    if (u->hp < u->maxHp) {
        int filled = (u->hp * 8) / u->maxHp;
        fill_rect(fb, fbW, fbH, sx - 4, sy - 17, 8, 2, C16(140, 20, 20));
        fill_rect(fb, fbW, fbH, sx - 4, sy - 17, filled, 2, C16(60, 235, 70));
    }
}

static void draw_res_amount_badge(u16 *fb, int fbW, int fbH, int sx, int sy, int amt, u16 col) {
    if (amt <= 0) return;
    char nbuf[12];
    snprintf(nbuf, sizeof(nbuf), "%d", amt);
    int lw = (int)strlen(nbuf) * 6 + 4;
    int lx = sx - (lw >> 1);
    int ly = sy - 15;
    if (lx < 1) lx = 1;
    if (lx + lw >= fbW) lx = fbW - lw - 1;
    if (ly < 1) ly = sy + 2;
    if (ly + 10 >= fbH) ly = fbH - 11;
    fill_rect(fb, fbW, fbH, lx, ly, lw, 9, C16(12, 18, 28));
    draw_rect(fb, fbW, fbH, lx, ly, lw, 9, col);
    draw_text(fb, fbW, fbH, lx + 2, ly + 1, nbuf, col);
}

static void draw_controls_overlay(u16 *fb, int fbW, int fbH) {
    int ox = (fbW - 216) >> 1;
    int oy = (fbH - 166) >> 1;
    fill_rect(fb, fbW, fbH, ox, oy, 216, 166, C16(12, 18, 30));
    draw_rect(fb, fbW, fbH, ox, oy, 216, 166, C16(235, 190, 72));
    draw_rect(fb, fbW, fbH, ox + 2, oy + 2, 212, 162, C16(75, 110, 165));
    draw_text(fb, fbW, fbH, ox + 46, oy + 7, "CONTROLES 3DS", C16(255, 224, 98));
    draw_text(fb, fbW, fbH, ox + 10, oy + 24, "CIRCLE PAD: MOVER CAMARA", C16(195, 228, 255));
    draw_text(fb, fbW, fbH, ox + 10, oy + 38, "L / R: ZOOM 70/100/150%", C16(255, 232, 130));
    draw_text(fb, fbW, fbH, ox + 10, oy + 52, "PAD/TACTIL: CURSOR / ARRASTR.", C16(195, 228, 255));
    draw_text(fb, fbW, fbH, ox + 10, oy + 66, "A: SELEC. (2X=GRUPO) / ORD.", C16(195, 228, 255));
    draw_text(fb, fbW, fbH, ox + 10, oy + 80, "B: CANCELAR / DESELECC.", C16(195, 228, 255));
    draw_text(fb, fbW, fbH, ox + 10, oy + 94, "Y: MENU ECON/MILITAR RAPIDO", C16(135, 248, 165));
    draw_text(fb, fbW, fbH, ox + 10, oy + 108, "X: CAMBIAR PANTALLA ARRIBA/AB.", C16(195, 228, 255));
    draw_text(fb, fbW, fbH, ox + 10, oy + 122, "SELECT: MENU DE OBRAS", C16(195, 228, 255));
    draw_text(fb, fbW, fbH, ox + 10, oy + 136, "START: PAUSA  TACTIL: HUD", C16(195, 228, 255));
    draw_text(fb, fbW, fbH, ox + 36, oy + 152, "A/B O TOCAR PARA VOLVER", C16(255, 205, 105));
}

static void draw_y_menu_overlay(const GameState *g, u16 *fb, int fbW, int fbH) {
    static const char *ECO_NAMES[ECO_COUNT] = {
        "MANUAL", "EQUILIBR.", "MAD/ORO 50", "COM/MAD",
        "COM/ORO", "PIE/ORO", "NAVAL", "SOLO COM.",
        "SOLO MAD.", "CONSTR."
    };
    int ox = (fbW - 208) >> 1;
    int oy = (fbH - 164) >> 1;
    fill_rect(fb, fbW, fbH, ox, oy, 208, 164, C16(14, 22, 36));
    draw_rect(fb, fbW, fbH, ox, oy, 208, 164, C16(110, 225, 145));
    draw_rect(fb, fbW, fbH, ox + 2, oy + 2, 204, 160, C16(58, 92, 138));
    draw_ui_icon(fb, fbW, fbH, ox + 12, oy + 6, 9, ICON_ECO);
    draw_text(fb, fbW, fbH, ox + 24, oy + 7, "OPCIONES RAPIDAS (Y)", C16(145, 250, 165));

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
        int ry = oy + 22 + r * 17;
        uint8_t sel = (g->yMenuSel == r);
        fill_rect(fb, fbW, fbH, ox + 8, ry, 192, 15, sel ? C16(42, 82, 118) : C16(22, 34, 52));
        draw_rect(fb, fbW, fbH, ox + 8, ry, 192, 15, sel ? C16(135, 250, 165) : C16(66, 94, 132));
        draw_ui_icon(fb, fbW, fbH, ox + 11, ry + 3, 8, rowIcons[r]);
        draw_text_max(fb, fbW, fbH, ox + 22, ry + 4, rows[r], 28, sel ? C16(255, 245, 170) : C16(205, 224, 242));
    }
    draw_text(fb, fbW, fbH, ox + 20, oy + 146, "PAD: CAMBIAR  B/Y: CERRAR", C16(165, 195, 225));
}

static void draw_pause_overlay(const GameState *g, u16 *fb, int fbW, int fbH) {
    if (g->controlsOpen) {
        draw_controls_overlay(fb, fbW, fbH);
        return;
    }
    int ox = (fbW - 184) >> 1;
    int oy = (fbH - 170) >> 1;
    fill_rect(fb, fbW, fbH, ox, oy, 184, 170, C16(14, 20, 32));
    draw_rect(fb, fbW, fbH, ox, oy, 184, 170, C16(230, 185, 70));
    draw_rect(fb, fbW, fbH, ox + 2, oy + 2, 180, 166, C16(85, 115, 160));
    draw_text(fb, fbW, fbH, ox + 58, oy + 7, "MENU PAUSA", C16(255, 220, 95));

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
        int y = oy + 22 + i * 18;
        uint8_t sel = (g->pauseSel == i);
        u16 bg = sel ? C16(42, 74, 118) : C16(22, 32, 48);
        u16 brd = sel ? C16(245, 205, 85) : C16(65, 88, 122);
        fill_rect(fb, fbW, fbH, ox + 10, y, 164, 15, bg);
        draw_rect(fb, fbW, fbH, ox + 10, y, 164, 15, brd);
        draw_text(fb, fbW, fbH, ox + 16, y + 4, items[i], sel ? C16(255, 245, 175) : C16(205, 220, 238));
    }
}

static void draw_btn(u16 *fb, int fbW, int fbH, int x, int y, int w, int h, const char *label, u16 bg, u16 brd) {
    fill_rect(fb, fbW, fbH, x, y, w, h, bg);
    draw_rect(fb, fbW, fbH, x, y, w, h, brd);
    if (w > 4 && h > 4) {
        fill_rect(fb, fbW, fbH, x + 1, y + 1, w - 2, 1, C16(215, 228, 245));
        fill_rect(fb, fbW, fbH, x + 1, y + 1, 1, h - 2, C16(215, 228, 245));
        fill_rect(fb, fbW, fbH, x + 1, y + h - 2, w - 2, 1, C16(12, 16, 26));
        fill_rect(fb, fbW, fbH, x + w - 2, y + 1, 1, h - 2, C16(12, 16, 26));
    }
    int maxChars = (w - 4) / 6;
    if (maxChars > 0) draw_text_max(fb, fbW, fbH, x + 4, y + ((h - 7) >> 1), label, maxChars, C16(245, 248, 255));
}

static void draw_icon_btn_2line(u16 *fb, int fbW, int fbH, int x, int y, int w, int h,
                                TexSlot tSlot, IconSlot iSlot,
                                const char *l1, const char *l2,
                                u16 bg, u16 brd, u16 c1, u16 c2) {
    fill_rect(fb, fbW, fbH, x, y, w, h, bg);
    draw_rect(fb, fbW, fbH, x, y, w, h, brd);
    if (w > 4 && h > 4) {
        fill_rect(fb, fbW, fbH, x + 1, y + 1, w - 2, 1, C16(200, 215, 238));
        fill_rect(fb, fbW, fbH, x + 1, y + h - 2, w - 2, 1, C16(12, 16, 26));
    }
    draw_slot_mini_icon(fb, fbW, fbH, x + 3, y + 3, 10, tSlot, iSlot);
    int maxC1 = (w - 16) / 6;
    if (maxC1 > 0 && l1 && l1[0]) draw_text_max(fb, fbW, fbH, x + 15, y + 3, l1, maxC1, c1);
    int maxC2 = (w - 6) / 6;
    if (maxC2 > 0 && l2 && l2[0]) draw_text_max(fb, fbW, fbH, x + 3, y + h - 10, l2, maxC2, c2);
}

void render_game_screen(const GameState *g, u16 *fb, int fbW, int fbH) {
    fill_screen_fast(fb, fbW, fbH, C16(10, 16, 24));

    int zNum = render_zoom_num(g);
    int halfTw = (12 * zNum + 5) / 10;
    int halfTh = (6 * zNum + 5) / 10;
    int camX = g->camX;
    int camY = g->camY;
    int halfW = fbW >> 1;
    int halfH = fbH >> 1;
    int wyMin = camY - ((halfH + 36) * 10) / zNum;
    int wyMax = camY + ((halfH + 36) * 10) / zNum;
    int wxMin = camX - ((halfW + 44) * 10) / zNum;
    int wxMax = camX + ((halfW + 44) * 10) / zNum;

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

        int baseSy = ((((sum * 6) - camY) * zNum) / 10) + halfH;
        if (baseSy < -32 || baseSy >= fbH + 32) continue;

        for (int tx = txMin; tx <= txMax; tx++) {
            int ty = sum - tx;
            uint8_t fog = g->fog[ty][tx];
            if (fog == 0) continue;

            int sx = (((((tx - ty) * 12) - camX) * zNum) / 10) + halfW;
            if (sx < -32 || sx >= fbW + 32) continue;

            uint8_t t = g->tiles[ty][tx];
            TexSlot tSlot = terrain_slot_for_tile(t, g->activeBiome);
            const IsoTileData *iso = textures_get_iso_tile(tSlot, halfTw, halfTh, fog);
            if (iso) {
                blit_iso_tile(fb, fbW, fbH, sx, baseSy, iso);
            } else {
                int checker = (tx + ty) & 1;
                u16 col = checker ? C16(74, 178, 56) : C16(64, 164, 48);
                u16 brd = C16(48, 136, 38);
                if (t == TILE_DIRT) {
                    col = C16(162, 128, 76); brd = C16(134, 104, 58);
                } else if (t == TILE_SAND) {
                    col = checker ? C16(234, 198, 108) : C16(222, 184, 96);
                    brd = C16(192, 156, 76);
                } else if (t == TILE_SNOW) {
                    col = checker ? C16(236, 246, 255) : C16(218, 234, 248);
                    brd = C16(176, 200, 226);
                } else if (t == TILE_ROCK) {
                    col = C16(120, 114, 108);
                    brd = C16(80, 76, 72);
                } else if (t == TILE_WATER) {
                    if (g->activeBiome == BIOME_SNOW) {
                        col = (waterTick + tx + ty) & 1 ? C16(52, 156, 236) : C16(68, 176, 250);
                        brd = C16(36, 122, 198);
                    } else {
                        col = (waterTick + tx + ty) & 1 ? C16(34, 132, 226) : C16(46, 152, 242);
                        brd = C16(24, 104, 188);
                    }
                }
                if (fog == 1) {
                    col = (u16)((col >> 1) & 0x7BEFu);
                    brd = (u16)((brd >> 1) & 0x7BEFu);
                }
                if (zNum == 10) draw_iso_diamond_fast(fb, fbW, fbH, sx, baseSy, col, brd);
                else draw_iso_diamond_zoom(fb, fbW, fbH, sx, baseSy, halfTw, halfTh, col, brd);
            }

            int groundY = baseSy + halfTh;
            if (t == TILE_FOREST) {
                const SDTexture *et = textures_get(TEX_ENV_TREE);
                if (et) blit_sd_texture_zoom(fb, fbW, fbH, et, sx, groundY, 0, 0, fog, zNum);
                else draw_tree(fb, fbW, fbH, sx, groundY, fog, g->activeBiome);
            } else if (t == TILE_ROCK) {
                const SDTexture *et = textures_get(TEX_ENV_ROCK);
                if (et) blit_sd_texture_zoom(fb, fbW, fbH, et, sx, groundY, 0, 0, fog, zNum);
                else {
                    u16 rk = fog == 2 ? C16(146, 140, 134) : C16(72, 68, 64);
                    u16 rkHi = fog == 2 ? ((g->activeBiome == BIOME_SNOW) ? C16(242, 248, 255) : C16(196, 190, 184)) : C16(100, 96, 94);
                    fill_rect(fb, fbW, fbH, sx - 6, baseSy - 2, 12, 8, rk);
                    fill_rect(fb, fbW, fbH, sx - 3, baseSy - 5, 6, 4, rkHi);
                }
            } else if (t == TILE_BERRY) {
                const SDTexture *et = textures_get(TEX_ENV_BERRY);
                if (et) blit_sd_texture_zoom(fb, fbW, fbH, et, sx, groundY, 0, 0, fog, zNum);
                else {
                    fill_rect(fb, fbW, fbH, sx - 4, baseSy + 2, 8, 5, fog == 2 ? C16(34, 166, 58) : C16(18, 84, 30));
                    put_px(fb, fbW, fbH, sx - 2, baseSy + 3, C16(248, 36, 72));
                    put_px(fb, fbW, fbH, sx + 1, baseSy + 4, C16(248, 36, 72));
                }
            } else if (t == TILE_GOLD) {
                const SDTexture *et = textures_get(TEX_ENV_GOLD);
                if (et) blit_sd_texture_zoom(fb, fbW, fbH, et, sx, groundY, 0, 0, fog, zNum);
                else {
                    fill_rect(fb, fbW, fbH, sx - 4, baseSy + 2, 8, 5, fog == 2 ? C16(255, 206, 28) : C16(128, 102, 18));
                    fill_rect(fb, fbW, fbH, sx - 2, baseSy + 1, 4, 2, C16(255, 248, 144));
                }
            } else if (t == TILE_STONE) {
                const SDTexture *et = textures_get(TEX_ENV_STONE);
                if (et) blit_sd_texture_zoom(fb, fbW, fbH, et, sx, groundY, 0, 0, fog, zNum);
                else {
                    fill_rect(fb, fbW, fbH, sx - 4, baseSy + 2, 8, 5, fog == 2 ? C16(174, 182, 194) : C16(88, 92, 98));
                    fill_rect(fb, fbW, fbH, sx - 2, baseSy + 1, 4, 2, C16(224, 232, 242));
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
        if (sx < -52 || sx >= fbW + 52 || sy < -52 || sy >= fbH + 52) continue;
        draw_building_sprite(fb, fbW, fbH, b, sx, sy, g->frameCount, zNum);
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
        if (sx < -32 || sx >= fbW + 32 || sy < -32 || sy >= fbH + 32) continue;
        draw_animal_sprite(fb, fbW, fbH, a, sx, sy, fog, zNum);
    }

    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *u = &g->units[i];
        if (!u->active) continue;
        if (u->state == USTATE_GARRISON && u->targetEntity >= 1000) continue;
        int ux = u->xFp >> FP_SHIFT, uy = u->yFp >> FP_SHIFT;
        if (u->owner != g->localFaction && g->fog[uy][ux] != 2) continue;
        int sx, sy;
        game_tile_to_screen(g, u->xFp, u->yFp, &sx, &sy);
        if (sx < -32 || sx >= fbW + 32 || sy < -32 || sy >= fbH + 32) continue;
        draw_unit_sprite(fb, fbW, fbH, u, sx, sy, zNum);
    }

    for (int i = 0; i < MAX_PROJ; i++) {
        const Projectile *p = &g->proj[i];
        if (!p->active) continue;
        int sx, sy;
        game_tile_to_screen(g, p->xFp, p->yFp, &sx, &sy);
        if (p->isStone) fill_rect(fb, fbW, fbH, sx - 1, sy - 6, 3, 3, C16(190, 195, 205));
        else fill_rect(fb, fbW, fbH, sx - 1, sy - 6, 2, 2, C16(255, 240, 130));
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
                        draw_res_amount_badge(fb, fbW, fbH, sx, sy, g->animals[aIdx].foodLeft, C16(255, 190, 130));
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
                    draw_res_amount_badge(fb, fbW, fbH, sx, sy, g->buildings[bIdx].foodLeft, C16(255, 224, 115));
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
                        u16 rc = (rt == TILE_GOLD) ? C16(255, 228, 72) :
                                 (rt == TILE_STONE ? C16(215, 224, 238) :
                                 (rt == TILE_BERRY ? C16(255, 130, 145) : C16(135, 245, 130)));
                        draw_res_amount_badge(fb, fbW, fbH, sx, sy, (int)g->resLeft[rty][rtx], rc);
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
                u16 rc = (rt == TILE_GOLD) ? C16(255, 228, 72) :
                         (rt == TILE_STONE ? C16(215, 224, 238) :
                         (rt == TILE_BERRY ? C16(255, 130, 145) : C16(135, 245, 130)));
                draw_res_amount_badge(fb, fbW, fbH, sx, sy, (int)g->resLeft[hty][htx], rc);
            }
        }
    }

    if (!g->paused && g->buildPlaceType >= 0 && g->buildPlaceType < BLD_TYPE_COUNT) {
        BuildingType bt = (BuildingType)g->buildPlaceType;
        int32_t txFp, tyFp;
        game_screen_to_tile(g, g->cursorX, g->cursorY, &txFp, &tyFp);
        int ptx = txFp >> FP_SHIFT, pty = tyFp >> FP_SHIFT;
        int sz = BLD_STATS[bt].size;
        uint8_t valid = game_can_place_building(g, bt, ptx, pty);
        u16 fillC = valid ? C16(40, 210, 85) : C16(215, 45, 45);
        u16 brdC  = valid ? C16(135, 255, 160) : C16(255, 120, 120);

        for (int dy = 0; dy < sz; dy++) {
            for (int dx = 0; dx < sz; dx++) {
                int sx, sy;
                game_tile_to_screen(g, (ptx + dx) * FP_ONE, (pty + dy) * FP_ONE, &sx, &sy);
                draw_iso_diamond_outline_zoom(fb, fbW, fbH, sx, sy, halfTw, halfTh, fillC, brdC);
            }
        }
        int csx, csy;
        game_tile_to_screen(g, ptx * FP_ONE + ((sz * FP_ONE) >> 1), pty * FP_ONE + ((sz * FP_ONE) >> 1), &csx, &csy);
        int gw = (sz * 12 * zNum) / 10, gh = (14 * zNum) / 10;
        draw_rect(fb, fbW, fbH, csx - (gw >> 1), csy - gh, gw, gh, brdC);

        char prevLbl[36];
        if (BLD_STATS[bt].costStone > 0) {
            snprintf(prevLbl, sizeof(prevLbl), "%s %dM %dP", BLD_STATS[bt].name, BLD_STATS[bt].costWood, BLD_STATS[bt].costStone);
        } else {
            snprintf(prevLbl, sizeof(prevLbl), "%s %dM", BLD_STATS[bt].name, BLD_STATS[bt].costWood);
        }
        int lw = (int)strlen(prevLbl) * 6 + 6;
        int lx = csx - (lw >> 1), ly = csy - gh - 14;
        if (lx < 2) lx = 2;
        if (lx + lw > fbW - 2) lx = fbW - 2 - lw;
        if (ly < 2) ly = csy + 6;
        fill_rect(fb, fbW, fbH, lx, ly, lw, 11, C16(12, 18, 28));
        draw_rect(fb, fbW, fbH, lx, ly, lw, 11, brdC);
        draw_text(fb, fbW, fbH, lx + 3, ly + 2, prevLbl, brdC);
    }

    if (g->pingTimer > 0) {
        int px, py;
        game_tile_to_screen(g, g->pingXFp, g->pingYFp, &px, &py);
        int rad = 2 + ((28 - g->pingTimer) >> 2);
        draw_rect(fb, fbW, fbH, px - rad, py - (rad >> 1), rad << 1, rad, C16(80, 255, 130));
    }

    int cx = g->cursorX, cy = g->cursorY;
    u16 curCol = g->buildPlaceType >= 0 ? C16(80, 255, 110) : C16(255, 240, 120);
    fill_rect(fb, fbW, fbH, cx - 5, cy, 4, 1, curCol);
    fill_rect(fb, fbW, fbH, cx + 2, cy, 4, 1, curCol);
    fill_rect(fb, fbW, fbH, cx, cy - 5, 1, 4, curCol);
    fill_rect(fb, fbW, fbH, cx, cy + 2, 1, 4, curCol);

    if (g->hoverMsg[0] && !g->gameOnBottom && g->buildPlaceType < 0 && !g->paused && !g->yMenuOpen) {
        int lw = (int)strlen(g->hoverMsg) * 6 + 6;
        int lx = cx - (lw >> 1), ly = cy - 18;
        if (lx < 2) lx = 2;
        if (lx + lw > fbW - 2) lx = fbW - 2 - lw;
        if (ly < 18) ly = cy + 8;
        fill_rect(fb, fbW, fbH, lx, ly, lw, 11, C16(14, 20, 30));
        draw_rect(fb, fbW, fbH, lx, ly, lw, 11, C16(110, 150, 200));
        draw_text(fb, fbW, fbH, lx + 3, ly + 2, g->hoverMsg, C16(245, 245, 255));
    }

    if (g->dragging) {
        int x0 = g->dragStartX < g->dragCurX ? g->dragStartX : g->dragCurX;
        int x1 = g->dragStartX > g->dragCurX ? g->dragStartX : g->dragCurX;
        int y0 = g->dragStartY < g->dragCurY ? g->dragStartY : g->dragCurY;
        int y1 = g->dragStartY > g->dragCurY ? g->dragStartY : g->dragCurY;
        draw_rect(fb, fbW, fbH, x0, y0, x1 - x0 + 1, y1 - y0 + 1, C16(80, 255, 120));
    }

    if (g->statusTimer > 0) {
        int sw = (int)strlen(g->statusMsg) * 6 + 8;
        fill_rect(fb, fbW, fbH, 4, 4, sw, 13, C16(15, 22, 34));
        draw_rect(fb, fbW, fbH, 4, 4, sw, 13, C16(210, 175, 75));
        draw_text(fb, fbW, fbH, 8, 7, g->statusMsg, C16(255, 240, 160));
    }

    if (g->yMenuOpen && g->gameOnBottom) draw_y_menu_overlay(g, fb, fbW, fbH);
    if (g->paused) draw_pause_overlay(g, fb, fbW, fbH);
    if (g->gameOver) {
        if (!g->spectateWorld) {
            int ox = (fbW - 188) >> 1, oy = (fbH - 84) >> 1;
            fill_rect(fb, fbW, fbH, ox, oy, 188, 84, C16(14, 20, 34));
            draw_rect(fb, fbW, fbH, ox, oy, 188, 84, g->playerWon ? C16(255, 210, 60) : C16(245, 58, 58));
            draw_rect(fb, fbW, fbH, ox + 2, oy + 2, 184, 80, C16(85, 115, 165));
            draw_text(fb, fbW, fbH, ox + 22, oy + 12, g->playerWon ? "!VICTORIA!" : "PERDISTE - CU DESTR.",
                      g->playerWon ? C16(255, 232, 95) : C16(255, 118, 118));
            draw_text(fb, fbW, fbH, ox + 24, oy + 26, "FIN DE LA PARTIDA", C16(205, 222, 242));
            draw_btn(fb, fbW, fbH, ox + 8, oy + 44, 82, 32, "VER MUNDO",
                     g->gameOverSel == 0 ? C16(42, 112, 72) : C16(28, 44, 68),
                     g->gameOverSel == 0 ? C16(125, 255, 165) : C16(95, 130, 180));
            draw_btn(fb, fbW, fbH, ox + 98, oy + 44, 82, 32, "AL MENU",
                     g->gameOverSel == 1 ? C16(118, 44, 48) : C16(28, 44, 68),
                     g->gameOverSel == 1 ? C16(255, 155, 155) : C16(95, 130, 180));
        } else {
            fill_rect(fb, fbW, fbH, 8, fbH - 18, fbW - 16, 14, C16(14, 22, 36));
            draw_rect(fb, fbW, fbH, 8, fbH - 18, fbW - 16, 14, C16(245, 200, 75));
            draw_text(fb, fbW, fbH, 16, fbH - 14, "MODO OBSERVAR - B/START: MENU", C16(255, 236, 125));
        }
    }
}

static u16 gMiniCache[72 * 72];
static int32_t gMiniCacheFrame = -999;

void render_invalidate_minimap(void) { gMiniCacheFrame = -999; }

static void refresh_minimap_cache(const GameState *g) {
    u16 bg16 = C16(8, 12, 18);
    for (int i = 0; i < 72 * 72; i++) gMiniCache[i] = bg16;

    for (int y = 0; y < MAP_SIZE; y++) {
        int py = (y * 72) >> 6;
        u16 *row = &gMiniCache[py * 72];
        for (int x = 0; x < MAP_SIZE; x++) {
            if (g->fog[y][x] == 0) continue;
            uint8_t t = g->tiles[y][x];
            u16 mc = C16(62, 152, 48);
            if (t == TILE_WATER) mc = C16(34, 128, 224);
            else if (t == TILE_SAND) mc = C16(226, 188, 98);
            else if (t == TILE_SNOW) mc = C16(232, 244, 255);
            else if (t == TILE_ROCK) mc = C16(120, 114, 108);
            else if (t == TILE_FOREST) mc = (g->activeBiome == BIOME_SNOW) ? C16(34, 122, 98) : C16(24, 104, 32);
            else if (t == TILE_GOLD) mc = C16(255, 206, 28);
            else if (t == TILE_STONE) mc = C16(172, 180, 192);
            row[(x * 72) >> 6] = mc;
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
    u16 useBg = locked ? C16(26, 30, 38) : bg;
    u16 useBrd = locked ? C16(135, 84, 72) : brd;
    u16 c1 = locked ? C16(165, 160, 155) : C16(245, 248, 255);
    u16 c2 = locked ? C16(248, 128, 112) : C16(255, 224, 128);
    draw_icon_btn_2line(fb, DS_W, DS_H, x, y, w, h, (TexSlot)(TEX_UNIT_VILLAGER + ut), ICON_ATK,
                        label, cost, useBg, useBrd, c1, c2);
}

void render_hud_screen(const GameState *g, u16 *fb) {
    fill_screen_fast(fb, DS_W, DS_H, C16(14, 20, 30));

    fill_rect(fb, DS_W, DS_H, 0, 0, DS_W, 17, C16(24, 34, 50));
    fill_rect(fb, DS_W, DS_H, 0, 16, DS_W, 1, C16(215, 172, 74));
    fill_rect(fb, DS_W, DS_H, 0, 17, DS_W, 1, C16(12, 16, 24));
    char buf[48];
    const FactionState *f = &g->factions[g->localFaction];

    draw_ui_icon(fb, DS_W, DS_H, 2, 4, 8, ICON_WOOD);
    snprintf(buf, sizeof(buf), "%d", f->wood);
    draw_text(fb, DS_W, DS_H, 11, 5, buf, C16(235, 195, 135));

    draw_ui_icon(fb, DS_W, DS_H, 47, 4, 8, ICON_FOOD);
    snprintf(buf, sizeof(buf), "%d", f->food);
    draw_text(fb, DS_W, DS_H, 56, 5, buf, C16(255, 160, 160));

    draw_ui_icon(fb, DS_W, DS_H, 93, 4, 8, ICON_GOLD);
    snprintf(buf, sizeof(buf), "%d", f->gold);
    draw_text(fb, DS_W, DS_H, 102, 5, buf, C16(255, 225, 95));

    draw_ui_icon(fb, DS_W, DS_H, 139, 4, 8, ICON_STONE);
    snprintf(buf, sizeof(buf), "%d", f->stone);
    draw_text(fb, DS_W, DS_H, 148, 5, buf, C16(195, 208, 224));

    draw_ui_icon(fb, DS_W, DS_H, 195, 4, 8, ICON_POP);
    snprintf(buf, sizeof(buf), "%d/%d", f->pop, f->popCap);
    draw_text(fb, DS_W, DS_H, 204, 5, buf, C16(140, 235, 160));

    draw_rect(fb, DS_W, DS_H, 2, 18, 76, 76, C16(72, 90, 120));
    draw_rect(fb, DS_W, DS_H, 3, 19, 74, 74, C16(215, 172, 74));
    if (g->frameCount < gMiniCacheFrame || (g->frameCount - gMiniCacheFrame) >= 12) refresh_minimap_cache(g);
    for (int py = 0; py < 72; py++) {
        memcpy(&fb[(20 + py) * DS_W + 4], &gMiniCache[py * 72], 72 * sizeof(u16));
    }

    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (!g->buildings[i].active) continue;
        if (g->buildings[i].owner != g->localFaction && g->fog[g->buildings[i].ty][g->buildings[i].tx] == 0) continue;
        int px = 4 + ((g->buildings[i].tx * 72) >> 6);
        int py = 20 + ((g->buildings[i].ty * 72) >> 6);
        fill_rect(fb, DS_W, DS_H, px, py, 2, 2, faction_color(g->buildings[i].owner));
    }
    for (int i = 0; i < MAX_UNITS; i++) {
        if (!g->units[i].active) continue;
        if (g->units[i].state == USTATE_GARRISON && g->units[i].targetEntity >= 1000) continue;
        int ux = g->units[i].xFp >> FP_SHIFT, uy = g->units[i].yFp >> FP_SHIFT;
        if (g->units[i].owner != g->localFaction && g->fog[uy][ux] != 2) continue;
        int px = 4 + ((ux * 72) >> 6);
        int py = 20 + ((uy * 72) >> 6);
        put_px(fb, DS_W, DS_H, px, py, faction_color(g->units[i].owner));
    }

    {
        int32_t camTxFp, camTyFp;
        game_screen_to_tile(g, game_view_w(g) >> 1, game_view_h(g) >> 1, &camTxFp, &camTyFp);
        int cx = 4 + (((camTxFp >> FP_SHIFT) * 72) >> 6) - 8;
        int cy = 20 + (((camTyFp >> FP_SHIFT) * 72) >> 6) - 6;
        if (cx < 4) cx = 4;
        if (cx > 4 + 72 - 16) cx = 4 + 72 - 16;
        if (cy < 20) cy = 20;
        if (cy > 20 + 72 - 12) cy = 20 + 72 - 12;
        draw_rect(fb, DS_W, DS_H, cx, cy, 16, 12, C16(255, 255, 255));
    }

    const char *ageNames[4] = {"ALTA EDAD", "FEUDAL", "CASTILLOS", "IMPERIAL"};
    fill_rect(fb, DS_W, DS_H, 2, 95, 76, 65, C16(20, 28, 42));
    draw_rect(fb, DS_W, DS_H, 2, 95, 76, 65, C16(56, 74, 102));
    draw_text_max(fb, DS_W, DS_H, 5, 98, CIV_DEFS[f->civ].name, 11, C16(110, 195, 255));
    draw_ui_icon(fb, DS_W, DS_H, 5, 108, 7, ICON_AGE);
    draw_text_max(fb, DS_W, DS_H, 14, 108, ageNames[f->age], 10, C16(245, 205, 90));
    snprintf(buf, sizeof(buf), "B:%d A+%d/%d", f->kills, f->atkUpgrade, f->armUpgrade);
    draw_text_max(fb, DS_W, DS_H, 5, 119, buf, 12, C16(210, 220, 230));
    draw_ui_icon(fb, DS_W, DS_H, 5, 129, 7, ICON_ZOOM);
    snprintf(buf, sizeof(buf), "%s T:%d",
             g->zoomLevel == 0 ? "70%" : (g->zoomLevel == 2 ? "150%" : "100%"),
             textures_loaded_count());
    draw_text_max(fb, DS_W, DS_H, 14, 130, buf, 10, C16(150, 238, 195));
    draw_text(fb, DS_W, DS_H, 5, 140,
              g->lan.state == LAN_PLAYING ? "LAN OK" : (g->isNew3ds ? "N3DS OK" : "3DS OK"),
              C16(155, 188, 232));
    draw_text(fb, DS_W, DS_H, 5, 150, "START:PAUS", C16(245, 205, 95));

    fill_rect(fb, DS_W, DS_H, 82, 19, 170, 141, C16(20, 30, 48));
    draw_rect(fb, DS_W, DS_H, 82, 19, 170, 141, C16(78, 108, 154));
    if (g->buildMenuOpen) {
        draw_ui_icon(fb, DS_W, DS_H, 86, 20, 8, ICON_BUILD);
        snprintf(buf, sizeof(buf), "OBRAS P.%d/3:", (g->buildPage % 3) + 1);
        draw_text(fb, DS_W, DS_H, 96, 21, buf, C16(255, 218, 92));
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
            draw_icon_btn_2line(fb, DS_W, DS_H, bx, by, 78, 26, (TexSlot)(TEX_BLD_TC + b), ICON_BUILD,
                                BLD_STATS[b].name, cBuf,
                                locked ? C16(28, 32, 42) : C16(44, 66, 98),
                                locked ? C16(138, 86, 72) : C16(120, 165, 222),
                                locked ? C16(170, 165, 160) : C16(245, 248, 255),
                                locked ? C16(248, 128, 112) : C16(255, 220, 115));
        }
        draw_btn(fb, DS_W, DS_H, 86 + 82, 30 + 3 * 30, 78, 26,
                 g->buildPage == 2 ? "< VOLV" : "MAS >",
                 C16(58, 78, 114), C16(150, 195, 245));
    } else if (g->selectedBuilding >= 0 && g->buildings[g->selectedBuilding].active) {
        const Building *sb = &g->buildings[g->selectedBuilding];
        draw_slot_mini_icon(fb, DS_W, DS_H, 86, 21, 9, (TexSlot)(TEX_BLD_TC + sb->type), ICON_TC);
        draw_text(fb, DS_W, DS_H, 98, 22, BLD_STATS[sb->type].name, C16(255, 230, 120));
        int infoY = 66;
        if (sb->type == BLD_TC) {
            draw_unit_prod_btn(fb, f, 86, 32, 78, 26, "ALDEANO", UNIT_VILLAGER, C16(36, 74, 52), C16(80, 190, 120));
            if (f->age >= AGE_IMPERIAL) {
                draw_icon_btn_2line(fb, DS_W, DS_H, 168, 32, 78, 26, TEX_BLD_TC, ICON_AGE,
                                    "EDAD MAX", "IMPERIAL", C16(44, 56, 44), C16(135, 225, 145),
                                    C16(220, 250, 220), C16(150, 235, 160));
            } else {
                int fN = 0, gN = 0, hB = 0, nB = 0;
                uint8_t okAge = game_can_advance_age(g, g->localFaction, &fN, &gN, &hB, &nB);
                char ageTop[16], ageCost[20];
                snprintf(ageTop, sizeof(ageTop), "EDAD %d/%d", hB, nB);
                if (gN > 0) snprintf(ageCost, sizeof(ageCost), "%dC %dO", fN, gN);
                else snprintf(ageCost, sizeof(ageCost), "%dC", fN);
                draw_icon_btn_2line(fb, DS_W, DS_H, 168, 32, 78, 26, TEX_BLD_CASTLE, ICON_AGE,
                                    ageTop, ageCost,
                                    okAge ? C16(74, 56, 36) : C16(38, 34, 34),
                                    okAge ? C16(210, 165, 80) : C16(155, 86, 72),
                                    C16(255, 236, 155),
                                    okAge ? C16(255, 220, 115) : C16(250, 130, 115));
            }
            draw_icon_btn_2line(fb, DS_W, DS_H, 86, 62, 78, 26, TEX_BLD_TOWER, ICON_BELL,
                                sb->garrisonCount > 0 ? "SALIR" : "CAMPANA",
                                sb->garrisonCount > 0 ? "ALDEANOS" : "REFUGIO",
                                sb->garrisonCount > 0 ? C16(38, 92, 118) : C16(112, 76, 32), C16(235, 195, 90),
                                C16(245, 248, 255), C16(225, 210, 145));
            draw_icon_btn_2line(fb, DS_W, DS_H, 168, 62, 78, 26, TEX_BLD_CASTLE, ICON_EMERGENCY,
                                "EMERG.", "MILICIA", C16(128, 38, 38), C16(248, 115, 115),
                                C16(255, 235, 235), C16(255, 175, 175));
            snprintf(buf, sizeof(buf), "HP:%d/%d G:%d/50", sb->hp, sb->maxHp, sb->garrisonCount);
            infoY = 92;
        } else {
            if (sb->type == BLD_BARRACKS) {
                draw_unit_prod_btn(fb, f, 86, 32, 78, 28, "MILICIA", UNIT_MILITIA, C16(74, 42, 42), C16(200, 95, 95));
                draw_unit_prod_btn(fb, f, 168, 32, 78, 28, "LANCERO", UNIT_SPEARMAN, C16(74, 52, 42), C16(200, 125, 95));
            } else if (sb->type == BLD_RANGE) {
                draw_unit_prod_btn(fb, f, 86, 32, 78, 28, "ARQUERO", UNIT_ARCHER, C16(42, 68, 42), C16(100, 190, 100));
                draw_unit_prod_btn(fb, f, 168, 32, 78, 28, "GUERRILL", UNIT_SKIRMISHER, C16(42, 68, 56), C16(100, 190, 150));
            } else if (sb->type == BLD_STABLE) {
                draw_unit_prod_btn(fb, f, 86, 32, 78, 28, "EXPLOR.", UNIT_SCOUT, C16(46, 70, 56), C16(120, 210, 145));
                draw_unit_prod_btn(fb, f, 168, 32, 78, 28, "CABALL.", UNIT_KNIGHT, C16(42, 54, 86), C16(105, 145, 225));
            } else if (sb->type == BLD_SIEGE) {
                draw_unit_prod_btn(fb, f, 86, 32, 78, 28, "ARIETE", UNIT_RAM, C16(74, 56, 38), C16(195, 145, 85));
                draw_unit_prod_btn(fb, f, 168, 32, 78, 28, "MANGONEL", UNIT_MANGONEL, C16(84, 60, 38), C16(215, 155, 85));
            } else if (sb->type == BLD_DOCK) {
                draw_unit_prod_btn(fb, f, 86, 32, 78, 28, "PESQUERO", UNIT_FISHING, C16(34, 68, 96), C16(90, 175, 230));
                draw_unit_prod_btn(fb, f, 168, 32, 78, 28, "GALERA", UNIT_GALLEY, C16(34, 56, 106), C16(90, 145, 240));
            } else if (sb->type == BLD_CASTLE) {
                draw_unit_prod_btn(fb, f, 86, 32, 78, 28, CIV_DEFS[f->civ].uniqueName, UNIT_UNIQUE, C16(86, 52, 92), C16(215, 130, 230));
            } else if (sb->type == BLD_BLACKSMITH) {
                uint8_t atkMax = (f->atkUpgrade >= 3);
                uint8_t armMax = (f->armUpgrade >= 3);
                uint8_t atkLock = (!atkMax && f->atkUpgrade >= (int)f->age);
                uint8_t armLock = (!armMax && f->armUpgrade >= (int)f->age);
                draw_icon_btn_2line(fb, DS_W, DS_H, 86, 32, 78, 28, TEX_BLD_BLACKSMITH, ICON_ATK,
                                    atkMax ? "ATQ MAX" : "+1 ATAQ",
                                    atkMax ? "NV 3/3" : (atkLock ? "SUBE EDAD" : "150C 100O"),
                                    atkLock ? C16(34, 34, 42) : C16(74, 46, 42),
                                    atkLock ? C16(140, 86, 74) : C16(210, 115, 95),
                                    C16(255, 236, 220), atkLock ? C16(250, 130, 115) : C16(255, 220, 115));
                draw_icon_btn_2line(fb, DS_W, DS_H, 168, 32, 78, 28, TEX_BLD_BLACKSMITH, ICON_ARM,
                                    armMax ? "ARM MAX" : "+1 ARMA",
                                    armMax ? "NV 3/3" : (armLock ? "SUBE EDAD" : "150C 100O"),
                                    armLock ? C16(34, 34, 42) : C16(46, 56, 78),
                                    armLock ? C16(140, 86, 74) : C16(125, 160, 215),
                                    C16(225, 236, 255), armLock ? C16(250, 130, 115) : C16(255, 220, 115));
            }
            if (sb->type == BLD_FARM && sb->built) {
                snprintf(buf, sizeof(buf), "COM:%d HP:%d/%d", sb->foodLeft, sb->hp, sb->maxHp);
            } else {
                snprintf(buf, sizeof(buf), "HP:%d/%d", sb->hp, sb->maxHp);
            }
        }
        draw_text(fb, DS_W, DS_H, 86, infoY, buf, C16(150, 230, 160));
        if (sb->queueType >= 0) {
            snprintf(buf, sizeof(buf), "COLA:%d", sb->queueTimer / 6);
            draw_text(fb, DS_W, DS_H, 86, infoY + 13, buf, C16(140, 240, 180));
            fill_rect(fb, DS_W, DS_H, 86, infoY + 24, 160, 8, C16(14, 20, 30));
            draw_rect(fb, DS_W, DS_H, 86, infoY + 24, 160, 8, C16(100, 160, 210));
            int pct = 158 - (sb->queueTimer > 200 ? 150 : (sb->queueTimer * 158) / 260);
            if (pct < 8) pct = 8;
            if (pct > 158) pct = 158;
            fill_rect(fb, DS_W, DS_H, 87, infoY + 25, pct, 6, C16(70, 210, 130));
        }
    } else {
        int selCnt = 0, firstU = -1;
        for (int i = 0; i < MAX_UNITS; i++) {
            if (g->units[i].active && g->units[i].selected) {
                selCnt++;
                if (firstU < 0) firstU = i;
            }
        }
        if (firstU >= 0) {
            draw_slot_mini_icon(fb, DS_W, DS_H, 86, 22, 9, (TexSlot)(TEX_UNIT_VILLAGER + g->units[firstU].type), ICON_POP);
        } else {
            draw_ui_icon(fb, DS_W, DS_H, 86, 22, 9, ICON_POP);
        }
        snprintf(buf, sizeof(buf), "SEL:%d %s", selCnt,
                 firstU >= 0 ? UNIT_STATS[g->units[firstU].type].name : "");
        draw_text_max(fb, DS_W, DS_H, 97, 23, buf, 24, C16(210, 230, 250));
        if (firstU >= 0) {
            const Unit *su = &g->units[firstU];
            snprintf(buf, sizeof(buf), "HP %d/%d", su->hp, su->maxHp);
            draw_text(fb, DS_W, DS_H, 86, 33, buf, C16(125, 240, 145));
        }
        fill_rect(fb, DS_W, DS_H, 86, 44, 160, 26, g->touchActionMode ? C16(120, 38, 38) : C16(38, 72, 118));
        draw_rect(fb, DS_W, DS_H, 86, 44, 160, 26, C16(205, 215, 235));
        draw_ui_icon(fb, DS_W, DS_H, 92, 52, 10, g->touchActionMode ? ICON_ATK_MODE : ICON_SMART_MODE);
        draw_text(fb, DS_W, DS_H, 106, 54, g->touchActionMode ? "MODO: ATACAR" : "MODO: INTELIG.", C16(245, 248, 255));

        draw_text(fb, DS_W, DS_H, 86, 76, "A: SEL.(2X=GRUPO)/ORD", C16(175, 190, 210));
        draw_text(fb, DS_W, DS_H, 86, 89, "Y: ECON/MIL  L/R: ZOOM", C16(135, 245, 165));
        snprintf(buf, sizeof(buf), "POST:%s  AF:%s",
                 g->milStance == STANCE_CHILL ? "CHIL" : "AGRES",
                 g->autoFarms ? "SI" : "NO");
        draw_text(fb, DS_W, DS_H, 86, 102, buf, C16(135, 220, 255));
        snprintf(buf, sizeof(buf), "MUS: %s", music_status_label());
        draw_text(fb, DS_W, DS_H, 86, 117, buf, C16(160, 225, 175));
    }

    fill_rect(fb, DS_W, DS_H, 2, 164, 44, 24, C16(45, 58, 76)); draw_rect(fb, DS_W, DS_H, 2, 164, 44, 24, C16(130, 165, 210));
    draw_ui_icon(fb, DS_W, DS_H, 4, 171, 9, ICON_IDLE_VIL); draw_text(fb, DS_W, DS_H, 15, 172, "ALD?", C16(245, 248, 255));

    fill_rect(fb, DS_W, DS_H, 48, 164, 44, 24, C16(45, 58, 76)); draw_rect(fb, DS_W, DS_H, 48, 164, 44, 24, C16(130, 165, 210));
    draw_ui_icon(fb, DS_W, DS_H, 51, 171, 9, ICON_TC); draw_text(fb, DS_W, DS_H, 63, 172, "CU", C16(245, 248, 255));

    fill_rect(fb, DS_W, DS_H, 94, 164, 48, 24, C16(68, 56, 36)); draw_rect(fb, DS_W, DS_H, 94, 164, 48, 24, C16(215, 175, 90));
    draw_ui_icon(fb, DS_W, DS_H, 96, 171, 9, ICON_BUILD); draw_text(fb, DS_W, DS_H, 107, 172, "OBRA", C16(255, 236, 160));

    fill_rect(fb, DS_W, DS_H, 144, 164, 56, 24, C16(36, 92, 60)); draw_rect(fb, DS_W, DS_H, 144, 164, 56, 24, C16(125, 245, 165));
    draw_ui_icon(fb, DS_W, DS_H, 146, 171, 9, ICON_ECO); draw_text(fb, DS_W, DS_H, 157, 172, "Y:ECO", C16(235, 255, 240));

    fill_rect(fb, DS_W, DS_H, 202, 164, 52, 24, C16(34, 72, 124)); draw_rect(fb, DS_W, DS_H, 202, 164, 52, 24, C16(105, 185, 255));
    draw_ui_icon(fb, DS_W, DS_H, 204, 171, 9, ICON_SCREEN); draw_text(fb, DS_W, DS_H, 215, 172, "X:PAN", C16(235, 248, 255));

    if (g->statusTimer > 0 && g->statusMsg[0] && !g->paused) {
        fill_rect(fb, DS_W, DS_H, 84, 144, 166, 13, C16(14, 28, 44));
        draw_rect(fb, DS_W, DS_H, 84, 144, 166, 13, C16(215, 172, 74));
        draw_text_max(fb, DS_W, DS_H, 88, 147, g->statusMsg, 26, C16(255, 235, 130));
    }

    if (g->yMenuOpen && !g->gameOnBottom) draw_y_menu_overlay(g, fb, DS_W, DS_H);
    if (g->paused) draw_pause_overlay(g, fb, DS_W, DS_H);
    if (g->gameOver && !g->gameOnBottom) {
        if (!g->spectateWorld) {
            fill_rect(fb, DS_W, DS_H, 34, 66, 188, 84, C16(14, 20, 34));
            draw_rect(fb, DS_W, DS_H, 34, 66, 188, 84, g->playerWon ? C16(255, 210, 60) : C16(245, 58, 58));
            draw_text(fb, DS_W, DS_H, 56, 78, g->playerWon ? "!VICTORIA!" : "PERDISTE - CU DESTR.",
                      g->playerWon ? C16(255, 232, 95) : C16(255, 118, 118));
            draw_btn(fb, DS_W, DS_H, 42, 110, 82, 32, "VER MUNDO",
                     g->gameOverSel == 0 ? C16(42, 112, 72) : C16(28, 44, 68),
                     g->gameOverSel == 0 ? C16(125, 255, 165) : C16(95, 130, 180));
            draw_btn(fb, DS_W, DS_H, 132, 110, 82, 32, "AL MENU",
                     g->gameOverSel == 1 ? C16(118, 44, 48) : C16(28, 44, 68),
                     g->gameOverSel == 1 ? C16(255, 155, 155) : C16(95, 130, 180));
        } else {
            draw_btn(fb, DS_W, DS_H, 2, 164, 252, 24, "MODO OBSERVAR - B/TOCAR: MENU",
                     C16(32, 48, 74), C16(245, 200, 75));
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
    u16 gold = pulse ? C16(255, 224, 90) : C16(235, 190, 62);
    fill_rect(fb, DS_W, DS_H, cx - 22, cy - 22, 44, 44, C16(24, 38, 68));
    draw_rect(fb, DS_W, DS_H, cx - 22, cy - 22, 44, 44, gold);
    draw_rect(fb, DS_W, DS_H, cx - 20, cy - 20, 40, 40, C16(125, 42, 44));
    fill_rect(fb, DS_W, DS_H, cx - 14, cy - 4, 28, 4, gold);
    fill_rect(fb, DS_W, DS_H, cx - 2, cy - 16, 4, 30, C16(225, 236, 250));
    fill_rect(fb, DS_W, DS_H, cx - 8, cy - 10, 16, 3, gold);
    fill_rect(fb, DS_W, DS_H, cx - 6, cy + 4, 12, 10, C16(212, 168, 62));
}

void render_menu_top(const GameState *g, u16 *fb) {
    fill_screen_fast(fb, DS_W, DS_H, C16(10, 16, 30));
    draw_rect(fb, DS_W, DS_H, 4, 4, DS_W - 8, DS_H - 8, C16(238, 192, 68));
    draw_rect(fb, DS_W, DS_H, 7, 7, DS_W - 14, DS_H - 14, C16(64, 96, 148));

    if (g->screen == SCREEN_INTRO) {
        int bar = (g->introTimer * 180) / 150;
        if (bar > 180) bar = 180;
        draw_royal_crest(fb, 128, 72, (g->frameCount >> 4) & 1);
        draw_text(fb, DS_W, DS_H, 66, 110, "EMPIRES CHRONICLE", C16(255, 224, 96));
        draw_text(fb, DS_W, DS_H, 70, 126, "EDICION NINTENDO 3DS", C16(150, 210, 255));
        fill_rect(fb, DS_W, DS_H, 38, 152, 180, 8, C16(18, 26, 46));
        draw_rect(fb, DS_W, DS_H, 38, 152, 180, 8, C16(215, 172, 74));
        fill_rect(fb, DS_W, DS_H, 40, 154, bar, 4, C16(80, 225, 130));
        return;
    }

    if (g->screen == SCREEN_TITLE) {
        fill_rect(fb, DS_W, DS_H, 12, 12, DS_W - 24, 34, C16(24, 38, 68));
        draw_rect(fb, DS_W, DS_H, 12, 12, DS_W - 24, 34, C16(238, 192, 68));
        draw_text(fb, DS_W, DS_H, 78, 20, "EMPIRES 3DS", C16(255, 228, 105));
        draw_text(fb, DS_W, DS_H, 62, 32, "EDICION DEFINITIVA", C16(145, 215, 255));
        draw_royal_crest(fb, 128, 92, (g->frameCount >> 4) & 1);
        if ((g->frameCount >> 4) & 1) {
            draw_text(fb, DS_W, DS_H, 44, 136, "TOCA LA PANTALLA TACTIL", C16(255, 240, 140));
        }
        draw_text(fb, DS_W, DS_H, 64, 150, "O PULSA A / START", C16(175, 205, 235));
        char info[42];
        snprintf(info, sizeof(info), "%s SD:OK T:%d I:%d",
                 g->isNew3ds ? "N3DS" : "O3DS",
                 textures_loaded_count(), icons_loaded_count());
        draw_text(fb, DS_W, DS_H, 38, 170, info, C16(135, 225, 180));
        return;
    }

    fill_rect(fb, DS_W, DS_H, 8, 8, DS_W - 16, 20, C16(26, 42, 74));
    draw_text(fb, DS_W, DS_H, 14, 14, "EMPIRES 3DS", C16(255, 224, 96));
    char hwbuf[32];
    snprintf(hwbuf, sizeof(hwbuf), "TEX:%d/%d %s",
             textures_loaded_count(), TEX_SLOT_COUNT, music_status_label());
    draw_text(fb, DS_W, DS_H, 100, 14, hwbuf, C16(140, 228, 185));

    if (g->lan.state != LAN_NONE) {
        fill_rect(fb, DS_W, DS_H, 16, 42, 224, 124, C16(18, 28, 48));
        draw_rect(fb, DS_W, DS_H, 16, 42, 224, 124, C16(80, 180, 245));
        draw_text(fb, DS_W, DS_H, 24, 52,
                  g->lan.isHost ? "SALA WIFI CROSS-PLAY (HOST)" : "BUSCAR SALA (DS/3DS/VITA)",
                  C16(255, 232, 110));
        draw_text(fb, DS_W, DS_H, 24, 72, g->lan.statusText, C16(120, 245, 165));
        if (g->lan.myIpStr[0]) {
            char ipb[40];
            snprintf(ipb, sizeof(ipb), "RED: %s", g->lan.myIpStr);
            draw_text(fb, DS_W, DS_H, 24, 92, ipb, C16(200, 225, 245));
        }
        if (g->lan.peerFound) {
            char pb[40];
            snprintf(pb, sizeof(pb), "RIVAL: %s (%s)", g->lan.peerIpStr, CIV_DEFS[g->lan.peerCiv % CIV_COUNT].name);
            draw_text(fb, DS_W, DS_H, 24, 110, pb, C16(250, 208, 105));
        }
        draw_text(fb, DS_W, DS_H, 24, 138, "B: VOLVER  START/A: IR", C16(240, 160, 160));
        return;
    }

    const CivDef *c = &CIV_DEFS[g->menuCiv];
    fill_rect(fb, DS_W, DS_H, 12, 34, 232, 54, C16(20, 32, 54));
    draw_rect(fb, DS_W, DS_H, 12, 34, 232, 54, C16(95, 152, 225));
    draw_text(fb, DS_W, DS_H, 18, 39, "PAIS:", C16(160, 192, 220));
    draw_text(fb, DS_W, DS_H, 54, 39, c->name, C16(255, 236, 130));
    draw_text(fb, DS_W, DS_H, 18, 52, "BONO:", C16(160, 192, 220));
    draw_text(fb, DS_W, DS_H, 54, 52, c->bonusShort, C16(120, 245, 155));
    draw_text(fb, DS_W, DS_H, 18, 65, "UNICA:", C16(160, 192, 220));
    draw_text(fb, DS_W, DS_H, 60, 65, c->uniqueName, C16(235, 155, 255));
    char aiLine[40];
    snprintf(aiLine, sizeof(aiLine), "IA1:%-8.8s IA2:%-8.8s",
             CIV_DEFS[g->aiCiv[1] % CIV_COUNT].name, CIV_DEFS[g->aiCiv[2] % CIV_COUNT].name);
    draw_text(fb, DS_W, DS_H, 18, 76, aiLine, C16(180, 205, 235));

    fill_rect(fb, DS_W, DS_H, 12, 92, 232, 46, C16(22, 38, 60));
    draw_rect(fb, DS_W, DS_H, 12, 92, 232, 46, C16(215, 172, 74));
    char mapLine[40];
    if (g->menuMap == MAP_SEED) {
        snprintf(mapLine, sizeof(mapLine), "MAPA: SEMILLA (%s)", BIOME_NAMES[g->menuBiome % BIOME_COUNT]);
    } else {
        snprintf(mapLine, sizeof(mapLine), "MAPA: %s", MAP_NAMES[g->menuMap % MAP_COUNT]);
    }
    draw_text(fb, DS_W, DS_H, 18, 97, mapLine, C16(255, 232, 125));
    char cfgLine[40];
    snprintf(cfgLine, sizeof(cfgLine), "RIVALES:%d  %s", g->rivalCount, DIFF_NAMES[g->difficulty % DIFF_COUNT]);
    draw_text(fb, DS_W, DS_H, 18, 110, cfgLine, C16(140, 235, 175));
    char netLine[40];
    snprintf(netLine, sizeof(netLine), "ONLINE WIFI:%s %s",
             g->onlineEnabled ? "SI" : "NO",
             g->onlineEnabled ? (g->onlineHostMode ? "HOST" : "UNIRSE") : "LOCAL");
    draw_text(fb, DS_W, DS_H, 18, 123, netLine, C16(145, 215, 255));

    fill_rect(fb, DS_W, DS_H, 12, 144, 232, 34, C16(18, 28, 46));
    draw_rect(fb, DS_W, DS_H, 12, 144, 232, 34, C16(64, 96, 142));
    if (g->statusTimer > 0 && g->statusMsg[0]) {
        draw_text(fb, DS_W, DS_H, 18, 157, g->statusMsg, C16(255, 236, 120));
    } else {
        draw_text(fb, DS_W, DS_H, 18, 150, "TOCA UNA PESTANA O USA PAD", C16(205, 220, 240));
        draw_text(fb, DS_W, DS_H, 18, 163, "X:PANTALLA  START:EMPEZAR", C16(145, 220, 255));
    }
}

void render_menu_bottom(const GameState *g, u16 *fb) {
    fill_screen_fast(fb, DS_W, DS_H, C16(14, 22, 38));
    draw_rect(fb, DS_W, DS_H, 4, 4, DS_W - 8, DS_H - 8, C16(225, 180, 68));

    if (g->screen == SCREEN_INTRO) {
        draw_text(fb, DS_W, DS_H, 84, 90, "CARGANDO...", C16(220, 230, 248));
        return;
    }

    if (g->screen == SCREEN_TITLE) {
        fill_rect(fb, DS_W, DS_H, 16, 20, 224, 152, C16(20, 32, 54));
        draw_rect(fb, DS_W, DS_H, 16, 20, 224, 152, C16(88, 132, 198));
        draw_royal_crest(fb, 128, 66, (g->frameCount >> 4) & 1);
        draw_btn(fb, DS_W, DS_H, 28, 114, 200, 40, "  TOCA PARA EMPEZAR",
                 C16(36, 124, 68), C16(255, 218, 86));
        return;
    }

    if (g->lan.state != LAN_NONE) {
        fill_rect(fb, DS_W, DS_H, 14, 22, 228, 110, C16(20, 32, 54));
        draw_rect(fb, DS_W, DS_H, 14, 22, 228, 110, C16(85, 168, 235));
        draw_text(fb, DS_W, DS_H, 24, 34, "CONEXION WIFI UDP 47777", C16(255, 226, 98));
        draw_text(fb, DS_W, DS_H, 24, 56, g->lan.statusText, C16(130, 245, 165));
        if (g->lan.peerFound) {
            draw_text(fb, DS_W, DS_H, 24, 80, "RIVAL LISTO PARA JUGAR!", C16(255, 235, 130));
        } else {
            draw_text(fb, DS_W, DS_H, 24, 80, "BUSCANDO JUGADOR CERCANO...", C16(180, 205, 230));
        }
        draw_btn(fb, DS_W, DS_H, 14, 148, 104, 30, "VOLVER (B)", C16(118, 42, 46), C16(235, 120, 120));
        draw_btn(fb, DS_W, DS_H, 134, 148, 108, 30,
                 g->lan.peerFound ? (g->lan.isHost ? "EMPEZAR!" : "UNIRSE!") : "ESPERANDO",
                 g->lan.peerFound ? C16(36, 124, 68) : C16(38, 52, 78),
                 g->lan.peerFound ? C16(120, 250, 155) : C16(110, 135, 175));
        return;
    }

    const char *tabNames[MENU_TAB_COUNT] = {"MAPA", "JUEGO", "PAIS", "ONLINE", "START"};
    for (int i = 0; i < MENU_TAB_COUNT; i++) {
        int y0 = 10 + i * 35;
        uint8_t active = ((int)g->menuTab == i);
        u16 bg = (i == MENU_TAB_START) ? C16(36, 126, 68) : (active ? C16(48, 86, 146) : C16(24, 36, 58));
        u16 brd = (i == MENU_TAB_START) ? C16(125, 255, 160) : (active ? C16(255, 215, 86) : C16(78, 108, 152));
        draw_btn(fb, DS_W, DS_H, 8, y0, 76, 31, tabNames[i], bg, brd);
    }

    fill_rect(fb, DS_W, DS_H, 92, 8, 156, 176, C16(18, 28, 48));
    draw_rect(fb, DS_W, DS_H, 92, 8, 156, 176, C16(82, 118, 172));
    fill_rect(fb, DS_W, DS_H, 92, 8, 156, 20, C16(32, 52, 88));
    draw_text(fb, DS_W, DS_H, 100, 14, tabNames[g->menuTab % MENU_TAB_COUNT], C16(255, 224, 96));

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
        snprintf(rowLbl[0], sizeof(rowLbl[0]), "ONLINE WIFI: %s", g->onlineEnabled ? "SI" : "NO");
        snprintf(rowLbl[1], sizeof(rowLbl[1]), "ROL: %s", g->onlineHostMode ? "HOST" : "UNIRSE");
        snprintf(rowLbl[2], sizeof(rowLbl[2]), "CONECTAR SALA!");
    }

    for (int r = 0; r < 3; r++) {
        int ry = 34 + r * 40;
        uint8_t sel = (g->menuRow == r + 1);
        draw_btn(fb, DS_W, DS_H, 94, ry, 152, 32, rowLbl[r],
                 sel ? C16(46, 82, 134) : C16(26, 40, 66),
                 sel ? C16(255, 215, 86) : C16(78, 110, 158));
    }

    if (g->menuTab == MENU_TAB_JUEGO) {
        draw_btn(fb, DS_W, DS_H, 94, 152, 152, 26,
                 g->gameOnBottom ? "PANTALLA: ABAJO" : "PANTALLA: ARRIBA",
                 C16(34, 62, 102), C16(110, 182, 248));
    }
}
