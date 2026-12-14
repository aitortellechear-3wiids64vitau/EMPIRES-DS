#include "net.h"
#include "game.h"
#include "music.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <malloc.h>
#include <string.h>
#include <stdio.h>

#define EMP_MAGIC 0x53444D45u // "EMDS"
#define SOC_ALIGN 0x1000
#define SOC_BUFFERSIZE 0x100000

static u32 *gSocBuf = NULL;
static uint8_t gSocInited = 0;
static uint8_t gAcInited = 0;
static uint32_t gMyIpNet = 0;

typedef struct __attribute__((packed)) {
    uint16_t wood;
    uint16_t food;
    uint16_t gold;
    uint16_t stone;
    uint8_t age;
    uint8_t civ;
    uint8_t pop;
    uint8_t popCap;
    uint16_t kills;
} NetFactionSnap;

typedef struct __attribute__((packed)) {
    uint8_t idx;
    uint8_t owner;
    uint8_t type;
    uint8_t built;
    uint8_t tx;
    uint8_t ty;
    int16_t hp;
    int8_t queueType;
    uint8_t queueSec;
} NetBldSnap;

#define BLDS_PER_CHUNK 24
#define BLD_CHUNKS ((MAX_BUILDINGS + BLDS_PER_CHUNK - 1) / BLDS_PER_CHUNK)
typedef struct __attribute__((packed)) {
    NetHeader hdr;
    NetFactionSnap factions[2];
    uint8_t bldCount;
    uint8_t gameOver;
    uint8_t playerWon;
    uint8_t bldPage;
    NetBldSnap blds[BLDS_PER_CHUNK];
} NetWorldSyncPacket;

typedef struct __attribute__((packed)) {
    uint8_t idx;
    uint8_t owner;
    uint8_t type;
    uint8_t state;
    int16_t xTile8;
    int16_t yTile8;
    int16_t hp;
} NetUnitSnap;

#define UNITS_PER_CHUNK 24
#define UNIT_CHUNKS ((MAX_UNITS + UNITS_PER_CHUNK - 1) / UNITS_PER_CHUNK)
typedef struct __attribute__((packed)) {
    NetHeader hdr;
    uint8_t chunkIdx;
    uint8_t count;
    uint16_t pad;
    NetUnitSnap units[UNITS_PER_CHUNK];
} NetUnitChunkPacket;

typedef char emp_chk_hdr[(sizeof(NetHeader) == 12) ? 1 : -1];
typedef char emp_chk_cmd[(sizeof(NetCmdPacket) == 40) ? 1 : -1];
typedef char emp_chk_ws[(sizeof(NetWorldSyncPacket) == 284) ? 1 : -1];
typedef char emp_chk_uc[(sizeof(NetUnitChunkPacket) == 256) ? 1 : -1];

static int ensure_soc_ready(void) {
    if (!gAcInited) {
        if (R_SUCCEEDED(acInit())) gAcInited = 1;
    }
    if (gSocInited) return 1;
    if (!gSocBuf) {
        gSocBuf = (u32 *)memalign(SOC_ALIGN, SOC_BUFFERSIZE);
        if (!gSocBuf) return 0;
    }
    if (R_FAILED(socInit(gSocBuf, SOC_BUFFERSIZE))) {
        return 0;
    }
    gSocInited = 1;
    return 1;
}

void lan_shutdown(void) {
    if (gSocInited) {
        socExit();
        gSocInited = 0;
    }
    if (gSocBuf) {
        free(gSocBuf);
        gSocBuf = NULL;
    }
    if (gAcInited) {
        acExit();
        gAcInited = 0;
    }
}

static int open_lan_socket(void) {
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) return -1;

    int yes = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));

    int flags = fcntl(sock, F_GETFL, 0);
    if (flags >= 0) fcntl(sock, F_SETFL, flags | O_NONBLOCK);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(EMP_NET_PORT);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(sock);
        return -1;
    }
    return sock;
}

static void send_pkt(const LanSession *lan, uint32_t ip, const void *buf, size_t len) {
    if (lan->sock < 0) return;
    struct sockaddr_in dst;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(EMP_NET_PORT);
    dst.sin_addr.s_addr = ip;
    sendto(lan->sock, buf, len, 0, (struct sockaddr *)&dst, sizeof(dst));
}

