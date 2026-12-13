#ifndef EMPIRES_MUSIC_H
#define EMPIRES_MUSIC_H

#include <stdint.h>

typedef enum {
    SFX_ATTACK   = 0, // A.mp3 cuando te atacan
    SFX_ORDER    = 1, // Y.mp3 al ordenar a aldeano o militar
    SFX_COMPLETE = 2  // l.mp3 cuando termina construccion o creacion
} SfxId;

typedef enum {
    MUSIC_MODE_MENU = 0, // in.mp3 / in.wav en bucle (intro, titulo y menu)
    MUSIC_MODE_GAME = 1  // 1..3.mp3 / .wav aleatorios en partida
} MusicMode;

void music_init(uint32_t seed);
void music_exit(void);
void music_update(void);
void music_set_mode(MusicMode mode);
void music_set_paused(uint8_t paused);
void music_toggle_mute(void);
void music_next_random(void);
void music_play_sfx(SfxId id);
uint8_t music_is_muted(void);
uint8_t music_has_tracks(void);
const char *music_status_label(void);

#endif
