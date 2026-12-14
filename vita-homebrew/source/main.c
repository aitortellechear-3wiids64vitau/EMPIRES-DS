#include "game.h"
#include "png_loader.h"
#include "music.h"
#include <psp2/display.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/power.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>
#include <stdlib.h>
#include <string.h>

#define ALIGN_1MB(x) (((x) + 0xFFFFFu) & ~0xFFFFFu)

static SceUID gFbUid[2] = {-1, -1};
static u32 *gFbPtr[2] = {NULL, NULL};
static int gCurBuf = 0;

static void init_display_buffers(void) {
    unsigned int size = ALIGN_1MB(EMP_HW_W * EMP_HW_H * sizeof(u32));
    for (int i = 0; i < 2; i++) {
        gFbUid[i] = sceKernelAllocMemBlock("emp_fb", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, size, NULL);
        if (gFbUid[i] >= 0) {
            sceKernelGetMemBlockBase(gFbUid[i], (void **)&gFbPtr[i]);
            if (gFbPtr[i]) memset(gFbPtr[i], 0, size);
        }
    }
}

static void free_display_buffers(void) {
    for (int i = 0; i < 2; i++) {
        if (gFbUid[i] >= 0) {
            sceKernelFreeMemBlock(gFbUid[i]);
            gFbUid[i] = -1;
            gFbPtr[i] = NULL;
        }
    }
}

// Fast 2x integer upscale from 480x272 internal buffer into 960x544 CDRAM hardware framebuffer
static void blit_2x_to_hw(const u32 *src, u32 *dst) {
    for (int y = 0; y < EMP_VITA_H; y++) {
        const u32 *srow = &src[y * EMP_VITA_W];
        u32 *drow0 = &dst[(y * 2) * EMP_HW_W];
        u32 *drow1 = &dst[(y * 2 + 1) * EMP_HW_W];
        for (int x = 0; x < EMP_VITA_W; x++) {
            u32 c = srow[x];
            int dx = x * 2;
            drow0[dx]     = c;
            drow0[dx + 1] = c;
            drow1[dx]     = c;
            drow1[dx + 1] = c;
        }
    }
}

static void present_frame(const u32 *softFb) {
    if (!gFbPtr[gCurBuf]) return;
    blit_2x_to_hw(softFb, gFbPtr[gCurBuf]);

    SceDisplayFrameBuf fbParam;
    memset(&fbParam, 0, sizeof(fbParam));
    fbParam.size = sizeof(SceDisplayFrameBuf);
    fbParam.base = gFbPtr[gCurBuf];
    fbParam.pitch = EMP_HW_W;
    fbParam.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    fbParam.width = EMP_HW_W;
    fbParam.height = EMP_HW_H;
    sceDisplaySetFrameBuf(&fbParam, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    gCurBuf ^= 1;
}

static u32 map_vita_buttons(const SceCtrlData *pad) {
    u32 m = 0;
    if (pad->buttons & SCE_CTRL_CROSS)    m |= KEY_A;
    if (pad->buttons & SCE_CTRL_CIRCLE)   m |= KEY_B;
    if (pad->buttons & SCE_CTRL_TRIANGLE) m |= KEY_X;
    if (pad->buttons & SCE_CTRL_SQUARE)   m |= KEY_Y;
    if (pad->buttons & SCE_CTRL_START)    m |= KEY_START;
    if (pad->buttons & SCE_CTRL_SELECT)   m |= KEY_SELECT;
    if (pad->buttons & SCE_CTRL_UP)       m |= KEY_DUP;
    if (pad->buttons & SCE_CTRL_DOWN)     m |= KEY_DDOWN;
    if (pad->buttons & SCE_CTRL_LEFT)     m |= KEY_DLEFT;
    if (pad->buttons & SCE_CTRL_RIGHT)    m |= KEY_DRIGHT;
    if (pad->buttons & SCE_CTRL_LTRIGGER) m |= KEY_L;
    if (pad->buttons & SCE_CTRL_RTRIGGER) m |= KEY_R;
    return m;
}

static int power_cb(int notifyId, int notifyCount, int powerInfo, void *common) {
    (void)notifyId;
    (void)notifyCount;
    (void)common;
    if (powerInfo & (SCE_POWER_CB_APP_SUSPEND | SCE_POWER_CB_SYSTEM_SUSPEND)) {
        music_set_paused(1);
    } else if (powerInfo & (SCE_POWER_CB_APP_RESUME | SCE_POWER_CB_SYSTEM_RESUME)) {
        music_set_paused(0);
    }
    return 0;
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    scePowerSetArmClockFrequency(444);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);

    int powCb = sceKernelCreateCallback("emp_pow_cb", 0, power_cb, NULL);
    if (powCb >= 0) scePowerRegisterCallback(powCb);

    init_display_buffers();

    GameState *gameState = (GameState *)calloc(1, sizeof(GameState));
    u32 *softFb = (u32 *)calloc(EMP_VITA_W * EMP_VITA_H, sizeof(u32));
    if (!gameState || !softFb || !gFbPtr[0] || !gFbPtr[1]) {
        free(softFb);
        free(gameState);
        free_display_buffers();
        sceKernelExitProcess(0);
        return 0;
    }

    game_init_menu(gameState);
    game_set_status(gameState, "CARGANDO UX0...");
    render_vita_frame(gameState, softFb);
    present_frame(softFb);

    textures_init();
    SceDateTime dt;
    sceRtcGetCurrentClockLocalTime(&dt);
    u32 seed = 0x5A5A1234u ^ ((u32)dt.microsecond << 16) ^ ((u32)dt.second << 8) ^ (u32)dt.minute;
    music_init(seed);
    gameState->hasSaveFile = game_check_save_exists();
    game_set_status(gameState, "UX0:DATA/EMPDS LISTO");

    u32 prevBtns = 0;
    touchPosition touch = {0, 0};

    while (1) {
        sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
        if (powCb >= 0) sceKernelCheckCallback();

        SceCtrlData pad;
        memset(&pad, 0, sizeof(pad));
        sceCtrlPeekBufferPositive(0, &pad, 1);

        SceTouchData td;
        memset(&td, 0, sizeof(td));
        sceTouchPeek(SCE_TOUCH_PORT_FRONT, &td, 1);

        u32 curBtns = map_vita_buttons(&pad);
        if (td.reportNum > 0) {
            curBtns |= KEY_TOUCH;
            int tx = td.report[0].x / 4;
            int ty = td.report[0].y / 4;
            if (tx < 0) tx = 0;
            if (tx >= EMP_VITA_W) tx = EMP_VITA_W - 1;
            if (ty < 0) ty = 0;
            if (ty >= EMP_VITA_H) ty = EMP_VITA_H - 1;
            touch.px = (u16)tx;
            touch.py = (u16)ty;
        }

        u32 down = curBtns & ~prevBtns;
        u32 up = prevBtns & ~curBtns;
        prevBtns = curBtns;

        VitaSticks sticks;
        sticks.lx = (s16)pad.lx - 128;
        sticks.ly = (s16)pad.ly - 128;
        sticks.rx = (s16)pad.rx - 128;
        sticks.ry = (s16)pad.ry - 128;

        game_update(gameState, down, curBtns, up, touch, sticks);
        render_vita_frame(gameState, softFb);
        present_frame(softFb);
    }

    music_exit();
    lan_close(&gameState->lan);
    lan_shutdown();
    textures_free();
    free(softFb);
    free(gameState);
    free_display_buffers();
    sceKernelExitProcess(0);
    return 0;
}
