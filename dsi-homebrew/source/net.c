#include "net.h"
#include "game.h"
#include <dswifi9.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>

#define EMP_MAGIC 0x53444D45u // "EMDS"

#define NIFI_QUEUE_SLOTS 8
#define NIFI_MAX_PAYLOAD 1400
#define NIFI_HDR_LEN 24

typedef struct {
    volatile uint16_t len;
    uint8_t data[NIFI_MAX_PAYLOAD];
} NifiSlot;

static NifiSlot nifiRxQueue[NIFI_QUEUE_SLOTS];
static volatile int nifiRxHead = 0;
static volatile int nifiRxTail = 0;
static uint16_t nifiTxSeq = 0;

static void nifi_packet_handler(int packetID, int readlength) {
    if (readlength <= NIFI_HDR_LEN || readlength > 1520) return;

    static uint8_t rawBuf[1536] __attribute__((aligned(4)));
    Wifi_RxRawReadPacket(packetID, readlength, (unsigned short *)rawBuf);

    // Scan after minimum MAC/RX header offset for EMP_MAGIC ("EMDS" = 45 4D 44 53)
    int limit = readlength - (int)sizeof(NetHeader);
    if (limit > 56) limit = 56;
    int foundOff = -1;
    for (int off = 16; off <= limit; off++) {
        if (rawBuf[off] == 0x45 && rawBuf[off + 1] == 0x4D &&
            rawBuf[off + 2] == 0x44 && rawBuf[off + 3] == 0x53) {
            foundOff = off;
            break;
        }
    }
    if (foundOff < 0) return;

    int payloadLen = readlength - foundOff;
    if (payloadLen < (int)sizeof(NetHeader) || payloadLen > NIFI_MAX_PAYLOAD) return;

    int nextHead = (nifiRxHead + 1) % NIFI_QUEUE_SLOTS;
    if (nextHead == nifiRxTail) return; // Drop if full

    memcpy(nifiRxQueue[nifiRxHead].data, rawBuf + foundOff, (size_t)payloadLen);
    nifiRxQueue[nifiRxHead].len = (uint16_t)payloadLen;
    nifiRxHead = nextHead;
}

static void nifi_send_raw(const LanSession *lan, const void *buf, size_t len) {
    if (len > NIFI_MAX_PAYLOAD) return;
    static uint8_t txFrame[NIFI_HDR_LEN + NIFI_MAX_PAYLOAD + 4] __attribute__((aligned(4)));
    memset(txFrame, 0, NIFI_HDR_LEN);

    // IEEE 802.11 Data frame header (24 bytes)
    txFrame[0] = 0x08;
    txFrame[1] = 0x00;
    // Broadcast destination + BSSID
    memset(txFrame + 4, 0xFF, 6);
    memset(txFrame + 16, 0xFF, 6);
    // Source MAC (locally administered)
    txFrame[10] = 0x02;
    txFrame[11] = 'E';
    txFrame[12] = 'M';
    txFrame[13] = 'P';
    txFrame[14] = 'D';
    txFrame[15] = lan->isHost ? 0x01 : 0x02;

    uint16_t seq = (uint16_t)((nifiTxSeq++) << 4);
    txFrame[22] = (uint8_t)(seq & 0xFF);
    txFrame[23] = (uint8_t)(seq >> 8);

    memcpy(txFrame + NIFI_HDR_LEN, buf, len);
    size_t total = NIFI_HDR_LEN + len;
    if (total & 1) txFrame[total++] = 0;

    Wifi_RawTxFrame((u16)total, 0x000A, (u16 *)txFrame);
}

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

