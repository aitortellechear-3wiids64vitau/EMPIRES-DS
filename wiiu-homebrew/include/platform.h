#ifndef EMPIRES_WIIU_PLATFORM_H
#define EMPIRES_WIIU_PLATFORM_H

#include <stdint.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int16_t  s16;
typedef int32_t  s32;

// Internal 480x272 canvas scaled cleanly to Wii U GamePad (854x480) and TV (1280x720)
#define EMP_WIIU_W     480
#define EMP_WIIU_H     272

#define EMP_TOPBAR_H   18
#define EMP_VIEW_X     0
#define EMP_VIEW_Y     18
#define EMP_VIEW_W     480
#define EMP_VIEW_H     186
#define EMP_HUD_Y      204
#define EMP_HUD_H      68

// Logical button bitmask (L and R used for camera zoom)
#define KEY_A       (1u << 0)
#define KEY_B       (1u << 1)
#define KEY_X       (1u << 2)
#define KEY_Y       (1u << 3)
#define KEY_START   (1u << 4)
#define KEY_SELECT  (1u << 5)
#define KEY_DUP     (1u << 6)
#define KEY_DDOWN   (1u << 7)
#define KEY_DLEFT   (1u << 8)
#define KEY_DRIGHT  (1u << 9)
#define KEY_TOUCH   (1u << 10)
#define KEY_L       (1u << 11)
#define KEY_R       (1u << 12)

typedef struct {
    u16 px;
    u16 py;
} touchPosition;

typedef struct {
    s16 lx;
    s16 ly;
    s16 rx;
    s16 ry;
} WiiUSticks;

// Wii U OSScreen pixel format (RGBX8 big-endian word: 0xRRGGBBFF)
static inline u32 emp_rgb24(u8 r, u8 g, u8 b) {
    return ((u32)r << 24) | ((u32)g << 16) | ((u32)b << 8) | 0xFFu;
}

static inline u32 emp_dim50(u32 col) {
    return ((col >> 1) & 0x7F7F7F00u) | 0xFFu;
}

void emp_set_sd_mount(const char *mountPath);
const char *emp_get_sd_mount(void);

#endif
