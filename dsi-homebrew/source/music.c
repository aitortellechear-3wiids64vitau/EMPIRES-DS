#include "music.h"
#include "png_loader.h"
#include <nds.h>
#include <nds/arm9/sound.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HAVE_LIBMAD
#include <mad.h>
#endif

// Exact crystal-locked sample rate: 16,756,991 Hz / 1024 = 16,364.249 Hz
// Matches ARM9 TIMER2 (/1024 = 32,728.498 Hz = 2.000x sample clock) with zero drift!
#define MUSIC_STREAM_RATE   16364
#define MUSIC_RING_SAMPLES  16384
#define MUSIC_HALF_SAMPLES  (MUSIC_RING_SAMPLES / 2)
#define MUSIC_STAGE_SAMPLES 8192
#define MP3_STREAM_CHUNK    8192
#define MAX_RAM_TRACK_BYTES (2u * 1024u * 1024u)
#define MAX_TRACKS          6

static const char *TRACK_CANDIDATES[MAX_TRACKS] = {
    "1.wav", "2.wav", "3.wav",
    "1.mp3", "2.mp3", "3.mp3"
};
static const char *MUSIC_PREFIXES[4] = {
    "sd:/EMPDS/music/", "fat:/EMPDS/music/", "EMPDS/music/", "/EMPDS/music/"
};

typedef enum {
    TRACK_NONE = 0,
    TRACK_WAV  = 1,
    TRACK_MP3  = 2
} TrackKind;

static uint8_t gTrackExists[MAX_TRACKS];
static char gTrackPaths[MAX_TRACKS][64];
static int gTrackCount = 0;
static int gCurrentTrack = -1;
static TrackKind gCurKind = TRACK_NONE;

static uint8_t gMuted = 0;
static uint8_t gPaused = 0;
static uint8_t gStreamActive = 0;
static uint8_t gAudioFailCount = 0;
static uint32_t gMusicRng = 0x55AA1234u;

static int16_t *gDmaBuf = NULL;
static int16_t *gStageBuf = NULL;
static uint32_t gStageRead = 0;
static uint32_t gStageWrite = 0;

static int gSoundCh = -1;
static uint16_t gLastTimer2 = 0;
static uint32_t gTickAccum = 0;
static uint8_t gPlayingHalf = 0;
static int8_t gFillHalf = -1;
static uint32_t gFillPos = 0;

// Optional RAM preload buffer on DSi 16MB
static uint8_t *gRamBuf = NULL;
static size_t gRamSize = 0;
static size_t gRamPos = 0;

static FILE *gTrackFile = NULL;

// WAV state
static uint32_t gWavRate = 22050;
static uint16_t gWavChannels = 1;
static uint16_t gWavBits = 16;
static size_t gWavDataLeft = 0;
static uint32_t gWavPhase = 0;
static int16_t gWavLast = 0;

#ifdef HAVE_LIBMAD
static uint8_t *gMp3InBuf = NULL;
static struct mad_stream gMadStream;
static struct mad_frame gMadFrame;
static struct mad_synth gMadSynth;
static uint8_t gMadInit = 0;
static uint32_t gMp3Phase = 0;
static int16_t gMp3PrevSample = 0;
static uint16_t gMp3BadFrames = 0;
#endif

static uint32_t stage_used(void) {
    return (gStageWrite >= gStageRead)
        ? (gStageWrite - gStageRead)
        : (MUSIC_STAGE_SAMPLES - gStageRead + gStageWrite);
}

static uint32_t stage_free_space(void) {
    return (MUSIC_STAGE_SAMPLES - 1u) - stage_used();
}

static inline void stage_push(int16_t s) {
    if (!gStageBuf) return;
    uint32_t next = (gStageWrite + 1u) % MUSIC_STAGE_SAMPLES;
    if (next != gStageRead) {
        gStageBuf[gStageWrite] = s;
        gStageWrite = next;
    }
}

