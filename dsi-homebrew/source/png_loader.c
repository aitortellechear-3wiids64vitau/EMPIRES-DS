#include "png_loader.h"
#include <fat.h>
#include <dirent.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEX_SRC_MAX 512
#define PNG_MAX_FILE_SIZE (1024u * 1024u)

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
    "bayas.png",       // Arbusto de bayas
    "oveja.png",       // Oveja
    "vaca.png",        // Vaca
    "ciervo.png",      // Ciervo
    "agua.png",        // Terreno agua
    "cesped.png",      // Terreno cesped
    "arena.png",       // Terreno arena
    "nieve.png",       // Terreno nieve
    "tierra.png"       // Terreno tierra / camino
};

static const char *ICON_FILENAMES[ICON_SLOT_COUNT] = {
    "madera.png",
    "comida.png",
    "oro.png",
    "piedra.png",
    "poblacion.png",
    "edad.png",
    "ataque.png",
    "armadura.png",
    "campana.png",
    "emergencia.png",
    "aldeano_inactivo.png",
    "cu_icono.png",
    "obra.png",
    "econ.png",
    "modo_atacar.png",
    "modo_intel.png",
    "pantalla.png",
    "zoom.png"
};

static SDTexture gTextures[TEX_SLOT_COUNT];
static SDTexture gIcons[ICON_SLOT_COUNT];
static IsoTileData gIsoNorm[5];
static IsoTileData gIsoFog[5];
static int gLoadedCount = 0;
static int gIconsLoadedCount = 0;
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

