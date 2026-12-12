#include "game.h"
#include "png_loader.h"
#include "music.h"
#include <3ds.h>
#include <stdlib.h>
#include <string.h>

static uint16_t gBotMapX[EMP_BOT_W];
static uint16_t gBotMapY[EMP_BOT_H];

static void init_scale_luts(void) {
    for (int x = 0; x < EMP_BOT_W; x++) gBotMapX[x] = (uint16_t)((x * EMP_HUD_W) / EMP_BOT_W);
    for (int y = 0; y < EMP_BOT_H; y++) gBotMapY[y] = (uint16_t)((y * EMP_HUD_H) / EMP_BOT_H);
}

// Blits a landscape RGB565 framebuffer directly into 3DS 90-deg-CCW column-major hardware framebuffer
static void blit_3ds_native(const u16 *src, int srcW, int srcH, u16 *dst) {
    for (int x = 0; x < srcW; x++) {
        u16 *col = &dst[x * srcH];
        for (int y = 0; y < srcH; y++) {
            col[srcH - 1 - y] = src[y * srcW + x];
        }
    }
}

// Scales 256x192 HUD/Menu buffer smoothly onto 320x240 (full bottom or centered on 400x240 top)
static void blit_3ds_scaled_256(const u16 *src, u16 *dst, int dstW, int dstH) {
    int padX = (dstW - EMP_BOT_W) >> 1;
    u16 borderCol = emp_rgb24(12, 18, 30);
    for (int x = 0; x < padX; x++) {
        u16 *col = &dst[x * dstH];
        u16 *colR = &dst[(dstW - 1 - x) * dstH];
        for (int y = 0; y < dstH; y++) {
            col[y] = borderCol;
            colR[y] = borderCol;
        }
    }
    for (int x = 0; x < EMP_BOT_W; x++) {
        int sx = gBotMapX[x];
        u16 *col = &dst[(padX + x) * dstH];
        for (int y = 0; y < EMP_BOT_H; y++) {
            col[dstH - 1 - y] = src[gBotMapY[y] * EMP_HUD_W + sx];
        }
    }
}

static aptHookCookie gAptCookie;

static void on_apt_hook(APT_HookType hook, void *param) {
    (void)param;
    if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP) {
        music_set_paused(1);
    } else if (hook == APTHOOK_ONRESTORE || hook == APTHOOK_ONWAKEUP) {
        music_set_paused(0);
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    gfxInit(GSP_BGR565_OES, GSP_BGR565_OES, false);
    gfxSetDoubleBuffering(GFX_TOP, true);
    gfxSetDoubleBuffering(GFX_BOTTOM, true);

    bool isNew3ds = false;
    APT_CheckNew3DS(&isNew3ds);
    if (isNew3ds) {
        osSetSpeedupEnable(true);
    }

    aptHook(&gAptCookie, on_apt_hook, NULL);
    init_scale_luts();

    GameState *gameState = (GameState *)calloc(1, sizeof(GameState));
    u16 *topFb = (u16 *)calloc(EMP_TOP_W * EMP_TOP_H, sizeof(u16));
    u16 *hudFb = (u16 *)calloc(EMP_HUD_W * EMP_HUD_H, sizeof(u16));
    u16 *botGameFb = (u16 *)calloc(EMP_BOT_W * EMP_BOT_H, sizeof(u16));

    if (!gameState || !topFb || !hudFb || !botGameFb) {
        while (aptMainLoop()) gspWaitForVBlank();
        gfxExit();
        return 0;
    }

    gameState->isNew3ds = isNew3ds ? 1 : 0;
    game_init_menu(gameState);
    game_set_status(gameState, "CARGANDO SD...");

    render_menu_top(gameState, hudFb);
    blit_3ds_scaled_256(hudFb, (u16 *)gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL), EMP_TOP_W, EMP_TOP_H);
    render_menu_bottom(gameState, hudFb);
    blit_3ds_scaled_256(hudFb, (u16 *)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL), EMP_BOT_W, EMP_BOT_H);
    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();

    textures_init();
    music_init(0xA5A51234u ^ (u32)svcGetSystemTick());
    gameState->hasSaveFile = game_check_save_exists();
    game_set_status(gameState, "SD LISTA");

    touchPosition touch = {0};
    circlePosition cpad = {0};

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown();
        u32 held = hidKeysHeld();
        u32 up = hidKeysUp();

        if (held & KEY_TOUCH) hidTouchRead(&touch);
        hidCircleRead(&cpad);

        music_update();
        game_update(gameState, down, held, up, touch, cpad);

        u16 *hwTop = (u16 *)gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
        u16 *hwBot = (u16 *)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);

        if (gameState->inMenu) {
            render_menu_top(gameState, hudFb);
            blit_3ds_scaled_256(hudFb, hwTop, EMP_TOP_W, EMP_TOP_H);
            render_menu_bottom(gameState, hudFb);
            blit_3ds_scaled_256(hudFb, hwBot, EMP_BOT_W, EMP_BOT_H);
        } else if (!gameState->gameOnBottom) {
            render_game_screen(gameState, topFb, EMP_TOP_W, EMP_TOP_H);
            blit_3ds_native(topFb, EMP_TOP_W, EMP_TOP_H, hwTop);
            render_hud_screen(gameState, hudFb);
            blit_3ds_scaled_256(hudFb, hwBot, EMP_BOT_W, EMP_BOT_H);
        } else {
            render_hud_screen(gameState, hudFb);
            blit_3ds_scaled_256(hudFb, hwTop, EMP_TOP_W, EMP_TOP_H);
            render_game_screen(gameState, botGameFb, EMP_BOT_W, EMP_BOT_H);
            blit_3ds_native(botGameFb, EMP_BOT_W, EMP_BOT_H, hwBot);
        }

        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }

    aptUnhook(&gAptCookie);
    music_exit();
    lan_close(&gameState->lan);
    lan_shutdown();
    textures_free();
    free(botGameFb);
    free(hudFb);
    free(topFb);
    free(gameState);
    gfxExit();
    return 0;
}