static inline int16_t stage_pop(void) {
    if (!gStageBuf || gStageRead == gStageWrite) return 0;
    int16_t s = gStageBuf[gStageRead];
    gStageRead = (gStageRead + 1u) % MUSIC_STAGE_SAMPLES;
    return s;
}

static uint32_t read_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t read_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static size_t track_read_bytes(void *dst, size_t maxBytes) {
    if (gRamBuf) {
        if (gRamPos >= gRamSize) return 0;
        size_t avail = gRamSize - gRamPos;
        if (avail > maxBytes) avail = maxBytes;
        memcpy(dst, gRamBuf + gRamPos, avail);
        gRamPos += avail;
        return avail;
    }
    if (gTrackFile) {
        return fread(dst, 1, maxBytes, gTrackFile);
    }
    return 0;
}

static void close_current_track(void) {
    if (gTrackFile) {
        fclose(gTrackFile);
        gTrackFile = NULL;
    }
    if (gRamBuf) {
        free(gRamBuf);
        gRamBuf = NULL;
    }
    gRamSize = 0;
    gRamPos = 0;
    gWavDataLeft = 0;
    gWavPhase = 0;
    gWavLast = 0;

#ifdef HAVE_LIBMAD
    if (gMadInit) {
        mad_synth_finish(&gMadSynth);
        mad_frame_finish(&gMadFrame);
        mad_stream_finish(&gMadStream);
        gMadInit = 0;
    }
    gMp3Phase = 0;
    gMp3PrevSample = 0;
    gMp3BadFrames = 0;
#endif
    gCurKind = TRACK_NONE;
}

#ifdef HAVE_LIBMAD
static inline int16_t mad_scale(mad_fixed_t sample) {
    sample += (1L << (MAD_F_FRACBITS - 16));
    if (sample >= MAD_F_ONE) sample = MAD_F_ONE - 1;
    else if (sample < -MAD_F_ONE) sample = -MAD_F_ONE;
    return (int16_t)(sample >> (MAD_F_FRACBITS + 1 - 16));
}

static size_t skip_id3_and_find_sync(const uint8_t *buf, size_t len) {
    size_t off = 0;
    if (len >= 10 && buf[0] == 'I' && buf[1] == 'D' && buf[2] == '3') {
        uint32_t tagSz = (((uint32_t)(buf[6] & 0x7Fu)) << 21) |
                         (((uint32_t)(buf[7] & 0x7Fu)) << 14) |
                         (((uint32_t)(buf[8] & 0x7Fu)) << 7) |
                         ((uint32_t)(buf[9] & 0x7Fu));
        off = 10u + tagSz;
        if (buf[5] & 0x10u) off += 10u;
        if (off >= len) return len;
    }
    size_t scanLim = off + 65536u;
    if (scanLim > len) scanLim = len;
    while (off + 2 < scanLim) {
        if (buf[off] == 0xFF && (buf[off + 1] & 0xE0) == 0xE0 && ((buf[off + 1] >> 1) & 3) != 0) {
            return off;
        }
        off++;
    }
    return off;
}
#endif

static int init_wav_header(void) {
    uint8_t hdr[12];
    if (track_read_bytes(hdr, 12) != 12) return 0;
    if (memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) return 0;

    uint16_t fmt = 0;
    gWavChannels = 1;
    gWavRate = 22050;
    gWavBits = 16;
    gWavDataLeft = 0;

    uint8_t ch[8];
    while (track_read_bytes(ch, 8) == 8) {
        uint32_t sz = read_le32(ch + 4);
        if (memcmp(ch, "fmt ", 4) == 0 && sz >= 16) {
            uint8_t fbuf[16];
            if (track_read_bytes(fbuf, 16) != 16) return 0;
            fmt = read_le16(fbuf + 0);
            gWavChannels = read_le16(fbuf + 2);
            gWavRate = read_le32(fbuf + 4);
            gWavBits = read_le16(fbuf + 14);
            if (sz > 16) {
                uint8_t skip[64];
                size_t rem = sz - 16;
                while (rem > 0) {
                    size_t n = rem > sizeof(skip) ? sizeof(skip) : rem;
                    if (track_read_bytes(skip, n) != n) break;
                    rem -= n;
                }
            }
        } else if (memcmp(ch, "data", 4) == 0) {
            gWavDataLeft = sz;
            break;
        } else {
            size_t skipLen = sz + (sz & 1u);
            if (gRamBuf) {
                gRamPos = (gRamPos + skipLen <= gRamSize) ? (gRamPos + skipLen) : gRamSize;
            } else if (gTrackFile) {
                fseek(gTrackFile, (long)skipLen, SEEK_CUR);
            }
        }
    }
    if (fmt != 1 || gWavDataLeft == 0 || gWavRate == 0) return 0;
    if (gWavBits != 8 && gWavBits != 16) return 0;
    if (gWavChannels != 1 && gWavChannels != 2) return 0;
    gWavPhase = 0;
    gWavLast = 0;
    return 1;
}

