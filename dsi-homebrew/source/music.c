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
// Uses TIMER0 (/1024 = 32,728.498 Hz = 2.000x sample clock) with VBlank fallback
#define MUSIC_STREAM_RATE   16364u
#define MUSIC_RING_SAMPLES  32768u
#define MUSIC_HALF_SAMPLES  (MUSIC_RING_SAMPLES / 2u)
#define MUSIC_STAGE_SAMPLES 16384u
#define MP3_STREAM_CHUNK    8192u
#define MAX_RAM_TRACK_BYTES (2u * 1024u * 1024u)
#define MAX_TRACKS          10
#define SFX_COUNT           10
#define SFX_MAX_SAMPLES     (MUSIC_STREAM_RATE * 2u)
#define SFX_WIND_MAX_SAMPLES (MUSIC_STREAM_RATE * 6u)
#define SFX_AMB_MAX_SAMPLES  (MUSIC_STREAM_RATE * 4u)

static const char *TRACK_CANDIDATES[MAX_TRACKS] = {
    "1.wav", "2.wav", "3.wav", "4.wav", "5.wav",
    "1.mp3", "2.mp3", "3.mp3", "4.mp3", "5.mp3"
};
static const char *MUSIC_PREFIXES[4] = {
    "sd:/EMPDS/music/", "fat:/EMPDS/music/", "EMPDS/music/", "/EMPDS/music/"
};

static const char *SFX_SUBDIRS[1] = {
    "EMPDS/sfx/"
};
static const char *SD_ROOTS[4] = {
    "sd:/", "fat:/", "", "/"
};

typedef enum {
    TRACK_NONE = 0,
    TRACK_WAV  = 1,
    TRACK_MP3  = 2
} TrackKind;

typedef struct {
    int16_t *samples;
    uint32_t bytes;
} SfxSample;

static uint8_t gTrackExists[MAX_TRACKS];
static char gTrackPaths[MAX_TRACKS][64];
static int gTrackCount = 0;
static int gCurrentTrack = -1;
static TrackKind gCurKind = TRACK_NONE;

static uint8_t gHasMenuTrack = 0;
static uint8_t gMenuTrackIsMp3 = 1;
static char gMenuTrackPath[64];

static uint8_t gHasStartTrack = 0;
static uint8_t gStartTrackIsMp3 = 1;
static char gStartTrackPath[64];

static MusicMode gMusicMode = MUSIC_MODE_MENU;
static uint32_t gTrackDecodedSamples = 0;
static uint32_t gMatchClockSamples = 0;
static uint32_t gWaitSamples = 0;
static uint8_t gForceTrack3 = 0;
static uint8_t gClockSub = 0;

static SfxSample gSfx[SFX_COUNT];
static int gLastSfxCh[SFX_COUNT] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
static int gWindCh = -1;
static int gRandAmbCh = -1;
static uint32_t gRandAmbSamplesLeft = 0;
static uint32_t gAmbCooldownSamples = MUSIC_STREAM_RATE * 6u;
static uint8_t gLastAmbWas7 = 0;

static uint8_t gMuted = 0;
static uint8_t gPaused = 0;
static uint8_t gStreamActive = 0;
static uint8_t gAudioFailCount = 0;
static uint32_t gMusicRng = 0x55AA1234u;

static int16_t *gDmaBuf = NULL;
static uint8_t *gDmaBufRaw = NULL;
static int16_t *gStageBuf = NULL;
static uint32_t gStageRead = 0;
static uint32_t gStageWrite = 0;

static int gSoundCh = -1;
static uint16_t gLastTimer0 = 0;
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

static void open_active_track(void);
static void start_hw_playback(void);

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
                gTrackDecodedSamples++;
                gWavPhase += stepFp;
            }
            gWavPhase -= (1u << 12);
            gWavLast = (int16_t)s;
        }
    }
    if (pushed > 0) gAudioFailCount = 0;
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
            gMp3BadFrames++;
            if (gMp3BadFrames > 4096) return 1;
            if (!MAD_RECOVERABLE(gMadStream.error)) {
                if (gMadStream.next_frame != NULL && gMadStream.next_frame + 1 < gMadStream.bufend) {
                    gMadStream.next_frame++;
                } else if (!gRamBuf) {
                    gMadStream.error = MAD_ERROR_BUFLEN;
                } else {
                    return 1;
                }
            }
            continue;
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
                gTrackDecodedSamples++;
                gMp3Phase += stepFp;
            }
            gMp3Phase -= (1u << 12);
            gMp3PrevSample = (int16_t)s;
        }
    }
    return 0;
}
#endif