static uint16_t read_be16(const uint8_t *p) {
    return ((uint16_t)p[0] << 8) | (uint16_t)p[1];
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

static void unfilter_rows(const uint8_t *rawPass, uint8_t *unfiltered, uint32_t ph, size_t rowBytes, size_t bppBytes) {
    for (uint32_t y = 0; y < ph; y++) {
        const uint8_t *srcRow = rawPass + y * (rowBytes + 1);
        uint8_t filter = srcRow[0];
        const uint8_t *inPx = srcRow + 1;
        uint8_t *outPx = unfiltered + y * rowBytes;
        const uint8_t *prevRow = (y > 0) ? (unfiltered + (y - 1) * rowBytes) : NULL;

        for (size_t i = 0; i < rowBytes; i++) {
            uint8_t x = inPx[i];
            uint8_t a = (i >= bppBytes) ? outPx[i - bppBytes] : 0;
            uint8_t b = prevRow ? prevRow[i] : 0;
            uint8_t c = (prevRow && i >= bppBytes) ? prevRow[i - bppBytes] : 0;
            if (filter == 0) outPx[i] = x;
            else if (filter == 1) outPx[i] = (uint8_t)(x + a);
            else if (filter == 2) outPx[i] = (uint8_t)(x + b);
            else if (filter == 3) outPx[i] = (uint8_t)(x + ((a + b) >> 1));
            else outPx[i] = (uint8_t)(x + paeth_pred(a, b, c));
        }
    }
}

static void decode_row_rgba(const uint8_t *row, uint32_t pw, uint8_t bitDepth, uint8_t colorType,
                            const uint8_t palette[256][3], const uint8_t palAlpha[256],
                            uint8_t hasTrnsKey, const uint16_t trnsRgb[3],
                            uint8_t *dstRgba, uint32_t xStart, uint32_t xStep) {
    for (uint32_t x = 0; x < pw; x++) {
        uint8_t r = 0, g = 0, b = 0, a = 255;
        if (colorType == 0) {
            if (bitDepth == 16) {
                uint16_t v = read_be16(row + x * 2);
                r = g = b = (uint8_t)(v >> 8);
                if (hasTrnsKey && v == trnsRgb[0]) a = 0;
            } else if (bitDepth == 8) {
                uint8_t v = row[x];
                r = g = b = v;
                if (hasTrnsKey && v == trnsRgb[0]) a = 0;
            } else {
                uint32_t bitIdx = x * bitDepth;
                uint8_t shift = (uint8_t)(8 - bitDepth - (bitIdx & 7u));
                uint8_t rawV = (uint8_t)((row[bitIdx >> 3] >> shift) & ((1u << bitDepth) - 1u));
                uint8_t maxV = (uint8_t)((1u << bitDepth) - 1u);
                r = g = b = (uint8_t)(((uint32_t)rawV * 255u) / maxV);
                if (hasTrnsKey && rawV == trnsRgb[0]) a = 0;
            }
        } else if (colorType == 2) {
            if (bitDepth == 16) {
                uint16_t r16 = read_be16(row + x * 6 + 0);
                uint16_t g16 = read_be16(row + x * 6 + 2);
                uint16_t b16 = read_be16(row + x * 6 + 4);
                r = (uint8_t)(r16 >> 8); g = (uint8_t)(g16 >> 8); b = (uint8_t)(b16 >> 8);
                if (hasTrnsKey && r16 == trnsRgb[0] && g16 == trnsRgb[1] && b16 == trnsRgb[2]) a = 0;
            } else {
                r = row[x * 3 + 0]; g = row[x * 3 + 1]; b = row[x * 3 + 2];
                if (hasTrnsKey && r == trnsRgb[0] && g == trnsRgb[1] && b == trnsRgb[2]) a = 0;
            }
        } else if (colorType == 3) {
            uint8_t idx;
            if (bitDepth == 8) {
                idx = row[x];
            } else {
                uint32_t bitIdx = x * bitDepth;
                uint8_t shift = (uint8_t)(8 - bitDepth - (bitIdx & 7u));
                idx = (uint8_t)((row[bitIdx >> 3] >> shift) & ((1u << bitDepth) - 1u));
            }
            r = palette[idx][0]; g = palette[idx][1]; b = palette[idx][2];
            a = palAlpha[idx];
        } else if (colorType == 4) {
            if (bitDepth == 16) {
                r = g = b = (uint8_t)(read_be16(row + x * 4 + 0) >> 8);
                a = (uint8_t)(read_be16(row + x * 4 + 2) >> 8);
            } else {
                r = g = b = row[x * 2 + 0];
                a = row[x * 2 + 1];
            }
        } else if (colorType == 6) {
            if (bitDepth == 16) {
                r = (uint8_t)(read_be16(row + x * 8 + 0) >> 8);
                g = (uint8_t)(read_be16(row + x * 8 + 2) >> 8);
                b = (uint8_t)(read_be16(row + x * 8 + 4) >> 8);
                a = (uint8_t)(read_be16(row + x * 8 + 6) >> 8);
            } else {
                r = row[x * 4 + 0]; g = row[x * 4 + 1]; b = row[x * 4 + 2]; a = row[x * 4 + 3];
            }
        }

        uint32_t dx = xStart + x * xStep;
        uint8_t *dst = dstRgba + dx * 4;
        dst[0] = r;
        dst[1] = g;
        dst[2] = b;
        dst[3] = a;
    }
}

static int decode_png_to_tex(const uint8_t *data, size_t size, SDTexture *tex, uint32_t maxDim) {
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (size < 33 || memcmp(data, sig, 8) != 0) return 0;

    uint32_t w = 0, h = 0;
    uint8_t bitDepth = 0, colorType = 0, interlace = 0;
    uint8_t palette[256][3];
    uint8_t palAlpha[256];
    uint8_t hasTrnsKey = 0;
    uint16_t trnsRgb[3] = {0, 0, 0};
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
            if (w == 0 || h == 0 || w > TEX_SRC_MAX || h > TEX_SRC_MAX) goto fail;
            if (bitDepth != 1 && bitDepth != 2 && bitDepth != 4 && bitDepth != 8 && bitDepth != 16) goto fail;
            if (interlace > 1) goto fail;
        } else if (memcmp(ctype, "PLTE", 4) == 0) {
            uint32_t entries = clen / 3;
            if (entries > 256) entries = 256;
            for (uint32_t i = 0; i < entries; i++) {
                palette[i][0] = cdata[i * 3 + 0];
                palette[i][1] = cdata[i * 3 + 1];
                palette[i][2] = cdata[i * 3 + 2];
            }
        } else if (memcmp(ctype, "tRNS", 4) == 0) {
            if (colorType == 3) {
                uint32_t entries = clen > 256 ? 256 : clen;
                for (uint32_t i = 0; i < entries; i++) palAlpha[i] = cdata[i];
            } else if (colorType == 0 && clen >= 2) {
                hasTrnsKey = 1;
                trnsRgb[0] = read_be16(cdata);
            } else if (colorType == 2 && clen >= 6) {
                hasTrnsKey = 1;
                trnsRgb[0] = read_be16(cdata + 0);
                trnsRgb[1] = read_be16(cdata + 2);
                trnsRgb[2] = read_be16(cdata + 4);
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

    int spp = 0;
    if (colorType == 0) spp = 1;
    else if (colorType == 2) spp = 3;
    else if (colorType == 3) spp = 1;
    else if (colorType == 4) spp = 2;
    else if (colorType == 6) spp = 4;
    else goto fail;

    size_t bppBits = (size_t)spp * (size_t)bitDepth;
    size_t bppBytes = (bppBits + 7u) >> 3;
    if (bppBytes == 0) bppBytes = 1;

    static const uint8_t adamX0[7] = {0, 4, 0, 2, 0, 1, 0};
    static const uint8_t adamXS[7] = {8, 8, 4, 4, 2, 2, 1};
    static const uint8_t adamY0[7] = {0, 0, 4, 0, 2, 0, 1};
    static const uint8_t adamYS[7] = {8, 8, 8, 4, 4, 2, 2};

    size_t rawCap = 0;
    size_t maxPassBytes = 0;
    if (interlace == 0) {
        size_t rb = (w * bppBits + 7u) >> 3;
        rawCap = (size_t)h * (rb + 1u);
        maxPassBytes = (size_t)h * rb;
    } else {
        for (int p = 0; p < 7; p++) {
            if (w <= adamX0[p] || h <= adamY0[p]) continue;
            uint32_t pw = (w - adamX0[p] + adamXS[p] - 1u) / adamXS[p];
            uint32_t ph = (h - adamY0[p] + adamYS[p] - 1u) / adamYS[p];
            size_t rb = (pw * bppBits + 7u) >> 3;
            rawCap += (size_t)ph * (rb + 1u);
            if ((size_t)ph * rb > maxPassBytes) maxPassBytes = (size_t)ph * rb;
        }
    }
    if (rawCap == 0 || maxPassBytes == 0) goto fail;

    uint8_t *raw = (uint8_t *)malloc(rawCap);
    uint8_t *unfiltered = (uint8_t *)malloc(maxPassBytes);
    uint8_t *rgba = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
    if (!raw || !unfiltered || !rgba) {
        free(raw); free(unfiltered); free(rgba);
        goto fail;
    }

    size_t rawLen = 0;
    if (!inflate_zlib(idat, idatLen, raw, rawCap, &rawLen) || rawLen < rawCap) {
        free(raw); free(unfiltered); free(rgba);
        goto fail;
    }

    if (interlace == 0) {
        size_t rb = (w * bppBits + 7u) >> 3;
        unfilter_rows(raw, unfiltered, h, rb, bppBytes);
        for (uint32_t y = 0; y < h; y++) {
            decode_row_rgba(unfiltered + y * rb, w, bitDepth, colorType, palette, palAlpha,
                            hasTrnsKey, trnsRgb, rgba + (size_t)y * w * 4u, 0, 1);
        }
    } else {
        size_t off = 0;
        for (int p = 0; p < 7; p++) {
            if (w <= adamX0[p] || h <= adamY0[p]) continue;
            uint32_t pw = (w - adamX0[p] + adamXS[p] - 1u) / adamXS[p];
            uint32_t ph = (h - adamY0[p] + adamYS[p] - 1u) / adamYS[p];
            size_t rb = (pw * bppBits + 7u) >> 3;
            unfilter_rows(raw + off, unfiltered, ph, rb, bppBytes);
            off += (size_t)ph * (rb + 1u);
            for (uint32_t py = 0; py < ph; py++) {
                uint32_t dy = adamY0[p] + py * adamYS[p];
                decode_row_rgba(unfiltered + py * rb, pw, bitDepth, colorType, palette, palAlpha,
                                hasTrnsKey, trnsRgb, rgba + (size_t)dy * w * 4u, adamX0[p], adamXS[p]);
            }
        }
    }

    free(raw);
    free(unfiltered);
    free(idat);
    idat = NULL;

    uint32_t dw = w, dh = h;
    if (w > maxDim || h > maxDim) {
        if (w >= h) {
            dw = maxDim;
            dh = (h * maxDim) / w;
        } else {
            dh = maxDim;
            dw = (w * maxDim) / h;
        }
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
    }

    u16 *pixels = (u16 *)malloc((size_t)dw * (size_t)dh * sizeof(u16));
    if (!pixels) {
        free(rgba);
        return 0;
    }

    uint16_t bottomTrim = 0;
    uint8_t seenOpaque = 0;
    for (int32_t y = (int32_t)dh - 1; y >= 0; y--) {
        uint32_t sy = ((uint32_t)y * h) / dh;
        uint8_t rowOpaque = 0;
        for (uint32_t x = 0; x < dw; x++) {
            uint32_t sx = (x * w) / dw;
            const uint8_t *px = rgba + ((size_t)sy * w + sx) * 4u;
            uint8_t r = px[0], g = px[1], b = px[2], a = px[3];
            // Transparent if alpha < 128 or chroma magenta #FF00FF
            if (a < 128 || (r > 245 && g < 10 && b > 245)) {
                pixels[(uint32_t)y * dw + x] = 0;
            } else {
                pixels[(uint32_t)y * dw + x] = (u16)(RGB15(r >> 3, g >> 3, b >> 3) | BIT(15));
                rowOpaque = 1;
            }
        }
        if (!seenOpaque) {
            if (rowOpaque) seenOpaque = 1;
            else bottomTrim++;
        }
    }
    if (!seenOpaque) bottomTrim = 0;

    free(rgba);

    tex->loaded = 1;
    tex->width = (uint16_t)dw;
    tex->height = (uint16_t)dh;
    tex->bottomTrim = bottomTrim;
    tex->pixels = pixels;
    return 1;

fail:
    free(idat);
    return 0;
}

static int gTexPrefixIdx = -1;
static int gIconPrefixIdx = -1;

static const char *TEX_PREFIXES[4] = {
    "sd:/EMPDS/textures/",
    "fat:/EMPDS/textures/",
    "EMPDS/textures/",
    "/EMPDS/textures/"
};

static const char *ICON_PREFIXES[4] = {
    "sd:/EMPDS/icons/",
    "fat:/EMPDS/icons/",
    "EMPDS/icons/",
    "/EMPDS/icons/"
};

static void norm_png_name(const char *src, char *dst, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == 0xC3 && src[i + 1]) {
            unsigned char n = (unsigned char)src[++i];
            if (n == 0xA1 || n == 0x81) c = 'a';
            else if (n == 0xA9 || n == 0x89) c = 'e';
            else if (n == 0xAD || n == 0x8D) c = 'i';
            else if (n == 0xB3 || n == 0x93) c = 'o';
            else if (n == 0xBA || n == 0x9A) c = 'u';
            else if (n == 0xB1 || n == 0x91) c = 'n';
            else continue;
        } else {
            c = (unsigned char)tolower(c);
        }
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-') {
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
}

static FILE *open_sd_dir_match(const char *dirPath, const char *target) {
    DIR *d = opendir(dirPath);
    if (!d) return NULL;
    char wantNorm[64], entNorm[64], fullPath[160];
    norm_png_name(target, wantNorm, sizeof(wantNorm));
    size_t wantLen = strlen(wantNorm);
    FILE *res = NULL;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        norm_png_name(de->d_name, entNorm, sizeof(entNorm));
        if (strcmp(entNorm, wantNorm) == 0 ||
            (wantLen > 8 && strncmp(entNorm, wantNorm, 6) == 0 && strstr(entNorm, ".png") != NULL)) {
            snprintf(fullPath, sizeof(fullPath), "%s%s", dirPath, de->d_name);
            res = fopen(fullPath, "rb");
            if (res) break;
        }
    }
    closedir(d);
    return res;
}