static int decode_wav_fill(int targetSamples) {
    if (gCurKind != TRACK_WAV || !gStageBuf) return 1;
    if (gWavDataLeft == 0) return 1;

    uint32_t stepFp = (gWavRate << 12) / MUSIC_STREAM_RATE;
    if (stepFp == 0) stepFp = (1u << 12);
    int bytesPerFrame = (int)gWavChannels * (gWavBits >> 3);

    int pushed = 0;
    uint8_t tmp[512];
    while (pushed < targetSamples && stage_free_space() > 64 && gWavDataLeft >= (size_t)bytesPerFrame) {
        size_t want = sizeof(tmp) - (sizeof(tmp) % (size_t)bytesPerFrame);
        if (want > gWavDataLeft) want = gWavDataLeft - (gWavDataLeft % (size_t)bytesPerFrame);
        if (want == 0) break;

        size_t got = track_read_bytes(tmp, want);
        if (got < (size_t)bytesPerFrame) {
            gWavDataLeft = 0;
            return 1;
        }
        gWavDataLeft -= got;

        int frames = (int)(got / (size_t)bytesPerFrame);
        for (int i = 0; i < frames; i++) {
            const uint8_t *p = tmp + i * bytesPerFrame;
            int32_t s = 0;
            if (gWavBits == 16) {
                s = (int16_t)read_le16(p);
                if (gWavChannels == 2) s = (s + (int16_t)read_le16(p + 2)) >> 1;
            } else {
                s = ((int32_t)p[0] - 128) << 8;
                if (gWavChannels == 2) s = (s + (((int32_t)p[1] - 128) << 8)) >> 1;
            }

            while (gWavPhase < (1u << 12) && stage_free_space() > 2) {
                int32_t interp = gWavLast + (((s - gWavLast) * (int32_t)gWavPhase) >> 12);
                stage_push((int16_t)interp);
                pushed++;
                gWavPhase += stepFp;
            }
            gWavPhase -= (1u << 12);
            gWavLast = (int16_t)s;
        }
    }
    return (gWavDataLeft < (size_t)bytesPerFrame) ? 1 : 0;
}

