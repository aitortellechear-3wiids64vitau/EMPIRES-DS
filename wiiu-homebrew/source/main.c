#include "game.h"
#include "png_loader.h"
#include "music.h"
#include <whb/proc.h>
#include <whb/sdcard.h>
#include <coreinit/screen.h>
#include <coreinit/cache.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <vpad/input.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

static char gSdMountPath[128] = "sd:";

void emp_set_sd_mount(const char *mountPath) {
    if (mountPath && mountPath[0]) {
        strncpy(gSdMountPath, mountPath, sizeof(gSdMountPath) - 1);
        gSdMountPath[sizeof(gSdMountPath) - 1] = '\0';
    }
}

const char *emp_get_sd_mount(void) {
    return gSdMountPath;
}

static void *gTvBuf = NULL;
static void *gDrcBuf = NULL;
static size_t gTvSize = 0;
static size_t gDrcSize = 0;
static u32 gTvStride = 1280;
static u32 gDrcStride = 896;

static int gDrcXMap[854];
static int gDrcYMap[480];

static void init_scale_tables(void) {
    for (int x = 0; x < 854; x++) gDrcXMap[x] = (x * EMP_WIIU_W) / 854;
    for (int y = 0; y < 480; y++) gDrcYMap[y] = (y * EMP_WIIU_H) / 480;
}

static void blit_to_drc(const u32 *src, u32 *dst, u32 stride) {
    for (int y = 0; y < 480; y++) {
        const u32 *srow = &src[gDrcYMap[y] * EMP_WIIU_W];
        u32 *drow = &dst[y * stride];
        for (int x = 0; x < 854; x++) {
            drow[x] = srow[gDrcXMap[x]];
        }
    }
}

