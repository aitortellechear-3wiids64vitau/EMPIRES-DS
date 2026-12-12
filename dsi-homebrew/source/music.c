#include "music.h"
#include <nds.h>
#include <maxmod9.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HAVE_LIBMAD
#include <mad.h>
#endif

#define MUSIC_RING_SAMPLES 32768
#define MUSIC_STREAM_RATE  22050
#define MP3_STREAM_CHUNK   16384
#define MAX_RAM_TRACK_BYTES (6u * 1024u * 1024u)
#define MAX_TRACKS 6

static const char *TRACK_CANDIDATES[MAX_TRACKS] = {
    "1.wav", "2.wav", "3.wav",
    "1.mp3", "2.mp3", "3.mp3"
};
static const char *MUSIC_PREFIXES[3] = {
    "sd:/EMPDS/music/", "fat:/EMPDS/music/", "/EMPDS/music/"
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
static uint32_t gMusicRng = 0x55AA1234u;

static uint32_t gMmBank[32];
static int16_t *gRingBuf = NULL;
static volatile uint32_t gRingRead = 0;
static volatile uint32_t gRingWrite = 0;

// RAM preload buffer (eliminates mid-frame SD FAT reads on DSi 16MB!)
static uint8_t *gRamBuf = NULL;
static size_t gRamSize = 0;
static size_t gRamPos = 0;

// Fallback file handle if track exceeds RAM cap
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
#endif

static uint32_t ring_used(void) {
    uint32_t r = gRingRead, w = gRingWrite;
    return (w >= r) ? (w - r) : (MUSIC_RING_SAMPLES - r + w);
}

static uint32_t ring_free_space(void) {
    return (MUSIC_RING_SAMPLES - 1) - ring_used();
}

static inline void ring_push(int16_t s) {
    uint32_t next = (gRingWrite + 1u) % MUSIC_RING_SAMPLES;
    if (next != gRingRead) {
        gRingBuf[gRingWrite] = s;
        gRingWrite = next;
    }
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
        if (buf[5] & 0x10u) off += 10u; // ID3v2 footer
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
            // Skip unknown chunk (+ pad byte if odd)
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

static void open_random_track(int prefillTarget);

static void decode_wav_fill(int targetSamples) {
    if (gCurKind != TRACK_WAV || !gRingBuf) return;
    if (gWavDataLeft == 0) {
        open_random_track(4096);
        return;
    }

    uint32_t stepFp = (gWavRate << 12) / MUSIC_STREAM_RATE;
    if (stepFp == 0) stepFp = (1u << 12);
    int bytesPerFrame = (int)gWavChannels * (gWavBits >> 3);

    int pushed = 0;
    uint8_t tmp[512];
    while (pushed < targetSamples && ring_free_space() > 64 && gWavDataLeft >= (size_t)bytesPerFrame) {
        size_t want = sizeof(tmp) - (sizeof(tmp) % (size_t)bytesPerFrame);
        if (want > gWavDataLeft) want = gWavDataLeft - (gWavDataLeft % (size_t)bytesPerFrame);
        if (want == 0) break;

        size_t got = track_read_bytes(tmp, want);
        if (got < (size_t)bytesPerFrame) {
            gWavDataLeft = 0;
            break;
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

            // Fixed-point linear interpolation to MUSIC_STREAM_RATE
            while (gWavPhase < (1u << 12) && ring_free_space() > 2) {
                int32_t interp = gWavLast + (((s - gWavLast) * (int32_t)gWavPhase) >> 12);
                ring_push((int16_t)interp);
                pushed++;
                gWavPhase += stepFp;
            }
            gWavPhase -= (1u << 12);
            gWavLast = (int16_t)s;
        }
    }

    if (gWavDataLeft < (size_t)bytesPerFrame) {
        open_random_track(4096);
    }
}

#ifdef HAVE_LIBMAD
static void decode_mp3_fill(int maxFrames) {
    if (gCurKind != TRACK_MP3 || !gMadInit || !gRingBuf) return;

    for (int frames = 0; frames < maxFrames && ring_free_space() > 1400; frames++) {
        if (gMadStream.buffer == NULL || gMadStream.error == MAD_ERROR_BUFLEN) {
            if (gRamBuf) {
                if (gRamPos >= gRamSize) {
                    open_random_track(4096);
                    return;
                }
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
                if (rd == 0) {
                    open_random_track(4096);
                    return;
                }
                mad_stream_buffer(&gMadStream, gMp3InBuf, (unsigned long)(rem + rd));
                gMadStream.error = MAD_ERROR_NONE;
            } else {
                return;
            }
        }

        if (mad_frame_decode(&gMadFrame, &gMadStream) != 0) {
            if (MAD_RECOVERABLE(gMadStream.error)) {
                continue;
            }
            if (gMadStream.error == MAD_ERROR_BUFLEN) {
                continue;
            }
            open_random_track(4096);
            return;
        }

        mad_synth_frame(&gMadSynth, &gMadFrame);
        unsigned int nsamples = gMadSynth.pcm.length;
        unsigned int sr = gMadSynth.pcm.samplerate;
        if (sr == 0 || nsamples == 0) continue;

        uint32_t stepFp = (sr << 12) / MUSIC_STREAM_RATE;
        if (stepFp == 0) stepFp = (1u << 12);
        uint8_t highRate = (sr >= 36000) ? 1 : 0;

        for (unsigned int i = 0; i < nsamples; i++) {
            int32_t s = mad_scale(gMadSynth.pcm.samples[0][i]);
            if (gMadSynth.pcm.channels > 1) {
                s = (s + mad_scale(gMadSynth.pcm.samples[1][i])) >> 1;
            }
            // Light 2-tap anti-alias filter before downsampling 44.1/48kHz -> 22.05kHz
            int32_t filt = highRate ? ((gMp3PrevSample + s) >> 1) : s;
            while (gMp3Phase < (1u << 12) && ring_free_space() > 2) {
                int32_t interp = gMp3PrevSample + (((filt - gMp3PrevSample) * (int32_t)gMp3Phase) >> 12);
                ring_push((int16_t)interp);
                gMp3Phase += stepFp;
            }
            gMp3Phase -= (1u << 12);
            gMp3PrevSample = (int16_t)s;
        }
    }
}
#endif

static void open_random_track(int prefillTarget) {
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

    if (sz > 0 && (unsigned long)sz <= MAX_RAM_TRACK_BYTES) {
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
        // WAV track
        if (!init_wav_header()) {
            close_current_track();
            return;
        }
        gCurKind = TRACK_WAV;
        if (prefillTarget > 0) decode_wav_fill(prefillTarget);
    } else {
        // MP3 track
#ifdef HAVE_LIBMAD
        gCurKind = TRACK_MP3;
        mad_stream_init(&gMadStream);
        mad_frame_init(&gMadFrame);
        mad_synth_init(&gMadSynth);
        gMadInit = 1;

        if (gRamBuf) {
            // Strip trailing ID3v1 tag if present
            if (gRamSize > 128 && memcmp(gRamBuf + gRamSize - 128, "TAG", 3) == 0) {
                gRamSize -= 128;
            }
            gRamPos = skip_id3_and_find_sync(gRamBuf, gRamSize);
        } else if (gTrackFile) {
            // Skip ID3v2 header on streaming fallback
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
        if (prefillTarget > 0) {
            int maxF = (prefillTarget / 512) + 4;
            decode_mp3_fill(maxF);
        }
#else
        close_current_track();
#endif
    }
}

static mm_word music_stream_cb(mm_word length, mm_addr dest, mm_stream_formats format) {
    (void)format;
    int16_t *out = (int16_t *)dest;
    if (gMuted || gPaused || !gRingBuf) {
        memset(out, 0, length * sizeof(int16_t));
        return length;
    }
    for (mm_word i = 0; i < length; i++) {
        if (gRingRead != gRingWrite) {
            out[i] = gRingBuf[gRingRead];
            gRingRead = (gRingRead + 1u) % MUSIC_RING_SAMPLES;
        } else {
            out[i] = 0;
        }
    }
    return length;
}

void music_init(uint32_t seed) {
    gMusicRng = seed ? seed : 0x55AA1234u;
    gTrackCount = 0;
    memset(gTrackExists, 0, sizeof(gTrackExists));

    for (int t = 0; t < MAX_TRACKS; t++) {
        for (int p = 0; p < 3; p++) {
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

    gRingBuf = (int16_t *)calloc(MUSIC_RING_SAMPLES, sizeof(int16_t));
    if (!gRingBuf) return;

#ifdef HAVE_LIBMAD
    gMp3InBuf = (uint8_t *)malloc(MP3_STREAM_CHUNK);
#endif

    // Pre-fill ring buffer BEFORE starting Maxmod hardware stream!
    open_random_track(8192);

    soundEnable();
    memset(gMmBank, 0, sizeof(gMmBank));

    mm_ds_system sys;
    memset(&sys, 0, sizeof(sys));
    sys.mod_count = 0;
    sys.samp_count = 0;
    sys.mem_bank = (mm_addr)gMmBank;
    sys.fifo_channel = 3; // Maxmod FIFO channel
    mmInit(&sys);

    mm_stream st;
    memset(&st, 0, sizeof(st));
    st.sampling_rate = MUSIC_STREAM_RATE;
    st.buffer_length = 2048;
    st.callback = music_stream_cb;
    st.format = MM_STREAM_16BIT_MONO;
    st.timer = MM_TIMER0;
    st.manual = 1;
    mmStreamOpen(&st);
    gStreamActive = 1;
}

void music_update(void) {
    if (!gStreamActive) return;
    if (!gMuted && !gPaused && ring_used() < 16384) {
        if (gCurKind == TRACK_WAV) {
            decode_wav_fill(1024);
        }
#ifdef HAVE_LIBMAD
        else if (gCurKind == TRACK_MP3) {
            decode_mp3_fill(2);
        }
#endif
    }
    mmStreamUpdate();
}

void music_set_paused(uint8_t paused) {
    gPaused = paused;
}

void music_toggle_mute(void) {
    gMuted = !gMuted;
}

void music_next_random(void) {
    if (gTrackCount > 0) {
        gRingRead = gRingWrite = 0;
        open_random_track(6144);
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
    if (gCurrentTrack >= 0 && gCurrentTrack < MAX_TRACKS) return TRACK_CANDIDATES[gCurrentTrack];
    return "AUDIO LISTO";
}