static void open_active_track(void) {
    close_current_track();
    gTrackDecodedSamples = 0;

    const char *path = NULL;
    uint8_t isMp3 = 0;

    if (gMusicMode == MUSIC_MODE_MENU) {
        if (!gHasMenuTrack) return;
        path = gMenuTrackPath;
        isMp3 = gMenuTrackIsMp3;
        gCurrentTrack = -1;
    } else if (gMusicMode == MUSIC_MODE_START) {
        if (!gHasStartTrack) {
            gMusicMode = MUSIC_MODE_GAME;
            uint32_t target30 = MUSIC_STREAM_RATE * 30u;
            gWaitSamples = (gMatchClockSamples < target30) ? (target30 - gMatchClockSamples) : 0u;
            gForceTrack3 = 1;
            if (gWaitSamples > 0) return;
            open_active_track();
            return;
        }
        path = gStartTrackPath;
        isMp3 = gStartTrackIsMp3;
        gCurrentTrack = -1;
    } else {
        if (gTrackCount == 0) return;

        int pick = -1;
        if (gForceTrack3) {
            gForceTrack3 = 0;
            if (gTrackExists[6]) pick = 6;       // 3.mp3
            else if (gTrackExists[2]) pick = 2;  // 3.wav
        }
        if (pick < 0) {
            gMusicRng = gMusicRng * 1664525u + 1013904223u;
            int avail[MAX_TRACKS];
            int n = 0;
            for (int i = 0; i < MAX_TRACKS; i++) {
                if (gTrackExists[i]) avail[n++] = i;
            }
            if (n == 0) return;

            pick = avail[gMusicRng % (uint32_t)n];
            if (n > 1 && pick == gCurrentTrack) {
                pick = avail[(gMusicRng + 1u) % (uint32_t)n];
            }
        }
        gCurrentTrack = pick;
        path = gTrackPaths[pick];
        isMp3 = (pick >= 5) ? 1 : 0;
    }

    FILE *f = fopen(path, "rb");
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

    if (!isMp3) {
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
                if (sz > 0 && (long)(10u + tagSz) < sz) {
                    fseek(gTrackFile, (long)(10u + tagSz), SEEK_SET);
                } else {
                    fseek(gTrackFile, 0, SEEK_SET);
                }
            } else {
                fseek(gTrackFile, 0, SEEK_SET);
            }
        }
#else
        close_current_track();
#endif
    }
}