static void blit_2x_to_tv(const u32 *src, u32 *dst, u32 stride) {
    const int offX = (1280 - EMP_WIIU_W * 2) / 2;
    const int offY = (720 - EMP_WIIU_H * 2) / 2;
    for (int y = 0; y < EMP_WIIU_H; y++) {
        const u32 *srow = &src[y * EMP_WIIU_W];
        u32 *drow0 = &dst[(offY + y * 2) * stride + offX];
        u32 *drow1 = &dst[(offY + y * 2 + 1) * stride + offX];
        for (int x = 0; x < EMP_WIIU_W; x++) {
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
    if (gDrcBuf && gDrcSize >= gDrcStride * 480u * 4u) {
        size_t halfBytes = gDrcSize >> 1;
        u32 *d0 = (u32 *)gDrcBuf;
        blit_to_drc(softFb, d0, gDrcStride);
        if (halfBytes >= gDrcStride * 480u * 4u) {
            u32 *d1 = (u32 *)((u8 *)gDrcBuf + halfBytes);
            blit_to_drc(softFb, d1, gDrcStride);
        }
        DCFlushRange(gDrcBuf, (uint32_t)gDrcSize);
        OSScreenFlipBuffersEx(SCREEN_DRC);
    }

    if (gTvBuf && gTvSize >= gTvStride * 720u * 4u) {
        size_t halfBytes = gTvSize >> 1;
        u32 *t0 = (u32 *)gTvBuf;
        blit_2x_to_tv(softFb, t0, gTvStride);
        if (halfBytes >= gTvStride * 720u * 4u) {
            u32 *t1 = (u32 *)((u8 *)gTvBuf + halfBytes);
            blit_2x_to_tv(softFb, t1, gTvStride);
        }
        DCFlushRange(gTvBuf, (uint32_t)gTvSize);
        OSScreenFlipBuffersEx(SCREEN_TV);
    }
}

static u32 map_wiiu_buttons(const VPADStatus *vpad) {
    u32 m = 0;
    u32 h = vpad->hold;
    if (h & VPAD_BUTTON_A)     m |= KEY_A;
    if (h & VPAD_BUTTON_B)     m |= KEY_B;
    if (h & VPAD_BUTTON_X)     m |= KEY_X;
    if (h & VPAD_BUTTON_Y)     m |= KEY_Y;
    if (h & VPAD_BUTTON_PLUS)  m |= KEY_START;
    if (h & VPAD_BUTTON_MINUS) m |= KEY_SELECT;
    if (h & VPAD_BUTTON_UP)    m |= KEY_DUP;
    if (h & VPAD_BUTTON_DOWN)  m |= KEY_DDOWN;
    if (h & VPAD_BUTTON_LEFT)  m |= KEY_DLEFT;
    if (h & VPAD_BUTTON_RIGHT) m |= KEY_DRIGHT;
    if (h & VPAD_BUTTON_L)     m |= KEY_L;
    if (h & VPAD_BUTTON_R)     m |= KEY_R;
    return m;
}

static s16 clamp_stick(float v) {
    int iv = (int)(v * 127.0f);
    if (iv < -127) iv = -127;
    if (iv > 127) iv = 127;
    return (s16)iv;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    WHBProcInit();
    if (WHBMountSdCard()) {
        emp_set_sd_mount(WHBGetSdCardMountPath());
    }

    OSScreenInit();
    gTvSize = OSScreenGetBufferSizeEx(SCREEN_TV);
    gDrcSize = OSScreenGetBufferSizeEx(SCREEN_DRC);
    if (gTvSize >= 1280u * 720u * 8u) {
        gTvStride = (u32)(gTvSize / (720u * 4u * 2u));
        if (gTvStride < 1280u) gTvStride = 1280u;
    }
    if (gDrcSize >= 854u * 480u * 8u) {
        gDrcStride = (u32)(gDrcSize / (480u * 4u * 2u));
        if (gDrcStride < 854u) gDrcStride = 854u;
    }

    gTvBuf = memalign(0x100, gTvSize);
    gDrcBuf = memalign(0x100, gDrcSize);
    if (gTvBuf) {
        memset(gTvBuf, 0, gTvSize);
        OSScreenSetBufferEx(SCREEN_TV, gTvBuf);
        OSScreenClearBufferEx(SCREEN_TV, 0x0A101EFFu);
        OSScreenEnableEx(SCREEN_TV, TRUE);
    }
    if (gDrcBuf) {
        memset(gDrcBuf, 0, gDrcSize);
        OSScreenSetBufferEx(SCREEN_DRC, gDrcBuf);
        OSScreenClearBufferEx(SCREEN_DRC, 0x0A101EFFu);
        OSScreenEnableEx(SCREEN_DRC, TRUE);
    }

    init_scale_tables();

    GameState *gameState = (GameState *)calloc(1, sizeof(GameState));
    u32 *softFb = (u32 *)calloc(EMP_WIIU_W * EMP_WIIU_H, sizeof(u32));
    if (!gameState || !softFb) {
        free(softFb);
        free(gameState);
        if (gTvBuf) free(gTvBuf);
        if (gDrcBuf) free(gDrcBuf);
        OSScreenShutdown();
        WHBUnmountSdCard();
        WHBProcShutdown();
        return 0;
    }

    game_init_menu(gameState);
    game_set_status(gameState, "CARGANDO SD WII U...");
    render_wiiu_frame(gameState, softFb);
    present_frame(softFb);

    textures_init();
    u32 seed = 0x5A5A1234u ^ (u32)OSGetTick();
    music_init(seed);
    gameState->hasSaveFile = game_check_save_exists();
    game_set_status(gameState, "SD:/EMPDS LISTO");

    u32 prevBtns = 0;
    touchPosition touch = {0, 0};

    while (WHBProcIsRunning()) {
        OSTime t0 = OSGetTime();

        VPADStatus vpad;
        VPADReadError err = VPAD_READ_SUCCESS;
        memset(&vpad, 0, sizeof(vpad));
        int32_t nRead = VPADRead(VPAD_CHAN_0, &vpad, 1, &err);

        u32 curBtns = 0;
        WiiUSticks sticks = {0, 0, 0, 0};

        if (nRead > 0 && err == VPAD_READ_SUCCESS) {
            curBtns = map_wiiu_buttons(&vpad);
            sticks.lx = clamp_stick(vpad.leftStick.x);
            sticks.ly = clamp_stick(-vpad.leftStick.y);
            sticks.rx = clamp_stick(vpad.rightStick.x);
            sticks.ry = clamp_stick(-vpad.rightStick.y);

            VPADTouchData tpCal;
            memset(&tpCal, 0, sizeof(tpCal));
            VPADGetTPCalibratedPoint(VPAD_CHAN_0, &tpCal, &vpad.tpNormal);
            if (tpCal.touched) {
                curBtns |= KEY_TOUCH;
                int tx = (int)(tpCal.x * EMP_WIIU_W) / 1280;
                int ty = (int)(tpCal.y * EMP_WIIU_H) / 720;
                if (tx < 0) tx = 0;
                if (tx >= EMP_WIIU_W) tx = EMP_WIIU_W - 1;
                if (ty < 0) ty = 0;
                if (ty >= EMP_WIIU_H) ty = EMP_WIIU_H - 1;
                touch.px = (u16)tx;
                touch.py = (u16)ty;
            }
        }

        u32 down = curBtns & ~prevBtns;
        u32 up = prevBtns & ~curBtns;
        prevBtns = curBtns;

        music_update();
        game_update(gameState, down, curBtns, up, touch, sticks);
        render_wiiu_frame(gameState, softFb);
        present_frame(softFb);

        OSTime elapsedMs = OSTicksToMilliseconds(OSGetTime() - t0);
        if (elapsedMs < 16) {
            OSSleepTicks(OSMillisecondsToTicks(16 - elapsedMs));
        }
    }

    music_exit();
    lan_close(&gameState->lan);
    lan_shutdown();
    textures_free();
    free(softFb);
    free(gameState);
    if (gTvBuf) free(gTvBuf);
    if (gDrcBuf) free(gDrcBuf);
    OSScreenShutdown();
    WHBUnmountSdCard();
    WHBProcShutdown();
    return 0;
}
