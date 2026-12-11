#include "music.h"
#include <nds.h>
#include <maxmod9.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HAVE_LIBMAD
#include <mad.h>
#endif

#define MUSIC_RING_SAMPLES 16384
#define MUSIC_STREAM_RATE  22050
#define MP3_INPUT_BUF_SIZE 8192

static const char *MUSIC_NAMES[3] = {"1.mp3", "2.mp3", "3.mp3"};
static const char *MUSIC_PREFIXES[3] = {"sd:/EMPDS/music/", "fat:/EMPDS/music/", "/EMPDS/music/"};

static uint8_t gTrackExists[3];
static char gTrackPaths[3][64];
static int gTrackCount = 0;
static int gCurrentTrack = -1;
static uint8_t gMuted = 0;
static uint8_t gPaused = 0;
static uint8_t gStreamActive = 0;
static uint32_t gMusicRng = 0x55AA1234u;

static int16_t *gRingBuf = NULL;
static volatile uint32_t gRingRead = 0;
static volatile uint32_t gRingWrite = 0;

#ifdef HAVE_LIBMAD
static FILE *gMp3File = NULL;
static uint8_t *gInBuf = NULL;
static size_t gInLen = 0;
static struct mad_stream gMadStream;
static struct mad_frame gMadFrame;
static struct mad_synth gMadSynth;
static uint8_t gMadInit = 0;

static inline int16_t mad_scale(mad_fixed_t sample) {
    sample += (1L << (MAD_F_FRACBITS - 16));
    if (sample >= MAD_F_ONE) sample = MAD_F_ONE - 1;
    else if (sample < -MAD_F_ONE) sample = -MAD_F_ONE;
    return (int16_t)(sample >> (MAD_F_FRACBITS + 1 - 16));
}

static uint32_t ring_free_space(void) {
    uint32_t r = gRingRead, w = gRingWrite;
    if (w >= r) return (MUSIC_RING_SAMPLES - 1) - (w - r);
    return (r - w) - 1;
}

static void ring_push(int16_t s) {
    uint32_t next = (gRingWrite + 1) % MUSIC_RING_SAMPLES;
    if (next != gRingRead) {
        gRingBuf[gRingWrite] = s;
        gRingWrite = next;
    }
}

static void close_current_mp3(void) {
    if (gMp3File) {
        fclose(gMp3File);
        gMp3File = NULL;
    }
    if (gMadInit) {
        mad_synth_finish(&gMadSynth);
        mad_frame_finish(&gMadFrame);
        mad_stream_finish(&gMadStream);
        gMadInit = 0;
    }
    gInLen = 0;
}

static void open_random_mp3(void) {
    close_current_mp3();
    if (gTrackCount == 0) return;

    gMusicRng = gMusicRng * 1664525u + 1013904223u;
    int avail[3];
    int n = 0;
    for (int i = 0; i < 3; i++) {
        if (gTrackExists[i]) avail[n++] = i;
    }
    if (n == 0) return;

    int pick = avail[gMusicRng % (uint32_t)n];
    if (n > 1 && pick == gCurrentTrack) {
        pick = avail[(gMusicRng + 1u) % (uint32_t)n];
    }
    gCurrentTrack = pick;

    gMp3File = fopen(gTrackPaths[pick], "rb");
    if (!gMp3File) return;

    mad_stream_init(&gMadStream);
    mad_frame_init(&gMadFrame);
    mad_synth_init(&gMadSynth);
    gMadInit = 1;
    gInLen = 0;
}