#ifdef HAVE_LIBMAD
static int decode_mp3_fill(int maxFrames) {
    if (gCurKind != TRACK_MP3 || !gMadInit || !gStageBuf) return 1;

    for (int frames = 0; frames < maxFrames && stage_free_space() > 1400; frames++) {
        if (gMadStream.buffer == NULL || gMadStream.error == MAD_ERROR_BUFLEN) {
            if (gRamBuf) {
                if (gRamPos >= gRamSize) return 1;
                mad_stream_buffer(&gMadStream, gRamBuf + gRamPos, (unsigned long)(gRamSize - gRamPos));
                gRamPos = gRamSize;
                gMadStream.error = MAD_ERROR_NONE;
            } else if (gTrackFile && gMp3InBuf) {
                size_t rem = 0;
                if (gMadStream.next_frame != NULL) {
                    rem = (size_t)(gMadStream.bufend - gMadStream.next_frame);
                    if (rem > MP3_STREAM_CHUNK - 512) rem = 0;
                    if (rem > 0) memmove(gMp3InBuf, gMadStream.next_frame, rem);
                }
                size_t rd = fread(gMp3InBuf + rem, 1, MP3_STREAM_CHUNK - rem, gTrackFile);
                if (rd == 0) return 1;
                mad_stream_buffer(&gMadStream, gMp3InBuf, (unsigned long)(rem + rd));
                gMadStream.error = MAD_ERROR_NONE;
            } else {
                return 1;
            }
        }

        if (mad_frame_decode(&gMadFrame, &gMadStream) != 0) {
            if (gMadStream.error == MAD_ERROR_BUFLEN) continue;
            if (MAD_RECOVERABLE(gMadStream.error)) {
                gMp3BadFrames++;
                if (gMp3BadFrames > 64) return 1;
                continue;
            }
            return 1;
        }

        gMp3BadFrames = 0;
        gAudioFailCount = 0;
        mad_synth_frame(&gMadSynth, &gMadFrame);
        unsigned int nsamples = gMadSynth.pcm.length;
        unsigned int sr = gMadSynth.pcm.samplerate;
        if (sr == 0 || nsamples == 0) continue;

        uint32_t stepFp = (sr << 12) / MUSIC_STREAM_RATE;
        if (stepFp == 0) stepFp = (1u << 12);
        uint8_t highRate = (sr >= 32000) ? 1 : 0;

        for (unsigned int i = 0; i < nsamples; i++) {
            int32_t s = mad_scale(gMadSynth.pcm.samples[0][i]);
            if (gMadSynth.pcm.channels > 1) {
                s = (s + mad_scale(gMadSynth.pcm.samples[1][i])) >> 1;
            }
            int32_t filt = highRate ? ((gMp3PrevSample + s) >> 1) : s;
            while (gMp3Phase < (1u << 12) && stage_free_space() > 2) {
                int32_t interp = gMp3PrevSample + (((filt - gMp3PrevSample) * (int32_t)gMp3Phase) >> 12);
                stage_push((int16_t)interp);
                gMp3Phase += stepFp;
            }
            gMp3Phase -= (1u << 12);
            gMp3PrevSample = (int16_t)s;
        }
    }
    return 0;
}
#endif

static void open_random_track(void) {
    close_current_track();
    if (gTrackCount == 0) return;

    gMusicRng = gMusicRng * 1664525u + 1013904223u;
    int avail[MAX_TRACKS];
    int n = 0;
    for (int i = 0; i < MAX_TRACKS; i++) {
        if (gTrackExists[i]) avail[n++] = i;
    }
    if (n == 0) return;

    int pick = avail[gMusicRng % (uint32_t)n];
    if (n > 1 && pick == gCurrentTrack) {
        pick = avail[(gMusicRng + 1u) % (uint32_t)n];
    }
    gCurrentTrack = pick;

    FILE *f = fopen(gTrackPaths[pick], "rb");
    if (!f) return;

    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (isDSiMode() && sz > 0 && (unsigned long)sz <= MAX_RAM_TRACK_BYTES) {
        gRamBuf = (uint8_t *)malloc((size_t)sz);
        if (gRamBuf) {
            size_t rd = fread(gRamBuf, 1, (size_t)sz, f);
            fclose(f);
            gRamSize = rd;
            gRamPos = 0;
            f = NULL;
        }
    }
    if (f) {
        gTrackFile = f;
    }

    if (pick < 3) {
        if (!init_wav_header()) {
            close_current_track();
            return;
        }
        gCurKind = TRACK_WAV;
        gAudioFailCount = 0;
    } else {
#ifdef HAVE_LIBMAD
        gCurKind = TRACK_MP3;
        mad_stream_init(&gMadStream);
        mad_frame_init(&gMadFrame);
        mad_synth_init(&gMadSynth);
        gMadInit = 1;

        if (gRamBuf) {
            if (gRamSize > 128 && memcmp(gRamBuf + gRamSize - 128, "TAG", 3) == 0) {
                gRamSize -= 128;
            }
            gRamPos = skip_id3_and_find_sync(gRamBuf, gRamSize);
        } else if (gTrackFile) {
            uint8_t id3[10];
            if (fread(id3, 1, 10, gTrackFile) == 10 && id3[0] == 'I' && id3[1] == 'D' && id3[2] == '3') {
                uint32_t tagSz = (((uint32_t)(id3[6] & 0x7Fu)) << 21) |
                                 (((uint32_t)(id3[7] & 0x7Fu)) << 14) |
                                 (((uint32_t)(id3[8] & 0x7Fu)) << 7) |
                                 ((uint32_t)(id3[9] & 0x7Fu));
                if (id3[5] & 0x10u) tagSz += 10u;
                fseek(gTrackFile, (long)(10u + tagSz), SEEK_SET);
            } else {
                fseek(gTrackFile, 0, SEEK_SET);
            }
        }
#else
        close_current_track();
#endif
    }
}

