#ifndef EMPIRES_MUSIC_H
#define EMPIRES_MUSIC_H

#include <stdint.h>

typedef enum {
    SFX_ATTACK   = 0, // A.mp3 cuando te atacan
    SFX_ORDER    = 1, // Y.mp3 al ordenar a aldeano o militar
    SFX_COMPLETE = 2, // l.mp3 cuando termina un edificio
    SFX_ENTITY   = 3  // e.mp3 cuando esta lista cualquier entidad / unidad
} SfxId;

typedef enum {
    MUSIC_MODE_MENU  = 0, // in.mp3 / in.wav en bucle (intro, titulo y menu)
    MUSIC_MODE_GAME  = 1, // 1..4.mp3 / .wav en partida (empieza a 30s con 3.mp3, pausa 50-90s entre canciones)
    MUSIC_MODE_START = 2  // start.mp3 / start.wav al pulsar Start, luego pasa a GAME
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
