#ifndef EMPIRES_MUSIC_H
#define EMPIRES_MUSIC_H

#include <stdint.h>

typedef enum {
    SFX_ATTACK       = 0, // ux0:data/EMPDS/sfx/a.mp3 (o .wav)
    SFX_ORDER        = 1, // ux0:data/EMPDS/sfx/y.mp3 (o .wav)
    SFX_COMPLETE     = 2, // ux0:data/EMPDS/sfx/l.mp3 (o .wav)
    SFX_ENTITY       = 3, // ux0:data/EMPDS/sfx/e.mp3 (o .wav)
    SFX_SHEEP        = 4, // ux0:data/EMPDS/sfx/oveja.wav
    SFX_COW          = 5, // ux0:data/EMPDS/sfx/vaca.wav
    SFX_DEER         = 6, // ux0:data/EMPDS/sfx/ciervo.wav
    SFX_AMBIENT_WIND = 7, // ux0:data/EMPDS/sfx/wind.wav (bucle)
    SFX_AMBIENT_FR3  = 8, // ux0:data/EMPDS/sfx/fr3.wav (aleatorio, no junto a fr7)
    SFX_AMBIENT_FR7  = 9  // ux0:data/EMPDS/sfx/fr7.wav (aleatorio, no junto a fr3)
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