typedef struct __attribute__((packed)) {
    NetHeader hdr;
    NetFactionSnap factions[2];
    uint8_t bldCount;
    uint8_t gameOver;
    uint8_t playerWon;
    uint8_t pad;
    NetBldSnap blds[MAX_BUILDINGS];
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

#define UNITS_PER_CHUNK 88
typedef struct __attribute__((packed)) {
    NetHeader hdr;
    uint8_t chunkIdx;
    uint8_t count;
    uint16_t pad;
    NetUnitSnap units[UNITS_PER_CHUNK];
} NetUnitChunkPacket;

static int open_lan_socket(void) {
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) return -1;

    int yes = 1;
    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));

    int nonblock = 1;
    ioctl(sock, FIONBIO, &nonblock);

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
    if (lan->isNifi) {
        nifi_send_raw(lan, buf, len);
        return;
    }
    if (lan->sock < 0) return;
    struct sockaddr_in dst;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(EMP_NET_PORT);
    dst.sin_addr.s_addr = ip;
    sendto(lan->sock, buf, len, 0, (struct sockaddr *)&dst, sizeof(dst));
}

static ssize_t recv_pkt(const LanSession *lan, void *outBuf, size_t maxLen, struct sockaddr_in *outFrom) {
    if (lan->isNifi) {
        if (nifiRxTail == nifiRxHead) return -1;
        uint16_t len = nifiRxQueue[nifiRxTail].len;
        if (len > maxLen) len = (uint16_t)maxLen;
        memcpy(outBuf, nifiRxQueue[nifiRxTail].data, len);
        nifiRxTail = (nifiRxTail + 1) % NIFI_QUEUE_SLOTS;
        if (outFrom) memset(outFrom, 0, sizeof(*outFrom));
        return (ssize_t)len;
    }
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
    if (lan->isNifi) {
        Wifi_SetPromiscuousMode(0);
        Wifi_RawSetPacketHandler(NULL);
        lan->isNifi = 0;
    }
    if (lan->sock >= 0) {
        close(lan->sock);
        lan->sock = -1;
    }
    nifiRxHead = 0;
    nifiRxTail = 0;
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
    snprintf(lan->statusText, sizeof(lan->statusText), "CONECTANDO WIFI WFC...");

    if (!lan->wifiReady) {
        if (!Wifi_InitDefault(INIT_ONLY)) {
            lan->state = LAN_ERROR;
            snprintf(lan->statusText, sizeof(lan->statusText), "ERROR HARDWARE WIFI");
            return;
        }
        lan->wifiReady = 1;
    }
    Wifi_AutoConnect();
}

void lan_start_nifi(LanSession *lan, uint8_t asHost, uint8_t myCiv) {
    (void)myCiv;
    lan_close(lan);
    lan->isHost = asHost;
    lan->isNifi = 1;
    lan->timer = 0;

    if (!lan->wifiReady) {
        if (!Wifi_InitDefault(INIT_ONLY)) {
            lan->state = LAN_ERROR;
            snprintf(lan->statusText, sizeof(lan->statusText), "ERROR RADIO LOCAL");
            return;
        }
        lan->wifiReady = 1;
    }

    Wifi_SetPromiscuousMode(1);
    Wifi_RawSetPacketHandler(nifi_packet_handler);
    Wifi_SetChannel(10);
    Wifi_EnableWifi();

    snprintf(lan->myIpStr, sizeof(lan->myIpStr), "NIFI CH.10");
    lan->state = asHost ? LAN_HOST_LOBBY : LAN_GUEST_SEARCH;
    snprintf(lan->statusText, sizeof(lan->statusText),
             asHost ? "NIFI: ESPERANDO OTRA DS..." : "NIFI: BUSCANDO HOST...");
}

void lan_guest_send_join(LanSession *lan, uint8_t myCiv) {
    if (!lan->peerFound) return;
    if (!lan->isNifi && lan->sock < 0) return;
    NetHeader pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.magic = EMP_MAGIC;
    pkt.type = 2;
    pkt.civ = myCiv;
    send_pkt(lan, lan->peerAddr, &pkt, sizeof(pkt));
}

void lan_host_send_start(LanSession *lan, uint8_t hostCiv, uint8_t guestCiv, uint32_t seed) {
    if (!lan->peerFound) return;
    if (!lan->isNifi && lan->sock < 0) return;
    NetHeader pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.magic = EMP_MAGIC;
    pkt.type = 3;
    pkt.civ = hostCiv;
    pkt.extra = guestCiv;
    pkt.seed = seed;
    // Send 3x on NiFi to prevent dropped start packet
    int repeats = lan->isNifi ? 3 : 1;
    for (int r = 0; r < repeats; r++) {
        send_pkt(lan, lan->peerAddr, &pkt, sizeof(pkt));
    }
    lan->state = LAN_PLAYING;
    lan->matchSeed = seed;
}