static void preload_sfx_slot(SfxId id, const char *baseLower, const char *baseUpper, int rootIdx) {
    char path[96];
    const char *extsMp3First[2] = {".mp3", ".wav"};
    const char *extsWavFirst[2] = {".wav", ".mp3"};
    const char **exts = (id >= SFX_SHEEP) ? extsWavFirst : extsMp3First;
    FILE *f = NULL;
    int isMp3 = 0;

    int rStart = (rootIdx >= 0 && rootIdx < 4) ? rootIdx : 0;
    int rEnd   = (rootIdx >= 0 && rootIdx < 4) ? (rootIdx + 1) : 4;

    for (int e = 0; e < 2 && !f; e++) {
        for (int s = 0; s < 1 && !f; s++) {
            for (int r = rStart; r < rEnd && !f; r++) {
                snprintf(path, sizeof(path), "%s%s%s%s", SD_ROOTS[r], SFX_SUBDIRS[s], baseLower, exts[e]);
                f = fopen(path, "rb");
                if (!f) {
                    snprintf(path, sizeof(path), "%s%s%s%s", SD_ROOTS[r], SFX_SUBDIRS[s], baseUpper, exts[e]);
                    f = fopen(path, "rb");
                }
                if (f) isMp3 = (strcmp(exts[e], ".mp3") == 0);
            }
        }
    }
    if (!f) return;

    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) {
        fclose(f);
        return;
    }

    uint32_t maxSamples = SFX_MAX_SAMPLES;
    if (id == SFX_AMBIENT_WIND) maxSamples = SFX_WIND_MAX_SAMPLES;
    else if (id == SFX_AMBIENT_FR3 || id == SFX_AMBIENT_FR7) maxSamples = SFX_AMB_MAX_SAMPLES;

    int16_t *pcm = (int16_t *)malloc(maxSamples * sizeof(int16_t));
    if (!pcm) {
        fclose(f);
        return;
    }
    uint32_t outSamples = 0;

    if (!isMp3) {
        // Stream WAV directly from FILE* so large WAVs (>256KB) decode with zero RAM spike
        gRamBuf = NULL;
        gRamSize = 0;
        gRamPos = 0;
        gTrackFile = f;
        if (init_wav_header()) {
            uint32_t stepFp = (gWavRate << 12) / MUSIC_STREAM_RATE;
            if (stepFp == 0) stepFp = (1u << 12);
            int bpf = (int)gWavChannels * (gWavBits >> 3);
            uint8_t tmp[512];
            while (outSamples < maxSamples && gWavDataLeft >= (size_t)bpf) {
                size_t want = sizeof(tmp) - (sizeof(tmp) % (size_t)bpf);
                if (want > gWavDataLeft) want = gWavDataLeft - (gWavDataLeft % (size_t)bpf);
                if (want == 0) break;
                size_t got = fread(tmp, 1, want, f);
                if (got < (size_t)bpf) break;
                gWavDataLeft -= got;
                int frames = (int)(got / (size_t)bpf);
                for (int i = 0; i < frames && outSamples < maxSamples; i++) {
                    const uint8_t *p = tmp + i * bpf;
                    int32_t s = (gWavBits == 16) ? (int16_t)read_le16(p) : (((int32_t)p[0] - 128) << 8);
                    if (gWavChannels == 2) {
                        int32_t s2 = (gWavBits == 16) ? (int16_t)read_le16(p + 2) : (((int32_t)p[1] - 128) << 8);
                        s = (s + s2) >> 1;
                    }
                    while (gWavPhase < (1u << 12) && outSamples < maxSamples) {
                        pcm[outSamples++] = (int16_t)(gWavLast + (((s - gWavLast) * (int32_t)gWavPhase) >> 12));
                        gWavPhase += stepFp;
                    }
                    gWavPhase -= (1u << 12);
                    gWavLast = (int16_t)s;
                }
            }
        }
        gTrackFile = NULL;
        gWavDataLeft = 0;
        fclose(f);
    } else {
        if ((unsigned long)sz > 1048576u) {
            fclose(f);
            free(pcm);
            return;
        }
        uint8_t *raw = (uint8_t *)malloc((size_t)sz);
        if (!raw) {
            fclose(f);
            free(pcm);
            return;
        }
        size_t rd = fread(raw, 1, (size_t)sz, f);
        fclose(f);
        if (rd > 0) {
#ifdef HAVE_LIBMAD
            size_t dataSize = rd;
            if (dataSize > 128 && memcmp(raw + dataSize - 128, "TAG", 3) == 0) dataSize -= 128;
            size_t startOff = skip_id3_and_find_sync(raw, dataSize);
            if (startOff < dataSize) {
                mad_stream_init(&gMadStream);
                mad_frame_init(&gMadFrame);
                mad_synth_init(&gMadSynth);
                mad_stream_buffer(&gMadStream, raw + startOff, (unsigned long)(dataSize - startOff));
                uint32_t phase = 0;
                int16_t prev = 0;
                uint16_t bad = 0;
                while (outSamples < maxSamples) {
                    if (mad_frame_decode(&gMadFrame, &gMadStream) != 0) {
                        if (gMadStream.error == MAD_ERROR_BUFLEN) break;
                        if (MAD_RECOVERABLE(gMadStream.error) && ++bad <= 32) continue;
                        break;
                    }
                    bad = 0;
                    mad_synth_frame(&gMadSynth, &gMadFrame);
                    unsigned int n = gMadSynth.pcm.length;
                    unsigned int sr = gMadSynth.pcm.samplerate;
                    if (sr == 0 || n == 0) continue;
                    uint32_t stepFp = (sr << 12) / MUSIC_STREAM_RATE;
                    if (stepFp == 0) stepFp = (1u << 12);
                    for (unsigned int i = 0; i < n && outSamples < maxSamples; i++) {
                        int32_t s = mad_scale(gMadSynth.pcm.samples[0][i]);
                        if (gMadSynth.pcm.channels > 1) s = (s + mad_scale(gMadSynth.pcm.samples[1][i])) >> 1;
                        while (phase < (1u << 12) && outSamples < maxSamples) {
                            pcm[outSamples++] = (int16_t)(prev + (((s - prev) * (int32_t)phase) >> 12));
                            phase += stepFp;
                        }
                        phase -= (1u << 12);
                        prev = (int16_t)s;
                    }
                }
                mad_synth_finish(&gMadSynth);
                mad_frame_finish(&gMadFrame);
                mad_stream_finish(&gMadStream);
            }
#endif
        }
        free(raw);
    }

    outSamples &= ~1u; // Keep 32-bit word alignment for DS DMA sound
    if (outSamples < 64) {
        free(pcm);
        return;
    }

    int16_t *shrunk = (int16_t *)realloc(pcm, outSamples * sizeof(int16_t));
    gSfx[id].samples = shrunk ? shrunk : pcm;
    gSfx[id].bytes = outSamples * (uint32_t)sizeof(int16_t);
    DC_FlushRange(gSfx[id].samples, gSfx[id].bytes);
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
        if (gTrackDecodedSamples > 0) gAudioFailCount = 0;
        else gAudioFailCount++;

        close_current_track();

        if (gMusicMode == MUSIC_MODE_MENU) {
            if (gAudioFailCount < 6) {
                open_active_track();
            }
        } else if (gMusicMode == MUSIC_MODE_START) {
            gMusicMode = MUSIC_MODE_GAME;
            uint32_t target30 = MUSIC_STREAM_RATE * 30u;
            gWaitSamples = (gMatchClockSamples < target30) ? (target30 - gMatchClockSamples) : 0u;
            gForceTrack3 = 1;
            if (gWaitSamples == 0 && gTrackCount > 0 && gAudioFailCount < 6) {
                open_active_track();
            }
        } else {
            if (gTrackCount > 0 && gAudioFailCount < 6) {
                gMusicRng = gMusicRng * 1664525u + 1013904223u;
                uint32_t gapSec = 50u + (gMusicRng % 41u);
                gWaitSamples = gapSec * MUSIC_STREAM_RATE;
            }
        }

        if (gCurKind != TRACK_NONE && stage_free_space() > 2600) {
            if (gCurKind == TRACK_WAV) (void)decode_wav_fill(512);
#ifdef HAVE_LIBMAD
            else if (gCurKind == TRACK_MP3) (void)decode_mp3_fill(2);
#endif
        }
    }
}

