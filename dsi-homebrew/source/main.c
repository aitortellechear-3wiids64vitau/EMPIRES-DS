#include <nds.h>
#include <stdlib.h>
#include "game.h"
#include "png_loader.h"

int main(void) {
    uint8_t isDsi = isDSiMode() ? 1 : 0;
    if (isDsi) {
        // Unlock Nintendo DSi 134 MHz ARM9 clock speed
        setCpuClock(true);
    }

    lcdMainOnTop();

    videoSetMode(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    int bgMain = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    u16 *mainGfx = bgGetGfxPtr(bgMain);

    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);
    int bgSub = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    u16 *subGfx = bgGetGfxPtr(bgSub);

    // Allocate framebuffers & expanded RTS state on DSi 16MB heap
    GameState *gameState = (GameState *)calloc(1, sizeof(GameState));
    u16 *mainFb = (u16 *)calloc(DS_W * DS_H, sizeof(u16));
    u16 *subFb = (u16 *)calloc(DS_W * DS_H, sizeof(u16));

    if (!gameState || !mainFb || !subFb) {
        while (1) swiWaitForVBlank();
    }

    gameState->isDsiHardware = isDsi;
    textures_init();
    game_init_menu(gameState);

    touchPosition touch = {0};

    while (1) {
        scanKeys();
        u16 down = keysDown();
        u16 held = keysHeld();
        u16 up = keysUp();
        if ((held | down) & KEY_TOUCH) {
            touchRead(&touch);
        }

        game_update(gameState, down, held, up, touch);

        if (gameState->inMenu) {
            render_menu_top(gameState, mainFb);
            render_menu_bottom(gameState, subFb);
        } else {
            render_game_screen(gameState, mainFb);
            render_hud_screen(gameState, subFb);
        }

        swiWaitForVBlank();
        DC_FlushRange(mainFb, DS_W * DS_H * sizeof(u16));
        DC_FlushRange(subFb, DS_W * DS_H * sizeof(u16));
        dmaCopy(mainFb, mainGfx, DS_W * DS_H * sizeof(u16));
        dmaCopy(subFb, subGfx, DS_W * DS_H * sizeof(u16));
    }

    textures_free();
    free(mainFb);
    free(subFb);
    free(gameState);
    return 0;
}