static void pump_decoder(int maxSteps) {
    if (gAudioFailCount >= 6 || gCurKind == TRACK_NONE) return;
    int ended = 0;
    if (gCurKind == TRACK_WAV) {
        ended = decode_wav_fill(maxSteps * 512);
    }
#ifdef HAVE_LIBMAD
    else if (gCurKind == TRACK_MP3) {
        ended = decode_mp3_fill(maxSteps);
    }
#endif
    else {
        ended = 1;
    }

    if (ended) {
        gAudioFailCount++;
        if (gAudioFailCount < 6) {
            open_random_track();
        } else {
            close_current_track();
        }
    }
}

static void fill_dma_slice(int halfIdx, uint32_t offset, uint32_t count) {
    int16_t *dst = &gDmaBuf[halfIdx * MUSIC_HALF_SAMPLES + offset];
    for (uint32_t i = 0; i < count; i++) {
        if (stage_used() == 0 && gCurKind != TRACK_NONE && gAudioFailCount < 6) {
            pump_decoder(2);
        }
        dst[i] = stage_pop();
    }
    DC_FlushRange(dst, count * sizeof(int16_t));
}

static void start_hw_playback(void) {
    if (gSoundCh >= 0) {
        soundKill(gSoundCh);
        gSoundCh = -1;
    }
    TIMER2_CR = 0;
    gStageRead = gStageWrite = 0;
    memset(gDmaBuf, 0, MUSIC_RING_SAMPLES * sizeof(int16_t));

    // Pre-fill both halves before starting hardware DMA loop
    for (uint32_t pos = 0; pos < MUSIC_HALF_SAMPLES; pos += 1024) {
        fill_dma_slice(0, pos, 1024);
    }
    for (uint32_t pos = 0; pos < MUSIC_HALF_SAMPLES; pos += 1024) {
        fill_dma_slice(1, pos, 1024);
    }

    gPlayingHalf = 0;
    gFillHalf = -1;
    gFillPos = 0;
    gTickAccum = 0;
    TIMER2_DATA = 0;
    TIMER2_CR = TIMER_ENABLE | TIMER_DIV_1024;
    gLastTimer2 = TIMER2_DATA;

    gSoundCh = soundPlaySample(
        gDmaBuf,
        SoundFormat_16Bit,
        MUSIC_RING_SAMPLES * sizeof(int16_t),
        MUSIC_STREAM_RATE,
        gMuted ? 0 : 110,
        64,
        true,
        0
    );
    gStreamActive = (gSoundCh >= 0) ? 1 : 0;
}

