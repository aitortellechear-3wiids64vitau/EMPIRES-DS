#include "net.h"
#include "game.h"
#include "music.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <nn/ac.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define EMP_MAGIC 0x53444D45u // Little-endian "EMDS"
#define BLDS_PER_CHUNK 24
#define BLD_CHUNKS ((MAX_BUILDINGS + BLDS_PER_CHUNK - 1) / BLDS_PER_CHUNK)
#define UNITS_PER_CHUNK 24
#define UNIT_CHUNKS ((MAX_UNITS + UNITS_PER_CHUNK - 1) / UNITS_PER_CHUNK)
#define WIRE_HDR_SIZE 12
#define WIRE_CMD_SIZE 40
#define WIRE_WS_SIZE 284
#define WIRE_UC_SIZE 256

static uint8_t gAcInited = 0;
static uint32_t gMyIpHost = 0;

static void put_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void put_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint16_t get_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t get_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void pack_hdr(uint8_t *buf, uint8_t type, uint8_t seq, uint8_t civ, uint8_t extra, uint32_t seed) {
    put_le32(buf + 0, EMP_MAGIC);
    buf[4] = type;
    buf[5] = seq;
    buf[6] = civ;
    buf[7] = extra;
    put_le32(buf + 8, seed);
}

static void format_ipv4_net(uint32_t ipNet, char *out, size_t outSz) {
    uint32_t h = ntohl(ipNet);
    snprintf(out, outSz, "%u.%u.%u.%u",
             (unsigned)((h >> 24) & 0xFFu),
             (unsigned)((h >> 16) & 0xFFu),
             (unsigned)((h >> 8) & 0xFFu),
             (unsigned)(h & 0xFFu));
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

static void send_pkt(const LanSession *lan, uint32_t ipNet, const void *buf, size_t len) {
    if (lan->sock < 0) return;
    struct sockaddr_in dst;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(EMP_NET_PORT);
    dst.sin_addr.s_addr = ipNet;
    sendto(lan->sock, buf, len, 0, (struct sockaddr *)&dst, sizeof(dst));
}

static int recv_pkt(const LanSession *lan, void *outBuf, size_t maxLen, struct sockaddr_in *outFrom) {
    if (lan->sock < 0) return -1;
    struct sockaddr_in tmpFrom;
    socklen_t flen = sizeof(tmpFrom);
    int n = (int)recvfrom(lan->sock, outBuf, maxLen, 0, (struct sockaddr *)&tmpFrom, &flen);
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

void lan_shutdown(void) {
    if (gAcInited) {
        ACFinalize();
        gAcInited = 0;
    }
}

void lan_start_connect(LanSession *lan, uint8_t asHost, uint8_t myCiv) {
    (void)myCiv;
    lan_close(lan);
    lan->isHost = asHost;
    lan->isNifi = 0;
    lan->state = LAN_CONNECTING;
    lan->timer = 0;
    snprintf(lan->statusText, sizeof(lan->statusText), "INICIANDO WIFI WII U...");

    if (!gAcInited) {
        ACInitialize();
        gAcInited = 1;
    }
    lan->wifiReady = 1;
}

void lan_start_nifi(LanSession *lan, uint8_t asHost, uint8_t myCiv) {
    (void)asHost;
    (void)myCiv;
    lan_close(lan);
    lan->state = LAN_ERROR;
    snprintf(lan->statusText, sizeof(lan->statusText), "USA WIFI LAN PARA CROSS-PLAY");
}

void lan_guest_send_join(LanSession *lan, uint8_t myCiv) {
    if (!lan->peerFound || lan->sock < 0) return;
    uint8_t pkt[WIRE_HDR_SIZE];
    memset(pkt, 0, sizeof(pkt));
    pack_hdr(pkt, 2, 0, myCiv, 0, 0);
    send_pkt(lan, lan->peerAddr, pkt, sizeof(pkt));
    snprintf(lan->statusText, sizeof(lan->statusText), "UNIENDOSE A PARTIDA...");
}

void lan_host_send_start(LanSession *lan, uint8_t hostCiv, uint8_t guestCiv, uint8_t mapType, uint32_t seed) {
    if (!lan->peerFound || lan->sock < 0) return;
    uint8_t pkt[WIRE_HDR_SIZE];
    memset(pkt, 0, sizeof(pkt));
    uint8_t extra = (uint8_t)((guestCiv & 0x0Fu) | ((mapType & 0x0Fu) << 4));
    pack_hdr(pkt, 3, 0, hostCiv, extra, seed);
    send_pkt(lan, lan->peerAddr, pkt, sizeof(pkt));
    send_pkt(lan, lan->peerAddr, pkt, sizeof(pkt));
    lan->state = LAN_PLAYING;
    lan->matchSeed = seed;
}

void lan_send_cmd(LanSession *lan, const NetCmdPacket *cmd) {
    if (lan->sock < 0 || lan->peerAddr == 0) return;
    uint8_t wire[WIRE_CMD_SIZE];
    memset(wire, 0, sizeof(wire));
    pack_hdr(wire, cmd->hdr.type ? cmd->hdr.type : 4, cmd->hdr.seq, cmd->hdr.civ, cmd->hdr.extra, cmd->hdr.seed);
    wire[12] = cmd->cmdType;
    wire[13] = cmd->param1;
    wire[14] = cmd->forceAttack;
    wire[15] = cmd->unitCount;
    put_le32(wire + 16, (uint32_t)cmd->txFp);
    put_le32(wire + 20, (uint32_t)cmd->tyFp);
    memcpy(wire + 24, cmd->unitIdx, EMP_MAX_CMD_UNITS);
    send_pkt(lan, lan->peerAddr, wire, sizeof(wire));
}

void lan_tick_lobby(LanSession *lan, GameState *g, uint8_t myCiv) {
    if (lan->state == LAN_CONNECTING) {
        BOOL connected = FALSE;
        ACIsApplicationConnected(&connected);
        uint32_t myIp = 0;
        ACGetAssignedAddress(&myIp);
        if (!connected || myIp == 0) {
            lan->timer++;
            if (lan->timer > 180) {
                lan->state = LAN_ERROR;
                snprintf(lan->statusText, sizeof(lan->statusText), "SIN WIFI EN WII U");
            }
            return;
        }
        gMyIpHost = myIp;
        format_ipv4_net(htonl(myIp), lan->myIpStr, sizeof(lan->myIpStr));

        lan->sock = open_lan_socket();
        if (lan->sock < 0) {
            lan->state = LAN_ERROR;
            snprintf(lan->statusText, sizeof(lan->statusText), "ERROR SOCKET UDP");
            return;
        }
        lan->state = lan->isHost ? LAN_HOST_LOBBY : LAN_GUEST_SEARCH;
        snprintf(lan->statusText, sizeof(lan->statusText),
                 lan->isHost ? "ESPERANDO RIVAL (DS/3DS/VITA/WIIU)" : "BUSCANDO PARTIDA LAN...");
        return;
    }

    if (lan->sock < 0) return;

    lan->timer++;
    if (lan->isHost && lan->state == LAN_HOST_LOBBY && (lan->timer % 25) == 0) {
        uint8_t hello[WIRE_HDR_SIZE];
        memset(hello, 0, sizeof(hello));
        pack_hdr(hello, 1, 0, myCiv, 0, 0);
        send_pkt(lan, htonl(INADDR_BROADCAST), hello, sizeof(hello));
        if (gMyIpHost != 0) {
            uint32_t subBcast = htonl((gMyIpHost & 0xFFFFFF00u) | 0xFFu);
            send_pkt(lan, subBcast, hello, sizeof(hello));
        }
    }

    static uint8_t rxBuf[1500] __attribute__((aligned(4)));
    struct sockaddr_in from;
    for (int i = 0; i < 6; i++) {
        int n = recv_pkt(lan, rxBuf, sizeof(rxBuf), &from);
        if (n < WIRE_HDR_SIZE) break;
        if (gMyIpHost != 0 && ntohl(from.sin_addr.s_addr) == gMyIpHost) continue;
        if (get_le32(rxBuf) != EMP_MAGIC) continue;
        uint8_t ptype = rxBuf[4];
        uint8_t pciv  = rxBuf[6];
        uint8_t pext  = rxBuf[7];
        uint32_t pseed = get_le32(rxBuf + 8);

        if (lan->isHost && ptype == 2) {
            lan->peerFound = 1;
            lan->peerAddr = from.sin_addr.s_addr;
            lan->peerCiv = pciv % CIV_COUNT;
            format_ipv4_net(from.sin_addr.s_addr, lan->peerIpStr, sizeof(lan->peerIpStr));
            snprintf(lan->statusText, sizeof(lan->statusText), "RIVAL LISTO! PULSA +");
        } else if (!lan->isHost && ptype == 1) {
            lan->peerFound = 1;
            lan->peerAddr = from.sin_addr.s_addr;
            lan->peerCiv = pciv % CIV_COUNT;
            format_ipv4_net(from.sin_addr.s_addr, lan->peerIpStr, sizeof(lan->peerIpStr));
            snprintf(lan->statusText, sizeof(lan->statusText), "HOST HALLADO! PULSA A");
        } else if (!lan->isHost && ptype == 3) {
            lan->peerFound = 1;
            lan->peerAddr = from.sin_addr.s_addr;
            lan->state = LAN_PLAYING;
            lan->matchSeed = pseed;
            g->localFaction = FACTION_AI1;
            g->rivalCount = 1;
            g->difficulty = DIFF_NORMAL;
            g->menuCiv = (CivId)((pext & 0x0Fu) % CIV_COUNT);
            MapType mtype = (MapType)(((pext >> 4) & 0x0Fu) % MAP_COUNT);
            game_start_match_full(g, (CivId)(pciv % CIV_COUNT), g->menuCiv, mtype, pseed);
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
        int n = recv_pkt(lan, rxBuf, sizeof(rxBuf), &from);
        if (n < WIRE_HDR_SIZE) break;
        if (gMyIpHost != 0 && ntohl(from.sin_addr.s_addr) == gMyIpHost) continue;
        if (get_le32(rxBuf) != EMP_MAGIC) continue;
        uint8_t ptype = rxBuf[4];

        if (lan->isHost && ptype == 4 && n >= WIRE_CMD_SIZE) {
            NetCmdPacket cmd;
            memset(&cmd, 0, sizeof(cmd));
            cmd.hdr.magic = EMP_MAGIC;
            cmd.hdr.type = ptype;
            cmd.hdr.seq = rxBuf[5];
            cmd.hdr.civ = rxBuf[6];
            cmd.hdr.extra = rxBuf[7];
            cmd.hdr.seed = get_le32(rxBuf + 8);
            cmd.cmdType = rxBuf[12];
            cmd.param1 = rxBuf[13];
            cmd.forceAttack = rxBuf[14];
            cmd.unitCount = rxBuf[15];
            cmd.txFp = (int32_t)get_le32(rxBuf + 16);
            cmd.tyFp = (int32_t)get_le32(rxBuf + 20);
            memcpy(cmd.unitIdx, rxBuf + 24, EMP_MAX_CMD_UNITS);
            game_apply_remote_cmd(g, FACTION_AI1, &cmd);
        } else if (!lan->isHost && ptype == 5 && n >= WIRE_WS_SIZE) {
            const uint8_t *p = rxBuf + 12;
            for (int f = 0; f < 2; f++) {
                const uint8_t *fp = p + f * 14;
                g->factions[f].wood = (int)get_le16(fp + 0);
                g->factions[f].food = (int)get_le16(fp + 2);
                g->factions[f].gold = (int)get_le16(fp + 4);
                g->factions[f].stone = (int)get_le16(fp + 6);
                g->factions[f].age = (AgeId)fp[8];
                g->factions[f].civ = (CivId)fp[9];
                g->factions[f].pop = fp[10];
                g->factions[f].popCap = fp[11];
                g->factions[f].kills = (int)get_le16(fp + 12);
            }
            uint8_t bldCount = p[28];
            uint8_t gOver = p[29];
            uint8_t pWon = p[30];
            uint8_t page = p[31];
            if (page < BLD_CHUNKS) {
                int base = (int)page * BLDS_PER_CHUNK;
                int end = base + BLDS_PER_CHUNK;
                if (end > MAX_BUILDINGS) end = MAX_BUILDINGS;
                for (int i = base; i < end; i++) g->buildings[i].active = 0;
                int bc = bldCount > BLDS_PER_CHUNK ? BLDS_PER_CHUNK : bldCount;
                const uint8_t *bp = p + 32;
                for (int i = 0; i < bc; i++) {
                    const uint8_t *bs = bp + i * 10;
                    uint8_t idx = bs[0], owner = bs[1], btype = bs[2];
                    if (idx >= MAX_BUILDINGS || btype >= BLD_TYPE_COUNT) continue;
                    Building *b = &g->buildings[idx];
                    b->active = 1;
                    b->owner = owner;
                    b->type = btype;
                    b->built = bs[3];
                    b->tx = bs[4];
                    b->ty = bs[5];
                    b->hp = (int16_t)get_le16(bs + 6);
                    b->maxHp = (int16_t)BLD_STATS[btype].maxHp;
                    b->queueType = (int8_t)bs[8];
                    b->queueTimer = (int16_t)(bs[9] * 6);
                }
            }
            if (gOver) {
                g->gameOver = 1;
                g->playerWon = !pWon;
            }
        } else if (!lan->isHost && ptype == 6 && n >= WIRE_UC_SIZE) {
            uint8_t chunkIdx = rxBuf[12];
            uint8_t count = rxBuf[13];
            if (chunkIdx < UNIT_CHUNKS) {
                int base = chunkIdx * UNITS_PER_CHUNK;
                int end = base + UNITS_PER_CHUNK;
                if (end > MAX_UNITS) end = MAX_UNITS;
                for (int i = base; i < end; i++) g->units[i].active = 0;
                int cnt = count > UNITS_PER_CHUNK ? UNITS_PER_CHUNK : count;
                const uint8_t *up = rxBuf + 16;
                for (int i = 0; i < cnt; i++) {
                    const uint8_t *us = up + i * 10;
                    uint8_t idx = us[0], owner = us[1], utype = us[2], ustate = us[3];
                    if (idx >= MAX_UNITS || utype >= UNIT_TYPE_COUNT) continue;
                    Unit *u = &g->units[idx];
                    int32_t newX = ((int32_t)(int16_t)get_le16(us + 4)) << 4;
                    int32_t newY = ((int32_t)(int16_t)get_le16(us + 6)) << 4;
                    int32_t isoDx = (newX - u->xFp) - (newY - u->yFp);
                    if (isoDx < -4) u->facingLeft = 1;
                    else if (isoDx > 4) u->facingLeft = 0;
                    u->active = 1;
                    u->owner = owner;
                    u->type = utype;
                    u->state = ustate;
                    u->xFp = newX;
                    u->yFp = newY;
                    u->hp = (int16_t)get_le16(us + 8);
                    u->maxHp = (int16_t)UNIT_STATS[utype].maxHp;
                }
            }
        }
    }

    if (lan->isHost && (g->frameCount % 6) == 0) {
        int bldSweep = (int)((g->frameCount / 6) % BLD_CHUNKS);
        static uint8_t ws[WIRE_WS_SIZE];
        for (int page = 0; page < BLD_CHUNKS; page++) {
            int start = page * BLDS_PER_CHUNK;
            int end = start + BLDS_PER_CHUNK;
            if (end > MAX_BUILDINGS) end = MAX_BUILDINGS;
            int hasActive = 0;
            for (int i = start; i < end; i++) {
                if (g->buildings[i].active) { hasActive = 1; break; }
            }
            if (page != 0 && page != bldSweep && !hasActive) continue;

            memset(ws, 0, sizeof(ws));
            pack_hdr(ws, 5, ++lan->seqCounter, 0, (uint8_t)page, 0);
            uint8_t *p = ws + 12;
            for (int f = 0; f < 2; f++) {
                uint8_t *fp = p + f * 14;
                put_le16(fp + 0, (uint16_t)g->factions[f].wood);
                put_le16(fp + 2, (uint16_t)g->factions[f].food);
                put_le16(fp + 4, (uint16_t)g->factions[f].gold);
                put_le16(fp + 6, (uint16_t)g->factions[f].stone);
                fp[8] = (uint8_t)g->factions[f].age;
                fp[9] = (uint8_t)g->factions[f].civ;
                fp[10] = (uint8_t)g->factions[f].pop;
                fp[11] = (uint8_t)g->factions[f].popCap;
                put_le16(fp + 12, (uint16_t)g->factions[f].kills);
            }
            p[29] = g->gameOver;
            p[30] = g->playerWon;
            p[31] = (uint8_t)page;
            int bc = 0;
            uint8_t *bp = p + 32;
            for (int i = start; i < end && bc < BLDS_PER_CHUNK; i++) {
                if (!g->buildings[i].active) continue;
                uint8_t *bs = bp + bc * 10;
                bc++;
                bs[0] = (uint8_t)i;
                bs[1] = g->buildings[i].owner;
                bs[2] = g->buildings[i].type;
                bs[3] = g->buildings[i].built;
                bs[4] = (uint8_t)g->buildings[i].tx;
                bs[5] = (uint8_t)g->buildings[i].ty;
                put_le16(bs + 6, (uint16_t)g->buildings[i].hp);
                bs[8] = (uint8_t)(int8_t)g->buildings[i].queueType;
                bs[9] = (uint8_t)(g->buildings[i].queueTimer / 6);
            }
            p[28] = (uint8_t)bc;
            send_pkt(lan, lan->peerAddr, ws, sizeof(ws));
        }

        int unitSweep = (int)((g->frameCount / 6) % UNIT_CHUNKS);
        static uint8_t uc[WIRE_UC_SIZE];
        for (int chunk = 0; chunk < UNIT_CHUNKS; chunk++) {
            int start = chunk * UNITS_PER_CHUNK;
            int end = start + UNITS_PER_CHUNK;
            if (end > MAX_UNITS) end = MAX_UNITS;
            int cnt = 0;
            for (int i = start; i < end; i++) {
                if (g->units[i].active) cnt++;
            }
            if (cnt == 0 && chunk != unitSweep) continue;

            memset(uc, 0, sizeof(uc));
            pack_hdr(uc, 6, 0, 0, 0, 0);
            uc[12] = (uint8_t)chunk;
            int out = 0;
            uint8_t *up = uc + 16;
            for (int i = start; i < end && out < UNITS_PER_CHUNK; i++) {
                if (!g->units[i].active) continue;
                uint8_t *us = up + out * 10;
                out++;
                us[0] = (uint8_t)i;
                us[1] = g->units[i].owner;
                us[2] = g->units[i].type;
                us[3] = g->units[i].state;
                put_le16(us + 4, (uint16_t)(int16_t)(g->units[i].xFp >> 4));
                put_le16(us + 6, (uint16_t)(int16_t)(g->units[i].yFp >> 4));
                put_le16(us + 8, (uint16_t)g->units[i].hp);
            }
            uc[13] = (uint8_t)out;
            send_pkt(lan, lan->peerAddr, uc, sizeof(uc));
        }
    }
}