void lan_send_cmd(LanSession *lan, const NetCmdPacket *cmd) {
    if (!lan->isNifi && (lan->sock < 0 || lan->peerAddr == 0)) return;
    send_pkt(lan, lan->peerAddr, cmd, sizeof(*cmd));
}

void lan_tick_lobby(LanSession *lan, GameState *g, uint8_t myCiv) {
    if (!lan->isNifi && lan->state == LAN_CONNECTING) {
        int st = Wifi_AssocStatus();
        if (st == ASSOCSTATUS_ASSOCIATED) {
            struct in_addr gw, mask, d1, d2;
            struct in_addr ip = Wifi_GetIPInfo(&gw, &mask, &d1, &d2);
            snprintf(lan->myIpStr, sizeof(lan->myIpStr), "%s", inet_ntoa(ip));
            lan->sock = open_lan_socket();
            if (lan->sock < 0) {
                lan->state = LAN_ERROR;
                snprintf(lan->statusText, sizeof(lan->statusText), "ERROR SOCKET UDP");
                return;
            }
            lan->state = lan->isHost ? LAN_HOST_LOBBY : LAN_GUEST_SEARCH;
            snprintf(lan->statusText, sizeof(lan->statusText),
                     lan->isHost ? "ESPERANDO RIVAL DS..." : "BUSCANDO PARTIDA LAN...");
        } else if (st == ASSOCSTATUS_CANNOTCONNECT) {
            lan->state = LAN_ERROR;
            snprintf(lan->statusText, sizeof(lan->statusText), "SIN WIFI (CONFIGURA WFC)");
        }
        return;
    }

    if (!lan->isNifi && lan->sock < 0) return;

    lan->timer++;
    if (lan->isHost && lan->state == LAN_HOST_LOBBY && (lan->timer % 25) == 0) {
        NetHeader hello;
        memset(&hello, 0, sizeof(hello));
        hello.magic = EMP_MAGIC;
        hello.type = 1;
        hello.civ = myCiv;
        send_pkt(lan, htonl(INADDR_BROADCAST), &hello, sizeof(hello));
    }

    static uint8_t rxBuf[1500] __attribute__((aligned(4)));
    struct sockaddr_in from;
    for (int i = 0; i < 4; i++) {
        ssize_t n = recv_pkt(lan, rxBuf, sizeof(rxBuf), &from);
        if (n < (ssize_t)sizeof(NetHeader)) break;
        NetHeader *hdr = (NetHeader *)rxBuf;
        if (hdr->magic != EMP_MAGIC) continue;

        if (lan->isHost && hdr->type == 2) {
            lan->peerFound = 1;
            lan->peerAddr = from.sin_addr.s_addr;
            lan->peerCiv = hdr->civ % CIV_COUNT;
            if (lan->isNifi) snprintf(lan->peerIpStr, sizeof(lan->peerIpStr), "NIFI-P2");
            else snprintf(lan->peerIpStr, sizeof(lan->peerIpStr), "%s", inet_ntoa(from.sin_addr));
            snprintf(lan->statusText, sizeof(lan->statusText), "RIVAL LISTO! PULSA START");
        } else if (!lan->isHost && hdr->type == 1) {
            lan->peerFound = 1;
            lan->peerAddr = from.sin_addr.s_addr;
            lan->peerCiv = hdr->civ % CIV_COUNT;
            if (lan->isNifi) snprintf(lan->peerIpStr, sizeof(lan->peerIpStr), "NIFI-HOST");
            else snprintf(lan->peerIpStr, sizeof(lan->peerIpStr), "%s", inet_ntoa(from.sin_addr));
            snprintf(lan->statusText, sizeof(lan->statusText), "HOST HALLADO! PULSA A");
        } else if (!lan->isHost && hdr->type == 3) {
            lan->peerFound = 1;
            lan->peerAddr = from.sin_addr.s_addr;
            lan->state = LAN_PLAYING;
            lan->matchSeed = hdr->seed;
            g->localFaction = FACTION_AI1;
            g->rivalCount = 1;
            g->menuCiv = (CivId)(hdr->extra % CIV_COUNT);
            game_start_match_seeded(g, (CivId)(hdr->civ % CIV_COUNT), (CivId)(hdr->extra % CIV_COUNT), hdr->seed);
            break;
        }
    }
}