static FILE *open_sd_in_prefixes(const char **prefixes, int numPrefixes, int *cachedIdx, const char *filename) {
    char path[128];
    if (*cachedIdx >= 0 && *cachedIdx < numPrefixes) {
        snprintf(path, sizeof(path), "%s%s", prefixes[*cachedIdx], filename);
        FILE *f = fopen(path, "rb");
        if (f) return f;
        f = open_sd_dir_match(prefixes[*cachedIdx], filename);
        if (f) return f;
    }
    for (int i = 0; i < numPrefixes; i++) {
        snprintf(path, sizeof(path), "%s%s", prefixes[i], filename);
        FILE *f = fopen(path, "rb");
        if (f) {
            *cachedIdx = i;
            return f;
        }
    }
    for (int i = 0; i < numPrefixes; i++) {
        FILE *f = open_sd_dir_match(prefixes[i], filename);
        if (f) {
            *cachedIdx = i;
            return f;
        }
    }
    return NULL;
}

static FILE *open_sd_texture(const char *filename) {
    return open_sd_in_prefixes(TEX_PREFIXES, 4, &gTexPrefixIdx, filename);
}

static FILE *open_sd_icon(const char *filename) {
    return open_sd_in_prefixes(ICON_PREFIXES, 4, &gIconPrefixIdx, filename);
}

