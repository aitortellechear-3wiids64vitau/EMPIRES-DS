#include "png_loader.h"
#include <fat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TEX_FILENAMES[TEX_SLOT_COUNT] = {
    "cu.png",          // Centro Urbano
    "casa.png",        // Casa
    "cuartel.png",     // Cuartel
    "galeria.png",     // Galeria de tiro
    "establo.png",     // Establo
    "herreria.png",    // Herreria
    "taller.png",      // Taller de asedio
    "muelle.png",      // Muelle
    "castillo.png",    // Castillo
    "torre.png",       // Torre
    "muro.png",        // Muro / Empalizada
    "molino.png",      // Molino
    "granja.png",      // Granja
    "maderero.png",    // Campamento maderero
    "minero.png",      // Campamento minero
    "construccion.png",// Cualquier edificio en construccion
    "aldeano.png",     // Aldeano
    "milicia.png",     // Milicia / Espadachin
    "lancero.png",     // Lancero
    "arquero.png",     // Arquero
    "guerrillero.png", // Guerrillero
    "explorador.png",  // Caballeria exploradora inicial
    "caballero.png",   // Caballero
    "unica.png",       // Unidad unica
    "ariete.png",      // Ariete
    "mangonel.png",    // Mangonel
    "pesquero.png",    // Barco pesquero
    "galera.png",      // Galera de guerra
    "arbol.png",       // Arboles
    "roca.png",        // Rocas decorativas/montana
    "oro.png",         // Mina de oro (o mina.png)
    "piedra.png",      // Cantera de piedra
    "bayas.png"        // Arbusto de bayas
};

static SDTexture gTextures[TEX_SLOT_COUNT];
static int gLoadedCount = 0;
static uint8_t gFatOk = 0;

// ---- Minimal RFC 1951 DEFLATE Inflater (stored, fixed & dynamic Huffman) ----
typedef struct {
    const uint8_t *src;
    size_t srcLen;
    size_t bytePos;
    uint32_t bitBuf;
    int bitCnt;
} BitReader;

typedef struct {
    uint16_t counts[16];
    uint16_t symbols[288];
} HuffTree;

static uint32_t read_bits(BitReader *br, int n) {
    while (br->bitCnt < n) {
        uint8_t b = (br->bytePos < br->srcLen) ? br->src[br->bytePos++] : 0;
        br->bitBuf |= ((uint32_t)b) << br->bitCnt;
        br->bitCnt += 8;
    }
    uint32_t v = br->bitBuf & ((1u << n) - 1u);
    br->bitBuf >>= n;
    br->bitCnt -= n;
    return v;
}

static void build_tree(HuffTree *t, const uint8_t *lengths, int numSyms) {
    uint16_t offs[16];
    memset(t->counts, 0, sizeof(t->counts));
    for (int i = 0; i < numSyms; i++) {
        if (lengths[i] > 0 && lengths[i] < 16) t->counts[lengths[i]]++;
    }
    t->counts[0] = 0;
    uint16_t total = 0;
    for (int len = 1; len < 16; len++) {
        offs[len] = total;
        total += t->counts[len];
    }
    for (int i = 0; i < numSyms; i++) {
        uint8_t l = lengths[i];
        if (l > 0 && l < 16) t->symbols[offs[l]++] = (uint16_t)i;
    }
}