void lan_tick_match(LanSession *lan, GameState *g) {
    if (lan->state != LAN_PLAYING) return;
    if (!lan->isNifi && lan->sock < 0) return;

    static uint8_t rxBuf[1500] __attribute__((aligned(4)));
    struct sockaddr_in from;
    for (int iter = 0; iter < 6; iter++) {
        ssize_t n = recv_pkt(lan, rxBuf, sizeof(rxBuf), &from);
        if (n < (ssize_t)sizeof(NetHeader)) break;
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
            for (int i = 0; i < MAX_BUILDINGS; i++) g->buildings[i].active = 0;
            int bc = ws->bldCount > MAX_BUILDINGS ? MAX_BUILDINGS : ws->bldCount;
            for (int i = 0; i < bc; i++) {
                const NetBldSnap *bs = &ws->blds[i];
                if (bs->idx >= MAX_BUILDINGS) continue;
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
            if (ws->gameOver) {
                g->gameOver = 1;
                g->playerWon = !ws->playerWon;
            }
        } else if (!lan->isHost && hdr->type == 6 && n >= (ssize_t)sizeof(NetUnitChunkPacket)) {
            const NetUnitChunkPacket *uc = (const NetUnitChunkPacket *)rxBuf;
            int base = uc->chunkIdx * UNITS_PER_CHUNK;
            int end = base + UNITS_PER_CHUNK;
            if (end > MAX_UNITS) end = MAX_UNITS;
            for (int i = base; i < end; i++) g->units[i].active = 0;
            int cnt = uc->count > UNITS_PER_CHUNK ? UNITS_PER_CHUNK : uc->count;
            for (int i = 0; i < cnt; i++) {
                const NetUnitSnap *us = &uc->units[i];
                if (us->idx >= MAX_UNITS) continue;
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

    // Host broadcasts authoritative state snapshots ~10x/sec
    if (lan->isHost && (g->frameCount % 6) == 0) {
        static NetWorldSyncPacket ws;
        memset(&ws, 0, sizeof(ws));
        ws.hdr.magic = EMP_MAGIC;
        ws.hdr.type = 5;
        ws.hdr.seq = ++lan->seqCounter;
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
        int bc = 0;
        for (int i = 0; i < MAX_BUILDINGS && bc < MAX_BUILDINGS; i++) {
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

        static NetUnitChunkPacket uc;
        for (int chunk = 0; chunk < 2; chunk++) {
            memset(&uc, 0, sizeof(uc));
            uc.hdr.magic = EMP_MAGIC;
            uc.hdr.type = 6;
            uc.chunkIdx = (uint8_t)chunk;
            int start = chunk * UNITS_PER_CHUNK;
            int end = start + UNITS_PER_CHUNK;
            if (end > MAX_UNITS) end = MAX_UNITS;
            int cnt = 0;
            for (int i = start; i < end; i++) {
                if (!g->units[i].active) continue;
                NetUnitSnap *us = &uc.units[cnt++];
                us->idx = (uint8_t)i;
                us->owner = g->units[i].owner;
                us->type = g->units[i].type;
                us->state = g->units[i].state;
                us->xTile8 = (int16_t)(g->units[i].xFp >> 4);
                us->yTile8 = (int16_t)(g->units[i].yFp >> 4);
                us->hp = g->units[i].hp;
            }
            uc.count = (uint8_t)cnt;
            send_pkt(lan, lan->peerAddr, &uc, sizeof(uc));
        }
    }
}
