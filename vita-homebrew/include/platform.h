#ifndef EMPIRES_VITA_PLATFORM_H
#define EMPIRES_VITA_PLATFORM_H

#include <stdint.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int16_t  s16;
typedef int32_t  s32;

// Internal 480x272 canvas (integer 2x scaled cleanly to 960x544 PS Vita OLED/LCD)
#define EMP_VITA_W     480
#define EMP_VITA_H     272
#define EMP_HW_W       960
#define EMP_HW_H       544

#define EMP_TOPBAR_H   18
#define EMP_VIEW_X     0
#define EMP_VIEW_Y     18
#define EMP_VIEW_W     480
#define EMP_VIEW_H     186
#define EMP_HUD_Y      204
#define EMP_HUD_H      68

// Logical button bitmask (L and R used for camera zoom)
#define KEY_A       (1u << 0)  // Cross (X)
#define KEY_B       (1u << 1)  // Circle (O)
#define KEY_X       (1u << 2)  // Triangle
#define KEY_Y       (1u << 3)  // Square
#define KEY_START   (1u << 4)
#define KEY_SELECT  (1u << 5)
#define KEY_DUP     (1u << 6)
#define KEY_DDOWN   (1u << 7)
#define KEY_DLEFT   (1u << 8)
#define KEY_DRIGHT  (1u << 9)
#define KEY_TOUCH   (1u << 10)
#define KEY_L       (1u << 11) // L Trigger (Zoom Out)
#define KEY_R       (1u << 12) // R Trigger (Zoom In)

typedef struct {
    u16 px;
    u16 py;
} touchPosition;

typedef struct {
    s16 lx;
    s16 ly;
    s16 rx;
    s16 ry;
} VitaSticks;

// PS Vita SCE_DISPLAY_PIXELFORMAT_A8B8G8R8 (little-endian RGBA8888: 0xAABBGGRR)
static inline u32 emp_rgb24(u8 r, u8 g, u8 b) {
    return 0xFF000000u | ((u32)b << 16) | ((u32)g << 8) | (u32)r;
}

static inline u32 emp_dim50(u32 col) {
    return 0xFF000000u | ((col >> 1) & 0x007F7F7Fu);
}

#endif