static int decode_sym(BitReader *br, const HuffTree *t) {
    int code = 0, first = 0, idx = 0;
    for (int len = 1; len < 16; len++) {
        code |= (int)read_bits(br, 1);
        int cnt = t->counts[len];
        if (code - cnt < first) {
            return t->symbols[idx + (code - first)];
        }
        idx += cnt;
        first += cnt;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

static int inflate_zlib(const uint8_t *in, size_t inLen, uint8_t *out, size_t outCap, size_t *outLen) {
    if (inLen < 6) return 0;
    if ((in[0] & 0x0F) != 8) return 0; // Must be deflate
    size_t pos = 2;
    if (in[1] & 0x20) pos += 4; // FDICT
    if (pos >= inLen) return 0;

    BitReader br;
    br.src = in + pos;
    br.srcLen = inLen - pos;
    br.bytePos = 0;
    br.bitBuf = 0;
    br.bitCnt = 0;

    static const uint16_t lenBase[29] = {
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
    };
    static const uint8_t lenExtra[29] = {
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
    };
    static const uint16_t distBase[30] = {
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    };
    static const uint8_t distExtra[30] = {
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
    };
    static const uint8_t clOrder[19] = {
        16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
    };

    size_t op = 0;
    int bfinal = 0;
    while (!bfinal) {
        bfinal = (int)read_bits(&br, 1);
        int btype = (int)read_bits(&br, 2);
        if (btype == 3) return 0;

        if (btype == 0) {
            br.bitBuf = 0;
            br.bitCnt = 0;
            if (br.bytePos + 4 > br.srcLen) return 0;
            uint16_t len = (uint16_t)(br.src[br.bytePos] | (br.src[br.bytePos + 1] << 8));
            br.bytePos += 4;
            if (br.bytePos + len > br.srcLen || op + len > outCap) return 0;
            memcpy(out + op, br.src + br.bytePos, len);
            br.bytePos += len;
            op += len;
        } else {
            HuffTree litTree, distTree;
            if (btype == 1) {
                uint8_t ll[288], dl[32];
                for (int i = 0; i <= 143; i++) ll[i] = 8;
                for (int i = 144; i <= 255; i++) ll[i] = 9;
                for (int i = 256; i <= 279; i++) ll[i] = 7;
                for (int i = 280; i <= 287; i++) ll[i] = 8;
                for (int i = 0; i < 32; i++) dl[i] = 5;
                build_tree(&litTree, ll, 288);
                build_tree(&distTree, dl, 32);
            } else {
                int hlit = (int)read_bits(&br, 5) + 257;
                int hdist = (int)read_bits(&br, 5) + 1;
                int hclen = (int)read_bits(&br, 4) + 4;
                uint8_t clLens[19];
                memset(clLens, 0, sizeof(clLens));
                for (int i = 0; i < hclen; i++) {
                    clLens[clOrder[i]] = (uint8_t)read_bits(&br, 3);
                }
                HuffTree clTree;
                build_tree(&clTree, clLens, 19);

                uint8_t lens[320];
                int totalLens = hlit + hdist;
                if (totalLens > 320) return 0;
                int idx = 0;
                while (idx < totalLens) {
                    int sym = decode_sym(&br, &clTree);
                    if (sym < 0) return 0;
                    if (sym < 16) {
                        lens[idx++] = (uint8_t)sym;
                    } else {
                        uint8_t repVal = 0;
                        int repCnt = 0;
                        if (sym == 16) {
                            if (idx == 0) return 0;
                            repVal = lens[idx - 1];
                            repCnt = (int)read_bits(&br, 2) + 3;
                        } else if (sym == 17) {
                            repCnt = (int)read_bits(&br, 3) + 3;
                        } else {
                            repCnt = (int)read_bits(&br, 7) + 11;
                        }
                        if (idx + repCnt > totalLens) return 0;
                        while (repCnt-- > 0) lens[idx++] = repVal;
                    }
                }
                build_tree(&litTree, lens, hlit);
                build_tree(&distTree, lens + hlit, hdist);
            }

            while (1) {
                int sym = decode_sym(&br, &litTree);
                if (sym < 0) return 0;
                if (sym < 256) {
                    if (op >= outCap) return 0;
                    out[op++] = (uint8_t)sym;
                } else if (sym == 256) {
                    break;
                } else {
                    int li = sym - 257;
                    if (li < 0 || li >= 29) return 0;
                    int length = lenBase[li] + (int)read_bits(&br, lenExtra[li]);
                    int di = decode_sym(&br, &distTree);
                    if (di < 0 || di >= 30) return 0;
                    int dist = distBase[di] + (int)read_bits(&br, distExtra[di]);
                    if (dist <= 0 || (size_t)dist > op || op + (size_t)length > outCap) return 0;
                    for (int k = 0; k < length; k++) {
                        out[op] = out[op - (size_t)dist];
                        op++;
                    }
                }
            }
        }
    }

    *outLen = op;
    return 1;
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint8_t paeth_pred(uint8_t a, uint8_t b, uint8_t c) {
    int p = (int)a + (int)b - (int)c;
    int pa = p > (int)a ? p - (int)a : (int)a - p;
    int pb = p > (int)b ? p - (int)b : (int)b - p;
    int pc = p > (int)c ? p - (int)c : (int)c - p;
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

static int decode_png_to_tex(const uint8_t *data, size_t size, SDTexture *tex) {
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (size < 33 || memcmp(data, sig, 8) != 0) return 0;

    uint32_t w = 0, h = 0;
    uint8_t bitDepth = 0, colorType = 0, interlace = 0;
    uint8_t palette[256][3];
    uint8_t palAlpha[256];
    memset(palette, 0, sizeof(palette));
    memset(palAlpha, 255, sizeof(palAlpha));

    uint8_t *idat = NULL;
    size_t idatLen = 0, idatCap = 0;

    size_t pos = 8;
    while (pos + 12 <= size) {
        uint32_t clen = read_be32(data + pos);
        const uint8_t *ctype = data + pos + 4;
        const uint8_t *cdata = data + pos + 8;
        if (clen > size - pos - 12) break;

        if (memcmp(ctype, "IHDR", 4) == 0 && clen >= 13) {
            w = read_be32(cdata);
            h = read_be32(cdata + 4);
            bitDepth = cdata[8];
            colorType = cdata[9];
            interlace = cdata[12];
            if (w == 0 || h == 0 || w > TEX_MAX_DIM || h > TEX_MAX_DIM) goto fail;
            if (bitDepth != 8 || interlace != 0) goto fail;
        } else if (memcmp(ctype, "PLTE", 4) == 0) {
            uint32_t entries = clen / 3;
            if (entries > 256) entries = 256;
            for (uint32_t i = 0; i < entries; i++) {
                palette[i][0] = cdata[i * 3 + 0];
                palette[i][1] = cdata[i * 3 + 1];
                palette[i][2] = cdata[i * 3 + 2];
            }
        } else if (memcmp(ctype, "tRNS", 4) == 0 && colorType == 3) {
            uint32_t entries = clen > 256 ? 256 : clen;
            for (uint32_t i = 0; i < entries; i++) {
                palAlpha[i] = cdata[i];
            }
        } else if (memcmp(ctype, "IDAT", 4) == 0) {
            if (idatLen + clen > idatCap) {
                size_t nextCap = (idatCap == 0) ? (clen + 4096) : (idatCap * 2 + clen);
                uint8_t *tmp = (uint8_t *)realloc(idat, nextCap);
                if (!tmp) goto fail;
                idat = tmp;
                idatCap = nextCap;
            }
            memcpy(idat + idatLen, cdata, clen);
            idatLen += clen;
        } else if (memcmp(ctype, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + clen;
    }

    if (!idat || w == 0 || h == 0) goto fail;

    int bpp = 0;
    if (colorType == 0) bpp = 1;
    else if (colorType == 2) bpp = 3;
    else if (colorType == 3) bpp = 1;
    else if (colorType == 4) bpp = 2;
    else if (colorType == 6) bpp = 4;
    else goto fail;

    size_t rowBytes = (size_t)w * (size_t)bpp;
    size_t rawCap = (size_t)h * (rowBytes + 1);
    uint8_t *raw = (uint8_t *)malloc(rawCap);
    uint8_t *unfiltered = (uint8_t *)malloc((size_t)h * rowBytes);
    u16 *pixels = (u16 *)malloc((size_t)w * (size_t)h * sizeof(u16));
    if (!raw || !unfiltered || !pixels) {
        free(raw);
        free(unfiltered);
        free(pixels);
        goto fail;
    }

    size_t rawLen = 0;
    if (!inflate_zlib(idat, idatLen, raw, rawCap, &rawLen) || rawLen < rawCap) {
        free(raw);
        free(unfiltered);
        free(pixels);
        goto fail;
    }

    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *srcRow = raw + y * (rowBytes + 1);
        uint8_t filter = srcRow[0];
        const uint8_t *inPx = srcRow + 1;
        uint8_t *outPx = unfiltered + y * rowBytes;
        const uint8_t *prevRow = (y > 0) ? (unfiltered + (y - 1) * rowBytes) : NULL;

        for (size_t i = 0; i < rowBytes; i++) {
            uint8_t x = inPx[i];
            uint8_t a = (i >= (size_t)bpp) ? outPx[i - bpp] : 0;
            uint8_t b = prevRow ? prevRow[i] : 0;
            uint8_t c = (prevRow && i >= (size_t)bpp) ? prevRow[i - bpp] : 0;
            if (filter == 0) outPx[i] = x;
            else if (filter == 1) outPx[i] = (uint8_t)(x + a);
            else if (filter == 2) outPx[i] = (uint8_t)(x + b);
            else if (filter == 3) outPx[i] = (uint8_t)(x + ((a + b) >> 1));
            else outPx[i] = (uint8_t)(x + paeth_pred(a, b, c));
        }
    }

    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *row = unfiltered + y * rowBytes;
        for (uint32_t x = 0; x < w; x++) {
            uint8_t r = 0, g = 0, b = 0, a = 255;
            if (colorType == 0) {
                r = g = b = row[x];
            } else if (colorType == 2) {
                r = row[x * 3 + 0]; g = row[x * 3 + 1]; b = row[x * 3 + 2];
            } else if (colorType == 3) {
                uint8_t idx = row[x];
                r = palette[idx][0]; g = palette[idx][1]; b = palette[idx][2];
                a = palAlpha[idx];
            } else if (colorType == 4) {
                r = g = b = row[x * 2 + 0];
                a = row[x * 2 + 1];
            } else if (colorType == 6) {
                r = row[x * 4 + 0]; g = row[x * 4 + 1]; b = row[x * 4 + 2]; a = row[x * 4 + 3];
            }
            // Transparent if alpha < 128 or chroma magenta #FF00FF
            if (a < 128 || (r > 245 && g < 10 && b > 245)) {
                pixels[y * w + x] = 0;
            } else {
                pixels[y * w + x] = (u16)(RGB15(r >> 3, g >> 3, b >> 3) | BIT(15));
            }
        }
    }

    free(raw);
    free(unfiltered);
    free(idat);

    tex->loaded = 1;
    tex->width = (uint16_t)w;
    tex->height = (uint16_t)h;
    tex->pixels = pixels;
    return 1;

fail:
    free(idat);
    return 0;
}

static int gTexPrefixIdx = -1;

static FILE *open_sd_texture(const char *filename) {
    char path[96];
    const char *prefixes[4] = {
        "sd:/EMPDS/textures/",
        "fat:/EMPDS/textures/",
        "EMPDS/textures/",
        "/EMPDS/textures/"
    };
    if (gTexPrefixIdx >= 0 && gTexPrefixIdx < 4) {
        snprintf(path, sizeof(path), "%s%s", prefixes[gTexPrefixIdx], filename);
        return fopen(path, "rb");
    }
    for (int i = 0; i < 4; i++) {
        snprintf(path, sizeof(path), "%s%s", prefixes[i], filename);
        FILE *f = fopen(path, "rb");
        if (f) {
            gTexPrefixIdx = i;
            return f;
        }
    }
    return NULL;
}

uint8_t textures_ensure_fat(void) {
    if (!gFatOk) {
        gFatOk = fatInitDefault() ? 1 : 0;
    }
    return gFatOk;
}

void textures_init(void) {
    memset(gTextures, 0, sizeof(gTextures));
    gLoadedCount = 0;
    if (!textures_ensure_fat()) return;

    for (int i = 0; i < TEX_SLOT_COUNT; i++) {
        FILE *f = open_sd_texture(TEX_FILENAMES[i]);
        if (!f && i == TEX_ENV_GOLD) f = open_sd_texture("mina.png");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (sz > 0 && sz <= 262144) {
            uint8_t *buf = (uint8_t *)malloc((size_t)sz);
            if (buf) {
                if (fread(buf, 1, (size_t)sz, f) == (size_t)sz) {
                    if (decode_png_to_tex(buf, (size_t)sz, &gTextures[i])) {
                        gLoadedCount++;
                    }
                }
                free(buf);
            }
        }
        fclose(f);
    }
}

void textures_free(void) {
    for (int i = 0; i < TEX_SLOT_COUNT; i++) {
        if (gTextures[i].pixels) {
            free(gTextures[i].pixels);
            gTextures[i].pixels = NULL;
        }
        gTextures[i].loaded = 0;
    }
    gLoadedCount = 0;
}

int textures_loaded_count(void) {
    return gLoadedCount;
}

uint8_t textures_fat_ok(void) {
    return gFatOk;
}

const SDTexture *textures_get(TexSlot slot) {
    if ((int)slot < 0 || slot >= TEX_SLOT_COUNT) return NULL;
    return gTextures[slot].loaded ? &gTextures[slot] : NULL;
}