void music_init(uint32_t seed) {
    gMusicRng = seed ? seed : 0x55AA1234u;
    gTrackCount = 0;
    gAudioFailCount = 0;
    gStreamActive = 0;
    gSoundCh = -1;
    memset(gTrackExists, 0, sizeof(gTrackExists));

    if (!textures_ensure_fat()) return;

    for (int t = 0; t < MAX_TRACKS; t++) {
        for (int p = 0; p < 4; p++) {
            snprintf(gTrackPaths[t], sizeof(gTrackPaths[t]), "%s%s", MUSIC_PREFIXES[p], TRACK_CANDIDATES[t]);
            FILE *f = fopen(gTrackPaths[t], "rb");
            if (f) {
                fclose(f);
                gTrackExists[t] = 1;
                gTrackCount++;
                break;
            }
        }
    }

    if (gTrackCount == 0) return;

    gDmaBuf = (int16_t *)calloc(MUSIC_RING_SAMPLES, sizeof(int16_t));
    gStageBuf = (int16_t *)calloc(MUSIC_STAGE_SAMPLES, sizeof(int16_t));
    if (!gDmaBuf || !gStageBuf) return;

#ifdef HAVE_LIBMAD
    if (!gMp3InBuf) {
        gMp3InBuf = (uint8_t *)malloc(MP3_STREAM_CHUNK);
    }
#endif

    soundEnable();
    open_random_track();
    if (gCurKind != TRACK_NONE) {
        start_hw_playback();
    }
}

void music_update(void) {
    if (!gStreamActive || gSoundCh < 0 || !gDmaBuf) return;
    if (gPaused || gMuted) return;

    // Top up software decode queue incrementally (1 MP3 frame / 512 WAV samples)
    if (stage_used() < (MUSIC_STAGE_SAMPLES - 2048)) {
        pump_decoder(1);
    }

    uint16_t now = TIMER2_DATA;
    gTickAccum += (uint16_t)(now - gLastTimer2);
    gLastTimer2 = now;

    uint32_t hwSamples = gTickAccum >> 1;
    uint8_t hwHalf = (uint8_t)((hwSamples / MUSIC_HALF_SAMPLES) & 1u);

    if (hwHalf != gPlayingHalf) {
        gFillHalf = (int8_t)gPlayingHalf;
        gFillPos = 0;
        gPlayingHalf = hwHalf;
    }

    if (gFillHalf >= 0 && gFillPos < MUSIC_HALF_SAMPLES) {
        uint32_t chunk = MUSIC_HALF_SAMPLES - gFillPos;
        if (chunk > 1024) chunk = 1024;
        fill_dma_slice(gFillHalf, gFillPos, chunk);
        gFillPos += chunk;
        if (gFillPos >= MUSIC_HALF_SAMPLES) {
            gFillHalf = -1;
        }
    }
}

void music_set_paused(uint8_t paused) {
    uint8_t next = paused ? 1 : 0;
    if (next == gPaused) return;
    gPaused = next;
    if (gSoundCh >= 0) {
        if (gPaused) {
            soundPause(gSoundCh);
            TIMER2_CR = 0;
        } else {
            gLastTimer2 = TIMER2_DATA;
            TIMER2_CR = TIMER_ENABLE | TIMER_DIV_1024;
            soundResume(gSoundCh);
        }
    }
}

void music_toggle_mute(void) {
    gMuted = !gMuted;
    if (gSoundCh >= 0) {
        soundSetVolume(gSoundCh, gMuted ? 0 : 110);
    }
}

void music_next_random(void) {
    if (gTrackCount > 0 && gDmaBuf && gStageBuf) {
        gAudioFailCount = 0;
        open_random_track();
        if (gCurKind != TRACK_NONE) {
            start_hw_playback();
        }
    }
}

uint8_t music_is_muted(void) {
    return gMuted;
}

uint8_t music_has_tracks(void) {
    return gTrackCount > 0 ? 1 : 0;
}

const char *music_status_label(void) {
    if (gTrackCount == 0) return "SIN PISTAS SD";
    if (gMuted) return "SILENCIADA";
#ifndef HAVE_LIBMAD
    if (gCurrentTrack >= 3) return "FALTA LIBMAD";
#endif
    if (gAudioFailCount >= 6) return "ERROR AUDIO SD";
    if (gCurrentTrack >= 0 && gCurrentTrack < MAX_TRACKS) return TRACK_CANDIDATES[gCurrentTrack];
    return "AUDIO LISTO";
}