static void fill_dma_slice(int halfIdx, uint32_t offset, uint32_t count) {
    int16_t *dst = &gDmaBuf[halfIdx * MUSIC_HALF_SAMPLES + offset];
    for (uint32_t i = 0; i < count; i++) {
        if (stage_used() == 0 && gCurKind != TRACK_NONE && gAudioFailCount < 6) {
            pump_decoder(6);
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
    gStageRead = gStageWrite = 0;
    memset(gDmaBuf, 0, MUSIC_RING_SAMPLES * sizeof(int16_t));

    // Pre-fill both halves (2.0 seconds total) before starting hardware DMA loop
    for (uint32_t pos = 0; pos < MUSIC_HALF_SAMPLES; pos += 2048) {
        fill_dma_slice(0, pos, 2048);
    }
    for (uint32_t pos = 0; pos < MUSIC_HALF_SAMPLES; pos += 2048) {
        fill_dma_slice(1, pos, 2048);
    }

    gPlayingHalf = 0;
    gFillHalf = -1;
    gFillPos = 0;
    gTickAccum = 0;
    TIMER0_CR = 0;
    TIMER0_DATA = 0;
    TIMER0_CR = TIMER_ENABLE | TIMER_DIV_1024;
    gLastTimer0 = TIMER0_DATA;

    gSoundCh = soundPlaySample(
        gDmaBuf,
        SoundFormat_16Bit,
        MUSIC_RING_SAMPLES * sizeof(int16_t),
        MUSIC_STREAM_RATE,
        gMuted ? 0 : 104,
        64,
        true,
        0
    );
    gStreamActive = (gSoundCh >= 0) ? 1 : 0;
}

static void start_wind_ambience(void) {
    if (gWindCh >= 0 || gPaused) return;
    if (!gSfx[SFX_AMBIENT_WIND].samples || gSfx[SFX_AMBIENT_WIND].bytes == 0) return;
    if (gMusicMode != MUSIC_MODE_START && gMusicMode != MUSIC_MODE_GAME) return;
    gWindCh = soundPlaySample(
        gSfx[SFX_AMBIENT_WIND].samples,
        SoundFormat_16Bit,
        gSfx[SFX_AMBIENT_WIND].bytes,
        MUSIC_STREAM_RATE,
        gMuted ? 0 : 42,
        64,
        true,
        0
    );
}

static void stop_ambience(void) {
    if (gWindCh >= 0) {
        soundKill(gWindCh);
        gWindCh = -1;
    }
    if (gRandAmbCh >= 0) {
        soundKill(gRandAmbCh);
        gRandAmbCh = -1;
    }
    gRandAmbSamplesLeft = 0;
}

void music_init(uint32_t seed) {
    gMusicRng = seed ? seed : 0x55AA1234u;
    gTrackCount = 0;
    gAudioFailCount = 0;
    gStreamActive = 0;
    gSoundCh = -1;
    gWindCh = -1;
    gRandAmbCh = -1;
    gRandAmbSamplesLeft = 0;
    gAmbCooldownSamples = MUSIC_STREAM_RATE * 6u;
    gWaitSamples = 0;
    gMatchClockSamples = 0;
    gForceTrack3 = 0;
    gClockSub = 0;
    memset(gTrackExists, 0, sizeof(gTrackExists));
    memset(gSfx, 0, sizeof(gSfx));
    for (int i = 0; i < SFX_COUNT; i++) gLastSfxCh[i] = -1;

    if (!textures_ensure_fat()) return;

    int foundRoot = -1;
    int pEnd = 4;
    for (int t = 0; t < MAX_TRACKS; t++) {
        int pStart = (foundRoot >= 0) ? foundRoot : 0;
        pEnd = (foundRoot >= 0) ? (foundRoot + 1) : 4;
        for (int p = pStart; p < pEnd; p++) {
            snprintf(gTrackPaths[t], sizeof(gTrackPaths[t]), "%s%s", MUSIC_PREFIXES[p], TRACK_CANDIDATES[t]);
            FILE *f = fopen(gTrackPaths[t], "rb");
            if (f) {
                fclose(f);
                gTrackExists[t] = 1;
                gTrackCount++;
                foundRoot = p;
                break;
            }
        }
    }

    // Scan in.mp3 / in.wav menu intro music
    gHasMenuTrack = 0;
    {
        static const char *menuNames[4] = {"in.mp3", "IN.mp3", "in.wav", "IN.wav"};
        static const char *menuDirs[2]  = {"EMPDS/music/", "EMPDS/"};
        int rStart = (foundRoot >= 0) ? foundRoot : 0;
        int rEnd   = (foundRoot >= 0) ? (foundRoot + 1) : 4;
        for (int m = 0; m < 4 && !gHasMenuTrack; m++) {
            for (int d = 0; d < 2 && !gHasMenuTrack; d++) {
                for (int r = rStart; r < rEnd && !gHasMenuTrack; r++) {
                    snprintf(gMenuTrackPath, sizeof(gMenuTrackPath), "%s%s%s", SD_ROOTS[r], menuDirs[d], menuNames[m]);
                    FILE *f = fopen(gMenuTrackPath, "rb");
                    if (f) {
                        fclose(f);
                        gHasMenuTrack = 1;
                        gMenuTrackIsMp3 = (m < 2) ? 1 : 0;
                        if (foundRoot < 0) foundRoot = r;
                    }
                }
            }
        }
    }

    // Scan start.mp3 / start.wav
    gHasStartTrack = 0;
    {
        static const char *startNames[4] = {"start.mp3", "START.mp3", "start.wav", "START.wav"};
        static const char *startDirs[2]  = {"EMPDS/music/", "EMPDS/"};
        int rStart = (foundRoot >= 0) ? foundRoot : 0;
        int rEnd   = (foundRoot >= 0) ? (foundRoot + 1) : 4;
        for (int m = 0; m < 4 && !gHasStartTrack; m++) {
            for (int d = 0; d < 2 && !gHasStartTrack; d++) {
                for (int r = rStart; r < rEnd && !gHasStartTrack; r++) {
                    snprintf(gStartTrackPath, sizeof(gStartTrackPath), "%s%s%s", SD_ROOTS[r], startDirs[d], startNames[m]);
                    FILE *f = fopen(gStartTrackPath, "rb");
                    if (f) {
                        fclose(f);
                        gHasStartTrack = 1;
                        gStartTrackIsMp3 = (m < 2) ? 1 : 0;
                        if (foundRoot < 0) foundRoot = r;
                    }
                }
            }
        }
    }

    // Preload all SFX strictly from EMPDS/sfx/
    preload_sfx_slot(SFX_ATTACK,       "a",      "A",      foundRoot);
    preload_sfx_slot(SFX_ORDER,        "y",      "Y",      foundRoot);
    preload_sfx_slot(SFX_COMPLETE,     "l",      "L",      foundRoot);
    preload_sfx_slot(SFX_ENTITY,       "e",      "E",      foundRoot);
    preload_sfx_slot(SFX_SHEEP,        "oveja",  "OVEJA",  foundRoot);
    preload_sfx_slot(SFX_COW,          "vaca",   "VACA",   foundRoot);
    preload_sfx_slot(SFX_DEER,         "ciervo", "CIERVO", foundRoot);
    preload_sfx_slot(SFX_AMBIENT_WIND, "wind",   "WIND",   foundRoot);
    preload_sfx_slot(SFX_AMBIENT_FR3,  "fr3",    "FR3",    foundRoot);
    preload_sfx_slot(SFX_AMBIENT_FR7,  "fr7",    "FR7",    foundRoot);

    uint8_t hasSfx = 0;
    for (int i = 0; i < SFX_COUNT; i++) {
        if (gSfx[i].samples) hasSfx = 1;
    }
    uint8_t hasAnyMusic = (gTrackCount > 0 || gHasMenuTrack || gHasStartTrack) ? 1 : 0;
    if (!hasAnyMusic && !hasSfx) return;

    soundEnable();
    TIMER0_CR = 0;
    TIMER0_DATA = 0;
    TIMER0_CR = TIMER_ENABLE | TIMER_DIV_1024;
    gLastTimer0 = TIMER0_DATA;
    if (!hasAnyMusic) return;

    gDmaBufRaw = (uint8_t *)calloc(MUSIC_RING_SAMPLES * sizeof(int16_t) + 64u, 1);
    gStageBuf = (int16_t *)calloc(MUSIC_STAGE_SAMPLES, sizeof(int16_t));
    if (!gDmaBufRaw || !gStageBuf) return;
    gDmaBuf = (int16_t *)(((uintptr_t)gDmaBufRaw + 31u) & ~(uintptr_t)31u);

#ifdef HAVE_LIBMAD
    if (!gMp3InBuf) {
        gMp3InBuf = (uint8_t *)malloc(MP3_STREAM_CHUNK);
    }
#endif

    gMusicMode = MUSIC_MODE_MENU;
    open_active_track();
    if (gCurKind != TRACK_NONE) {
        start_hw_playback();
    }
}

void music_update(void) {
    if (gPaused) return;

    uint16_t now = TIMER0_DATA;
    uint16_t dt = (uint16_t)(now - gLastTimer0);
    gLastTimer0 = now;
    if (dt == 0 || dt > 12000u) {
        dt = 547u;
    }

    uint32_t comb = (uint32_t)dt + (uint32_t)gClockSub;
    uint32_t advSamples = comb >> 1;
    gClockSub = (uint8_t)(comb & 1u);

    if (gMusicMode == MUSIC_MODE_START || gMusicMode == MUSIC_MODE_GAME) {
        if (gMatchClockSamples < (MUSIC_STREAM_RATE * 3600u)) {
            gMatchClockSamples += advSamples;
        }
        if (gWindCh < 0) start_wind_ambience();
    }

    // Mutually exclusive fr3.wav / fr7.wav ambient scheduler during match
    if (gRandAmbSamplesLeft > 0) {
        if (gRandAmbSamplesLeft > advSamples) {
            gRandAmbSamplesLeft -= advSamples;
        } else {
            gRandAmbSamplesLeft = 0;
            gRandAmbCh = -1;
        }
    } else if (gMusicMode == MUSIC_MODE_GAME && !gMuted &&
               (gSfx[SFX_AMBIENT_FR3].samples || gSfx[SFX_AMBIENT_FR7].samples)) {
        if (gAmbCooldownSamples > advSamples) {
            gAmbCooldownSamples -= advSamples;
        } else {
            gMusicRng = gMusicRng * 1664525u + 1013904223u;
            SfxId pick = SFX_AMBIENT_FR3;
            if (gSfx[SFX_AMBIENT_FR3].samples && gSfx[SFX_AMBIENT_FR7].samples) {
                pick = ((gMusicRng >> 16) & 1u) ? SFX_AMBIENT_FR7 : SFX_AMBIENT_FR3;
                if ((pick == SFX_AMBIENT_FR7) == (gLastAmbWas7 != 0) && ((gMusicRng >> 8) & 3u) != 0) {
                    pick = (pick == SFX_AMBIENT_FR7) ? SFX_AMBIENT_FR3 : SFX_AMBIENT_FR7;
                }
            } else if (gSfx[SFX_AMBIENT_FR7].samples) {
                pick = SFX_AMBIENT_FR7;
            }
            gLastAmbWas7 = (pick == SFX_AMBIENT_FR7) ? 1 : 0;
            gRandAmbCh = soundPlaySample(
                gSfx[pick].samples,
                SoundFormat_16Bit,
                gSfx[pick].bytes,
                MUSIC_STREAM_RATE,
                76,
                64,
                false,
                0
            );
            if (gRandAmbCh >= 0) {
                gRandAmbSamplesLeft = (gSfx[pick].bytes >> 1) + (MUSIC_STREAM_RATE >> 2);
            }
            gAmbCooldownSamples = (12u + (gMusicRng % 19u)) * MUSIC_STREAM_RATE;
        }
    }

    if (gCurKind == TRACK_NONE && gMusicMode == MUSIC_MODE_GAME && gWaitSamples > 0) {
        if (gWaitSamples > advSamples) {
            gWaitSamples -= advSamples;
        } else {
            gWaitSamples = 0;
            if (gTrackCount > 0 && gAudioFailCount < 6) {
                open_active_track();
                if (gCurKind != TRACK_NONE) {
                    start_hw_playback();
                    return;
                }
            }
        }
    }

    if (!gStreamActive || gSoundCh < 0 || !gDmaBuf || gMuted) return;

    if (stage_used() < (MUSIC_STAGE_SAMPLES - 2600) && gCurKind != TRACK_NONE) {
        pump_decoder(5);
    }

    gTickAccum += dt;
    uint32_t hwSamples = gTickAccum >> 1;
    uint8_t hwHalf = (uint8_t)((hwSamples / MUSIC_HALF_SAMPLES) & 1u);

    if (hwHalf != gPlayingHalf) {
        gFillHalf = (int8_t)gPlayingHalf;
        gFillPos = 0;
        gPlayingHalf = hwHalf;
    }

    if (gFillHalf >= 0 && gFillPos < MUSIC_HALF_SAMPLES) {
        uint32_t chunk = MUSIC_HALF_SAMPLES - gFillPos;
        if (chunk > 4096) chunk = 4096;
        fill_dma_slice(gFillHalf, gFillPos, chunk);
        gFillPos += chunk;
        if (gFillPos >= MUSIC_HALF_SAMPLES) {
            gFillHalf = -1;
        }
    }
}

void music_play_sfx(SfxId id) {
    if ((int)id < 0 || (int)id >= SFX_AMBIENT_WIND) return;
    if (gPaused) return;
    if (!gSfx[id].samples || gSfx[id].bytes == 0) return;

    if (gLastSfxCh[id] >= 0 && gLastSfxCh[id] != gSoundCh &&
        gLastSfxCh[id] != gWindCh && gLastSfxCh[id] != gRandAmbCh) {
        soundKill(gLastSfxCh[id]);
    }
    int ch = soundPlaySample(
        gSfx[id].samples,
        SoundFormat_16Bit,
        gSfx[id].bytes,
        MUSIC_STREAM_RATE,
        127,
        64,
        false,
        0
    );
    if (ch == gWindCh || ch == gRandAmbCh) return;
    gLastSfxCh[id] = ch;
}

void music_set_paused(uint8_t paused) {
    uint8_t next = paused ? 1 : 0;
    if (next == gPaused) return;
    gPaused = next;
    if (gPaused) {
        if (gSoundCh >= 0) soundPause(gSoundCh);
        if (gWindCh >= 0) soundPause(gWindCh);
        if (gRandAmbCh >= 0) soundPause(gRandAmbCh);
        TIMER0_CR = 0;
    } else {
        TIMER0_DATA = 0;
        TIMER0_CR = TIMER_ENABLE | TIMER_DIV_1024;
        gLastTimer0 = TIMER0_DATA;
        if (gSoundCh >= 0) soundResume(gSoundCh);
        if (gWindCh >= 0) soundResume(gWindCh);
        if (gRandAmbCh >= 0) soundResume(gRandAmbCh);
    }
}

void music_toggle_mute(void) {
    gMuted = !gMuted;
    if (!gMuted) {
        gLastTimer0 = TIMER0_DATA;
    } else if (gRandAmbCh >= 0) {
        soundKill(gRandAmbCh);
        gRandAmbCh = -1;
        gRandAmbSamplesLeft = 0;
    }
    if (gSoundCh >= 0) {
        soundSetVolume(gSoundCh, gMuted ? 0 : 104);
    }
    if (gWindCh >= 0) {
        soundSetVolume(gWindCh, gMuted ? 0 : 42);
    }
}

void music_set_mode(MusicMode mode) {
    if (mode == gMusicMode && gCurKind != TRACK_NONE) return;
    gMusicMode = mode;
    gAudioFailCount = 0;
    gCurrentTrack = -1;
    gWaitSamples = 0;
    if (mode == MUSIC_MODE_START || mode == MUSIC_MODE_GAME) {
        gMatchClockSamples = 0;
        gForceTrack3 = 1;
        start_wind_ambience();
        gMusicRng = gMusicRng * 1664525u + 1013904223u;
        gAmbCooldownSamples = (6u + (gMusicRng % 8u)) * MUSIC_STREAM_RATE;
        if (mode == MUSIC_MODE_GAME) {
            if (gDmaBuf && gStageBuf) {
                close_current_track();
                gWaitSamples = MUSIC_STREAM_RATE * 30u;
            }
            return;
        }
    } else {
        gForceTrack3 = 0;
        stop_ambience();
    }

    if (!gDmaBuf || !gStageBuf) return;
    open_active_track();
    if (gCurKind != TRACK_NONE) {
        start_hw_playback();
    } else if (gMusicMode == MUSIC_MODE_MENU) {
        if (gSoundCh >= 0) {
            soundKill(gSoundCh);
            gSoundCh = -1;
        }
        gStreamActive = 0;
    }
}

void music_next_random(void) {
    if (!gDmaBuf || !gStageBuf) return;
    if (gMusicMode == MUSIC_MODE_START) gMusicMode = MUSIC_MODE_GAME;
    if (gMusicMode == MUSIC_MODE_MENU && !gHasMenuTrack) return;
    if (gMusicMode == MUSIC_MODE_GAME && gTrackCount == 0) return;
    gWaitSamples = 0;
    gForceTrack3 = 0;
    gAudioFailCount = 0;
    open_active_track();
    if (gCurKind != TRACK_NONE) {
        start_hw_playback();
    }
}

uint8_t music_is_muted(void) {
    return gMuted;
}

uint8_t music_has_tracks(void) {
    return (gTrackCount > 0 || gHasMenuTrack || gHasStartTrack) ? 1 : 0;
}

const char *music_status_label(void) {
    if (gTrackCount == 0 && !gHasMenuTrack && !gHasStartTrack) return "SIN PISTAS SD";
    if (gMuted) return "SILENCIADA";
    if (gMusicMode == MUSIC_MODE_MENU) {
        if (!gHasMenuTrack) return "SIN in.mp3";
        return gMenuTrackIsMp3 ? "in.mp3" : "in.wav";
    }
    if (gMusicMode == MUSIC_MODE_START) {
        return gStartTrackIsMp3 ? "start.mp3" : "start.wav";
    }
    if (gCurKind == TRACK_NONE && gWaitSamples > 0) return "ESPERA MUSICA";
#ifndef HAVE_LIBMAD
    if (gCurrentTrack >= 5) return "FALTA LIBMAD";
#endif
    if (gAudioFailCount >= 6) return "ERROR AUDIO SD";
    if (gCurrentTrack >= 0 && gCurrentTrack < MAX_TRACKS) return TRACK_CANDIDATES[gCurrentTrack];
    return "AUDIO LISTO";
}
