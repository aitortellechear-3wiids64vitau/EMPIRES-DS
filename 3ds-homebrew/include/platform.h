#ifndef EMPIRES_3DS_PLATFORM_H
#define EMPIRES_3DS_PLATFORM_H

#include <3ds.h>
#include <stdint.h>

#define EMP_TOP_W 400
#define EMP_TOP_H 240
#define EMP_BOT_W 320
#define EMP_BOT_H 240
#define EMP_HUD_W 256
#define EMP_HUD_H 192

static inline u16 emp_rgb15(u8 r5, u8 g5, u8 b5) {
    u16 r = (u16)(r5 & 31);
    u16 g = (u16)(((g5 & 31) << 1) | ((g5 & 31) >> 4));
    u16 b = (u16)(b5 & 31);
    return (u16)((r << 11) | (g << 5) | b);
}

static inline u16 emp_rgb24(u8 r, u8 g, u8 b) {
    return (u16)(((u16)(r & 0xF8) << 8) | ((u16)(g & 0xFC) << 3) | ((u16)(b & 0xF8) >> 3));
}

#endif