static ssize_t recv_pkt(const LanSession *lan, void *outBuf, size_t maxLen, struct sockaddr_in *outFrom) {
    if (lan->sock < 0) return -1;
    struct sockaddr_in tmpFrom;
    socklen_t flen = sizeof(tmpFrom);
    ssize_t n = recvfrom(lan->sock, outBuf, maxLen, 0, (struct sockaddr *)&tmpFrom, &flen);
    if (outFrom && n > 0) *outFrom = tmpFrom;
    return n;
}

void lan_init(LanSession *lan) {
    memset(lan, 0, sizeof(LanSession));
    lan->sock = -1;
    lan->state = LAN_NONE;
}

void lan_close(LanSession *lan) {
    lan->isNifi = 0;
    if (lan->sock >= 0) {
        close(lan->sock);
        lan->sock = -1;
    }
    lan->state = LAN_NONE;
    lan->peerFound = 0;
    lan->myIpStr[0] = '\0';
    lan->peerIpStr[0] = '\0';
}

void lan_start_connect(LanSession *lan, uint8_t asHost, uint8_t myCiv) {
    (void)myCiv;
    lan_close(lan);
    lan->isHost = asHost;
    lan->isNifi = 0;
    lan->state = LAN_CONNECTING;
    lan->timer = 0;
    snprintf(lan->statusText, sizeof(lan->statusText), "INICIANDO WIFI 3DS...");

    if (!ensure_soc_ready()) {
        lan->state = LAN_ERROR;
        snprintf(lan->statusText, sizeof(lan->statusText), "ERROR SOC:U WIFI");
        return;
    }
    lan->wifiReady = 1;
}

void lan_start_nifi(LanSession *lan, uint8_t asHost, uint8_t myCiv) {
    (void)asHost;
    (void)myCiv;
    lan_close(lan);
    lan->state = LAN_ERROR;
    snprintf(lan->statusText, sizeof(lan->statusText), "USA LAN WIFI PARA CROSS-PLAY");
}

void lan_guest_send_join(LanSession *lan, uint8_t myCiv) {
    if (!lan->peerFound || lan->sock < 0) return;
    NetHeader pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.magic = EMP_MAGIC;
    pkt.type = 2;
    pkt.civ = myCiv;
    send_pkt(lan, lan->peerAddr, &pkt, sizeof(pkt));
    snprintf(lan->statusText, sizeof(lan->statusText), "UNIENDOSE A PARTIDA...");
}

void lan_host_send_start(LanSession *lan, uint8_t hostCiv, uint8_t guestCiv, uint8_t mapType, uint32_t seed) {
    if (!lan->peerFound || lan->sock < 0) return;
    NetHeader pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.magic = EMP_MAGIC;
    pkt.type = 3;
    pkt.civ = hostCiv;
    pkt.extra = (uint8_t)((guestCiv & 0x0Fu) | ((mapType & 0x0Fu) << 4));
    pkt.seed = seed;
    send_pkt(lan, lan->peerAddr, &pkt, sizeof(pkt));
    send_pkt(lan, lan->peerAddr, &pkt, sizeof(pkt));
    lan->state = LAN_PLAYING;
    lan->matchSeed = seed;
}

void lan_send_cmd(LanSession *lan, const NetCmdPacket *cmd) {
    if (lan->sock < 0 || lan->peerAddr == 0) return;
    send_pkt(lan, lan->peerAddr, cmd, sizeof(*cmd));
}

