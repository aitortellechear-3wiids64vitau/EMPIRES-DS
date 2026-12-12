#ifndef EMPIRES_MUSIC_H
#define EMPIRES_MUSIC_H

#include <stdint.h>

typedef enum {
    SFX_ATTACK = 0, // ux0:data/EMPDS/music/A.mp3 (or a.mp3 / .wav)
    SFX_ORDER  = 1  // ux0:data/EMPDS/music/Y.mp3 (or y.mp3 / .wav)
} SfxId;

void music_init(uint32_t seed);
void music_exit(void);
void music_update(void);
void music_set_paused(uint8_t paused);
void music_toggle_mute(void);
void music_next_random(void);
void music_play_sfx(SfxId id);
uint8_t music_is_muted(void);
uint8_t music_has_tracks(void);
const char *music_status_label(void);

#endif