static void decode_mp3_fill(void) {
    if (!gMp3File || !gMadInit || !gRingBuf) return;

    // Decode up to a few frames per tick while ring buffer has room
    for (int frames = 0; frames < 6 && ring_free_space() > 1200; frames++) {
        if (gMadStream.buffer == NULL || gMadStream.error == MAD_ERROR_BUFLEN) {
            size_t rem = 0;
            if (gMadStream.next_frame != NULL) {
                rem = (size_t)(gMadStream.bufend - gMadStream.next_frame);
                memmove(gInBuf, gMadStream.next_frame, rem);
            }
            size_t rd = fread(gInBuf + rem, 1, MP3_INPUT_BUF_SIZE - rem, gMp3File);
            if (rd == 0) {
                open_random_mp3();
                return;
            }
            gInLen = rem + rd;
            mad_stream_buffer(&gMadStream, gInBuf, (unsigned long)gInLen);
            gMadStream.error = MAD_ERROR_NONE;
        }

        if (mad_frame_decode(&gMadFrame, &gMadStream) != 0) {
            if (MAD_RECOVERABLE(gMadStream.error)) {
                continue;
            }
            if (gMadStream.error == MAD_ERROR_BUFLEN) {
                continue;
            }
            open_random_mp3();
            return;
        }

        mad_synth_frame(&gMadSynth, &gMadFrame);
        unsigned int nsamples = gMadSynth.pcm.length;
        unsigned int sr = gMadSynth.pcm.samplerate;
        int step = (sr >= 36000) ? 2 : 1; // Downsample 44.1/48kHz -> ~22kHz cleanly
        for (unsigned int i = 0; i < nsamples; i += (unsigned int)step) {
            int32_t sample = mad_scale(gMadSynth.pcm.samples[0][i]);
            if (gMadSynth.pcm.channels > 1) {
                sample = (sample + mad_scale(gMadSynth.pcm.samples[1][i])) >> 1;
            }
            ring_push((int16_t)sample);
        }
    }
}
#endif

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
            gRingRead = (gRingRead + 1) % MUSIC_RING_SAMPLES;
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

    for (int t = 0; t < 3; t++) {
        for (int p = 0; p < 3; p++) {
            snprintf(gTrackPaths[t], sizeof(gTrackPaths[t]), "%s%s", MUSIC_PREFIXES[p], MUSIC_NAMES[t]);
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
#ifdef HAVE_LIBMAD
    gInBuf = (uint8_t *)malloc(MP3_INPUT_BUF_SIZE);
    if (!gRingBuf || !gInBuf) return;
    open_random_mp3();
#else
    if (!gRingBuf) return;
#endif

    mm_ds_system sys;
    memset(&sys, 0, sizeof(sys));
    /* Maxmod's reserved ARM7 communication FIFO is channel 3 (FIFO_MAXMOD). */
    sys.fifo_channel = 3;
    mmInit(&sys);

    mm_stream st;
    memset(&st, 0, sizeof(st));
    st.sampling_rate = MUSIC_STREAM_RATE;
    st.buffer_length = 1024;
    st.callback = music_stream_cb;
    st.format = MM_STREAM_16BIT_MONO;
    st.timer = MM_TIMER0;
    st.manual = 1;
    mmStreamOpen(&st);
    gStreamActive = 1;
}

void music_update(void) {
    if (!gStreamActive) return;
#ifdef HAVE_LIBMAD
    if (!gMuted && !gPaused) {
        decode_mp3_fill();
    }
#endif
    mmStreamUpdate();
}

void music_set_paused(uint8_t paused) {
    gPaused = paused;
}

void music_toggle_mute(void) {
    gMuted = !gMuted;
}

void music_next_random(void) {
#ifdef HAVE_LIBMAD
    if (gTrackCount > 0) {
        gRingRead = gRingWrite = 0;
        open_random_mp3();
    }
#endif
}

uint8_t music_is_muted(void) {
    return gMuted;
}

uint8_t music_has_tracks(void) {
    return gTrackCount > 0 ? 1 : 0;
}

const char *music_status_label(void) {
    if (gTrackCount == 0) return "SIN MP3 EN SD";
    if (gMuted) return "SILENCIADA";
    if (gCurrentTrack >= 0 && gCurrentTrack < 3) return MUSIC_NAMES[gCurrentTrack];
    return "MP3 LISTO";
}