void lan_tick_lobby(LanSession *lan, GameState *g, uint8_t myCiv) {
    if (lan->state == LAN_CONNECTING) {
        u32 wifiSt = 0;
        if (R_SUCCEEDED(ACU_GetWifiStatus(&wifiSt)) && wifiSt == 0) {
            lan->timer++;
            if (lan->timer > 120) {
                lan->state = LAN_ERROR;
                snprintf(lan->statusText, sizeof(lan->statusText), "SIN WIFI (ACTIVA CONEXION)");
            }
            return;
        }
        uint32_t ipRaw = (uint32_t)gethostid();
        if (ipRaw == 0 || ipRaw == htonl(INADDR_LOOPBACK)) {
            lan->timer++;
            if (lan->timer > 180) {
                lan->state = LAN_ERROR;
                snprintf(lan->statusText, sizeof(lan->statusText), "SIN IP WIFI EN 3DS");
            }
            return;
        }
        gMyIpNet = ipRaw;
        struct in_addr addr;
        addr.s_addr = ipRaw;
        snprintf(lan->myIpStr, sizeof(lan->myIpStr), "%s", inet_ntoa(addr));
        lan->sock = open_lan_socket();
        if (lan->sock < 0) {
            lan->state = LAN_ERROR;
            snprintf(lan->statusText, sizeof(lan->statusText), "ERROR SOCKET UDP");
            return;
        }
        lan->state = lan->isHost ? LAN_HOST_LOBBY : LAN_GUEST_SEARCH;
        snprintf(lan->statusText, sizeof(lan->statusText),
                 lan->isHost ? "ESPERANDO RIVAL (DS/3DS/VITA)..." : "BUSCANDO PARTIDA LAN...");
        return;
    }

    if (lan->sock < 0) return;

    lan->timer++;
    if (lan->isHost && lan->state == LAN_HOST_LOBBY && (lan->timer % 25) == 0) {
        NetHeader hello;
        memset(&hello, 0, sizeof(hello));
        hello.magic = EMP_MAGIC;
        hello.type = 1;
        hello.civ = myCiv;
        send_pkt(lan, htonl(INADDR_BROADCAST), &hello, sizeof(hello));
        if (gMyIpNet != 0) {
            uint32_t subBcast = (gMyIpNet & htonl(0xFFFFFF00u)) | htonl(0x000000FFu);
            send_pkt(lan, subBcast, &hello, sizeof(hello));
        }
    }

    static uint8_t rxBuf[1500] __attribute__((aligned(4)));
    struct sockaddr_in from;
    for (int i = 0; i < 6; i++) {
        ssize_t n = recv_pkt(lan, rxBuf, sizeof(rxBuf), &from);
        if (n < (ssize_t)sizeof(NetHeader)) break;
        if (gMyIpNet != 0 && from.sin_addr.s_addr == gMyIpNet) continue;
        NetHeader *hdr = (NetHeader *)rxBuf;
        if (hdr->magic != EMP_MAGIC) continue;

        if (lan->isHost && hdr->type == 2) {
            lan->peerFound = 1;
            lan->peerAddr = from.sin_addr.s_addr;
            lan->peerCiv = hdr->civ % CIV_COUNT;
            snprintf(lan->peerIpStr, sizeof(lan->peerIpStr), "%s", inet_ntoa(from.sin_addr));
            snprintf(lan->statusText, sizeof(lan->statusText), "RIVAL LISTO! PULSA START");
        } else if (!lan->isHost && hdr->type == 1) {
            lan->peerFound = 1;
            lan->peerAddr = from.sin_addr.s_addr;
            lan->peerCiv = hdr->civ % CIV_COUNT;
            snprintf(lan->peerIpStr, sizeof(lan->peerIpStr), "%s", inet_ntoa(from.sin_addr));
            snprintf(lan->statusText, sizeof(lan->statusText), "HOST HALLADO! PULSA A");
        } else if (!lan->isHost && hdr->type == 3) {
            lan->peerFound = 1;
            lan->peerAddr = from.sin_addr.s_addr;
            lan->state = LAN_PLAYING;
            lan->matchSeed = hdr->seed;
            g->localFaction = FACTION_AI1;
            g->rivalCount = 1;
            g->difficulty = DIFF_NORMAL;
            g->menuCiv = (CivId)((hdr->extra & 0x0Fu) % CIV_COUNT);
            MapType mtype = (MapType)(((hdr->extra >> 4) & 0x0Fu) % MAP_COUNT);
            game_start_match_full(g, (CivId)(hdr->civ % CIV_COUNT), g->menuCiv, mtype, hdr->seed);
            music_set_mode(MUSIC_MODE_START);
            break;
        }
    }
}

