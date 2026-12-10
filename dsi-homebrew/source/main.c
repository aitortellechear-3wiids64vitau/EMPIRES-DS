#include <nds.h>
#include "game.h"

static GameState gameState;
static u16 mainFb[DS_W * DS_H];
static u16 subFb[DS_W * DS_H];

int main(void) {
    lcdMainOnTop();

    videoSetMode(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    int bgMain = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    u16 *mainGfx = bgGetGfxPtr(bgMain);

    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);
    int bgSub = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    u16 *subGfx = bgGetGfxPtr(bgSub);

    game_init_menu(&gameState);

    touchPosition touch = {0};
    uint8_t wasTouch = 0;

    while (1) {
        scanKeys();
        u16 down = keysDown();
        u16 held = keysHeld();
        if ((held | down) & KEY_TOUCH) {
            touchRead(&touch);
        }

        game_update(&gameState, down, held, touch, wasTouch);
        wasTouch = (held & KEY_TOUCH) ? 1 : 0;

        if (gameState.inMenu) {
            render_menu_top(&gameState, mainFb);
            render_menu_bottom(&gameState, subFb);
        } else {
            render_game_screen(&gameState, mainFb);
            render_hud_screen(&gameState, subFb);
        }

        swiWaitForVBlank();
        DC_FlushRange(mainFb, sizeof(mainFb));
        DC_FlushRange(subFb, sizeof(subFb));
        dmaCopy(mainFb, mainGfx, sizeof(mainFb));
        dmaCopy(subFb, subGfx, sizeof(subFb));
    }

    return 0;
}
