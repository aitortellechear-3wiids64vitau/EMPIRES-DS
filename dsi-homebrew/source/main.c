#include <nds.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "png_loader.h"
#include "music.h"

int main(void) {
    uint8_t isDsi = isDSiMode() ? 1 : 0;
    if (isDsi) {
        // Unlock Nintendo DSi 134 MHz ARM9 clock speed
        setCpuClock(true);
    }

    powerOn(POWER_ALL_2D);
    lcdMainOnTop();

    videoSetMode(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    int bgMain = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    u16 *mainGfx = bgGetGfxPtr(bgMain);

    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);
    int bgSub = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    u16 *subGfx = bgGetGfxPtr(bgSub);

    // Clear VRAM immediately so uninitialized pixels never appear
    memset(mainGfx, 0, 256 * 256 * sizeof(u16));
    memset(subGfx, 0, 256 * 256 * sizeof(u16));
    swiWaitForVBlank();

    // Allocate framebuffers & RTS state
    GameState *gameState = (GameState *)calloc(1, sizeof(GameState));
    u16 *mainFb = (u16 *)calloc(DS_W * DS_H, sizeof(u16));
    u16 *subFb = (u16 *)calloc(DS_W * DS_H, sizeof(u16));

    if (!gameState || !mainFb || !subFb) {
        while (pmMainLoop()) swiWaitForVBlank();
        return 0;
    }

    gameState->isDsiHardware = isDsi;
    game_init_menu(gameState);
    game_set_status(gameState, "CARGANDO SD...");

    // Render and display Frame 1 immediately BEFORE touching SD/Audio hardware
    render_menu_top(gameState, mainFb);
    render_menu_bottom(gameState, subFb);
    swiWaitForVBlank();
    DC_FlushRange(mainFb, DS_W * DS_H * sizeof(u16));
    dmaCopyWords(3, mainFb, mainGfx, DS_W * DS_H * sizeof(u16));
    DC_FlushRange(subFb, DS_W * DS_H * sizeof(u16));
    dmaCopyWords(3, subFb, subGfx, DS_W * DS_H * sizeof(u16));

    // Mount SD, load optional textures/music, and check existing save file
    textures_init();
    game_set_status(gameState, textures_fat_ok() ? "CARGANDO AUDIO..." : "MODO SIN SD");
    render_menu_top(gameState, mainFb);
    swiWaitForVBlank();
    DC_FlushRange(mainFb, DS_W * DS_H * sizeof(u16));
    dmaCopyWords(3, mainFb, mainGfx, DS_W * DS_H * sizeof(u16));

    music_init(0xA5A51234u ^ (uint32_t)TIMER0_DATA);
    gameState->hasSaveFile = game_check_save_exists();
    game_set_status(gameState, textures_fat_ok() ? "SD LISTA" : "MODO SIN SD");

    touchPosition touch = {0};

    // pmMainLoop() handles Nintendo DS/DSi hardware Sleep Mode on lid close
    while (pmMainLoop()) {
        scanKeys();
        u16 down = keysDown();
        u16 held = keysHeld();
        u16 up = keysUp();

        if (held & KEY_LID) {
            music_set_paused(1);
            swiWaitForVBlank();
            continue;
        }
        music_set_paused(0);
        music_update();

        if ((held | down) & KEY_TOUCH) {
            touchRead(&touch);
        }

        game_update(gameState, down, held, up, touch);

        uint8_t redrawSub = 0;
        if (gameState->inMenu) {
            render_menu_top(gameState, mainFb);
            render_menu_bottom(gameState, subFb);
            redrawSub = 1;
        } else {
            render_game_screen(gameState, mainFb);
            if ((gameState->frameCount & 1) == 0 || down != 0 || (held & KEY_TOUCH)) {
                render_hud_screen(gameState, subFb);
                redrawSub = 1;
            }
        }

        swiWaitForVBlank();
        DC_FlushRange(mainFb, DS_W * DS_H * sizeof(u16));
        dmaCopyWords(3, mainFb, mainGfx, DS_W * DS_H * sizeof(u16));
        if (redrawSub) {
            DC_FlushRange(subFb, DS_W * DS_H * sizeof(u16));
            dmaCopyWords(3, subFb, subGfx, DS_W * DS_H * sizeof(u16));
        }
    }

    music_set_paused(1);
    textures_free();
    free(mainFb);
    free(subFb);
    free(gameState);
    return 0;
}