void lan_tick_match(LanSession *lan, GameState *g) {
    if (lan->state != LAN_PLAYING || lan->sock < 0) return;

    static uint8_t rxBuf[1500] __attribute__((aligned(4)));
    struct sockaddr_in from;
    for (int iter = 0; iter < 12; iter++) {
        ssize_t n = recv_pkt(lan, rxBuf, sizeof(rxBuf), &from);
        if (n < (ssize_t)sizeof(NetHeader)) break;
        if (gMyIpNet != 0 && from.sin_addr.s_addr == gMyIpNet) continue;
        NetHeader *hdr = (NetHeader *)rxBuf;
        if (hdr->magic != EMP_MAGIC) continue;

        if (lan->isHost && hdr->type == 4 && n >= (ssize_t)sizeof(NetCmdPacket)) {
            const NetCmdPacket *cmd = (const NetCmdPacket *)rxBuf;
            game_apply_remote_cmd(g, FACTION_AI1, cmd);
        } else if (!lan->isHost && hdr->type == 5 && n >= (ssize_t)sizeof(NetWorldSyncPacket)) {
            const NetWorldSyncPacket *ws = (const NetWorldSyncPacket *)rxBuf;
            for (int f = 0; f < 2; f++) {
                g->factions[f].wood = ws->factions[f].wood;
                g->factions[f].food = ws->factions[f].food;
                g->factions[f].gold = ws->factions[f].gold;
                g->factions[f].stone = ws->factions[f].stone;
                g->factions[f].age = (AgeId)ws->factions[f].age;
                g->factions[f].civ = (CivId)ws->factions[f].civ;
                g->factions[f].pop = ws->factions[f].pop;
                g->factions[f].popCap = ws->factions[f].popCap;
                g->factions[f].kills = ws->factions[f].kills;
            }
            int page = (int)ws->bldPage;
            if (page < BLD_CHUNKS) {
                int base = page * BLDS_PER_CHUNK;
                int end = base + BLDS_PER_CHUNK;
                if (end > MAX_BUILDINGS) end = MAX_BUILDINGS;
                for (int i = base; i < end; i++) g->buildings[i].active = 0;
                int bc = ws->bldCount > BLDS_PER_CHUNK ? BLDS_PER_CHUNK : ws->bldCount;
                for (int i = 0; i < bc; i++) {
                    const NetBldSnap *bs = &ws->blds[i];
                    if (bs->idx >= MAX_BUILDINGS || bs->type >= BLD_TYPE_COUNT) continue;
                    Building *b = &g->buildings[bs->idx];
                    b->active = 1;
                    b->owner = bs->owner;
                    b->type = bs->type;
                    b->built = bs->built;
                    b->tx = bs->tx;
                    b->ty = bs->ty;
                    b->hp = bs->hp;
                    b->maxHp = (int16_t)BLD_STATS[bs->type].maxHp;
                    b->queueType = bs->queueType;
                    b->queueTimer = (int16_t)(bs->queueSec * 6);
                }
            }
            if (ws->gameOver) {
                g->gameOver = 1;
                g->playerWon = !ws->playerWon;
            }
        } else if (!lan->isHost && hdr->type == 6 && n >= (ssize_t)sizeof(NetUnitChunkPacket)) {
            const NetUnitChunkPacket *uc = (const NetUnitChunkPacket *)rxBuf;
            if (uc->chunkIdx < UNIT_CHUNKS) {
                int base = uc->chunkIdx * UNITS_PER_CHUNK;
                int end = base + UNITS_PER_CHUNK;
                if (end > MAX_UNITS) end = MAX_UNITS;
                for (int i = base; i < end; i++) g->units[i].active = 0;
                int cnt = uc->count > UNITS_PER_CHUNK ? UNITS_PER_CHUNK : uc->count;
                for (int i = 0; i < cnt; i++) {
                    const NetUnitSnap *us = &uc->units[i];
                    if (us->idx >= MAX_UNITS || us->type >= UNIT_TYPE_COUNT) continue;
                    Unit *u = &g->units[us->idx];
                    int32_t newX = ((int32_t)us->xTile8) << 4;
                    int32_t newY = ((int32_t)us->yTile8) << 4;
                    int32_t isoDx = (newX - u->xFp) - (newY - u->yFp);
                    if (isoDx < -4) u->facingLeft = 1;
                    else if (isoDx > 4) u->facingLeft = 0;
                    u->active = 1;
                    u->owner = us->owner;
                    u->type = us->type;
                    u->state = us->state;
                    u->xFp = newX;
                    u->yFp = newY;
                    u->hp = us->hp;
                    u->maxHp = (int16_t)UNIT_STATS[us->type].maxHp;
                }
            }
        }
    }

    if (lan->isHost && (g->frameCount % 6) == 0) {
        int bldSweep = (int)((g->frameCount / 6) % BLD_CHUNKS);
        static NetWorldSyncPacket ws;
        for (int page = 0; page < BLD_CHUNKS; page++) {
            int start = page * BLDS_PER_CHUNK;
            int end = start + BLDS_PER_CHUNK;
            if (end > MAX_BUILDINGS) end = MAX_BUILDINGS;
            int hasActive = 0;
            for (int i = start; i < end; i++) {
                if (g->buildings[i].active) { hasActive = 1; break; }
            }
            if (page != 0 && page != bldSweep && !hasActive) continue;

            memset(&ws, 0, sizeof(ws));
            ws.hdr.magic = EMP_MAGIC;
            ws.hdr.type = 5;
            ws.hdr.seq = ++lan->seqCounter;
            ws.hdr.extra = (uint8_t)page;
            for (int f = 0; f < 2; f++) {
                ws.factions[f].wood = (uint16_t)g->factions[f].wood;
                ws.factions[f].food = (uint16_t)g->factions[f].food;
                ws.factions[f].gold = (uint16_t)g->factions[f].gold;
                ws.factions[f].stone = (uint16_t)g->factions[f].stone;
                ws.factions[f].age = (uint8_t)g->factions[f].age;
                ws.factions[f].civ = (uint8_t)g->factions[f].civ;
                ws.factions[f].pop = (uint8_t)g->factions[f].pop;
                ws.factions[f].popCap = (uint8_t)g->factions[f].popCap;
                ws.factions[f].kills = (uint16_t)g->factions[f].kills;
            }
            ws.gameOver = g->gameOver;
            ws.playerWon = g->playerWon;
            ws.bldPage = (uint8_t)page;
            int bc = 0;
            for (int i = start; i < end && bc < BLDS_PER_CHUNK; i++) {
                if (!g->buildings[i].active) continue;
                NetBldSnap *bs = &ws.blds[bc++];
                bs->idx = (uint8_t)i;
                bs->owner = g->buildings[i].owner;
                bs->type = g->buildings[i].type;
                bs->built = g->buildings[i].built;
                bs->tx = (uint8_t)g->buildings[i].tx;
                bs->ty = (uint8_t)g->buildings[i].ty;
                bs->hp = g->buildings[i].hp;
                bs->queueType = (int8_t)g->buildings[i].queueType;
                bs->queueSec = (uint8_t)(g->buildings[i].queueTimer / 6);
            }
            ws.bldCount = (uint8_t)bc;
            send_pkt(lan, lan->peerAddr, &ws, sizeof(ws));
        }

        int unitSweep = (int)((g->frameCount / 6) % UNIT_CHUNKS);
        static NetUnitChunkPacket uc;
        for (int chunk = 0; chunk < UNIT_CHUNKS; chunk++) {
            int start = chunk * UNITS_PER_CHUNK;
            int end = start + UNITS_PER_CHUNK;
            if (end > MAX_UNITS) end = MAX_UNITS;
            int cnt = 0;
            for (int i = start; i < end; i++) {
                if (g->units[i].active) cnt++;
            }
            if (cnt == 0 && chunk != unitSweep) continue;

            memset(&uc, 0, sizeof(uc));
            uc.hdr.magic = EMP_MAGIC;
            uc.hdr.type = 6;
            uc.chunkIdx = (uint8_t)chunk;
            int out = 0;
            for (int i = start; i < end && out < UNITS_PER_CHUNK; i++) {
                if (!g->units[i].active) continue;
                NetUnitSnap *us = &uc.units[out++];
                us->idx = (uint8_t)i;
                us->owner = g->units[i].owner;
                us->type = g->units[i].type;
                us->state = g->units[i].state;
                us->xTile8 = (int16_t)(g->units[i].xFp >> 4);
                us->yTile8 = (int16_t)(g->units[i].yFp >> 4);
                us->hp = g->units[i].hp;
            }
            uc.count = (uint8_t)out;
            send_pkt(lan, lan->peerAddr, &uc, sizeof(uc));
        }
    }
}