static FILE *open_slot_texture(int slot) {
    FILE *f = open_sd_texture(TEX_FILENAMES[slot]);
    if (f) return f;
    if (slot == TEX_BLD_CONSTRUCTION) {
        static const char *aliases[] = {
            "construc.png", "obra.png", "en_construccion.png", "build.png", "building.png", "CONSTRUC.PNG"
        };
        for (int a = 0; a < 6 && !f; a++) f = open_sd_texture(aliases[a]);
    } else if (slot == TEX_ENV_GOLD) {
        f = open_sd_texture("mina.png");
        if (!f) f = open_sd_texture("mina_oro.png");
    } else if (slot == TEX_ENV_STONE) {
        f = open_sd_texture("cantera.png");
    } else if (slot == TEX_ENV_ROCK) {
        f = open_sd_texture("piedras.png");
        if (!f) f = open_sd_texture("montana.png");
    } else if (slot == TEX_ENV_TREE) {
        f = open_sd_texture("bosque.png");
    } else if (slot == TEX_ENV_BERRY) {
        f = open_sd_texture("arbusto.png");
        if (!f) f = open_sd_texture("baya.png");
    } else if (slot == TEX_BLD_LUMBER_CAMP) {
        f = open_sd_texture("aserradero.png");
    } else if (slot == TEX_BLD_TC) {
        f = open_sd_texture("centro.png");
    } else if (slot == TEX_TERRAIN_GRASS) {
        f = open_sd_texture("pasto.png");
        if (!f) f = open_sd_texture("hierba.png");
    } else if (slot == TEX_TERRAIN_DIRT) {
        f = open_sd_texture("camino.png");
    }
    return f;
}

static void load_png_file_into(FILE *f, SDTexture *tex, uint32_t maxDim, int *counter) {
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz > 0 && (unsigned long)sz <= PNG_MAX_FILE_SIZE) {
        uint8_t *buf = (uint8_t *)malloc((size_t)sz);
        if (buf) {
            if (fread(buf, 1, (size_t)sz, f) == (size_t)sz) {
                if (decode_png_to_tex(buf, (size_t)sz, tex, maxDim)) {
                    (*counter)++;
                }
            }
            free(buf);
        }
    }
    fclose(f);
}

uint8_t textures_ensure_fat(void) {
    if (!gFatOk) {
        gFatOk = fatInitDefault() ? 1 : 0;
    }
    return gFatOk;
}

void textures_init(void) {
    memset(gTextures, 0, sizeof(gTextures));
    memset(gIcons, 0, sizeof(gIcons));
    memset(gIsoNorm, 0, sizeof(gIsoNorm));
    memset(gIsoFog, 0, sizeof(gIsoFog));
    gLoadedCount = 0;
    gIconsLoadedCount = 0;
    if (!textures_ensure_fat()) return;

    for (int i = 0; i < TEX_SLOT_COUNT; i++) {
        load_png_file_into(open_slot_texture(i), &gTextures[i], TEX_MAX_DIM, &gLoadedCount);
    }
    for (int i = 0; i < ICON_SLOT_COUNT; i++) {
        load_png_file_into(open_sd_icon(ICON_FILENAMES[i]), &gIcons[i], 24, &gIconsLoadedCount);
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
    for (int i = 0; i < ICON_SLOT_COUNT; i++) {
        if (gIcons[i].pixels) {
            free(gIcons[i].pixels);
            gIcons[i].pixels = NULL;
        }
        gIcons[i].loaded = 0;
    }
    for (int i = 0; i < 5; i++) {
        if (gIsoNorm[i].pixels) { free(gIsoNorm[i].pixels); gIsoNorm[i].pixels = NULL; }
        if (gIsoFog[i].pixels)  { free(gIsoFog[i].pixels);  gIsoFog[i].pixels = NULL; }
        gIsoNorm[i].ready = 0;
        gIsoFog[i].ready = 0;
    }
    gLoadedCount = 0;
    gIconsLoadedCount = 0;
}

int textures_loaded_count(void) {
    return gLoadedCount;
}

int icons_loaded_count(void) {
    return gIconsLoadedCount;
}

uint8_t textures_fat_ok(void) {
    return gFatOk;
}

const SDTexture *textures_get(TexSlot slot) {
    if ((int)slot < 0 || slot >= TEX_SLOT_COUNT) return NULL;
    return gTextures[slot].loaded ? &gTextures[slot] : NULL;
}

const SDTexture *icons_get(IconSlot slot) {
    if ((int)slot < 0 || slot >= ICON_SLOT_COUNT) return NULL;
    return gIcons[slot].loaded ? &gIcons[slot] : NULL;
}

const IsoTileData *textures_get_iso_tile(TexSlot terrainSlot, int halfTw, int halfTh, uint8_t fogState) {
    int idx = (int)terrainSlot - (int)TEX_TERRAIN_WATER;
    if (idx < 0 || idx >= 5 || halfTw <= 0 || halfTh <= 0) return NULL;
    const SDTexture *src = textures_get(terrainSlot);
    if (!src || !src->pixels || src->width == 0 || src->height == 0) return NULL;

    IsoTileData *cache = (fogState == 1) ? &gIsoFog[idx] : &gIsoNorm[idx];
    if (cache->ready && cache->halfTw == halfTw && cache->halfTh == halfTh && cache->pixels) {
        return cache;
    }

    int w = halfTw * 2 + 1;
    int th = halfTh * 2;
    int h = th + 1;
    u16 *buf = (u16 *)realloc(cache->pixels, (size_t)w * (size_t)h * sizeof(u16));
    if (!buf) return NULL;
    memset(buf, 0, (size_t)w * (size_t)h * sizeof(u16));

    int sw = (int)src->width;
    int sh = (int)src->height;
    u16 fallbackCol = (u16)(RGB15(4, 6, 4) | BIT(15));
    for (int i = 0; i < sw * sh; i++) {
        if (src->pixels[i]) { fallbackCol = src->pixels[i]; break; }
    }

    for (int dy = 0; dy <= th; dy++) {
        int d = (dy <= halfTh) ? dy : (th - dy);
        int span = (halfTw * d) / halfTh;
        float ndy = (float)(dy - halfTh) / (float)halfTh;
        for (int dx = -span; dx <= span; dx++) {
            float ndx = (float)dx / (float)halfTw;
            float u = 0.5f * (ndx + ndy + 1.0f);
            float v = 0.5f * (ndy - ndx + 1.0f);
            int sx = (int)(u * (float)sw);
            int sy = (int)(v * (float)sh);
            if (sx < 0) sx = 0;
            if (sx >= sw) sx = sw - 1;
            if (sy < 0) sy = 0;
            if (sy >= sh) sy = sh - 1;
            u16 c = src->pixels[sy * sw + sx];
            if (!c) c = fallbackCol;
            if (fogState == 1) c = (u16)(((c >> 1) & 0x3DEF) | BIT(15));
            buf[dy * w + (halfTw + dx)] = c;
        }
    }

    cache->pixels = buf;
    cache->width = (int16_t)w;
    cache->height = (int16_t)h;
    cache->halfTw = (int16_t)halfTw;
    cache->halfTh = (int16_t)halfTh;
    cache->ready = 1;
    return cache;
}
