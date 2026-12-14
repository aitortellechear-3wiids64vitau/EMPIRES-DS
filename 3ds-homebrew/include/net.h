#ifndef EMPIRES_NET_H
#define EMPIRES_NET_H

#include <stdint.h>

#define EMP_NET_PORT 47777
#define EMP_MAX_CMD_UNITS 16

typedef enum {
    LAN_NONE = 0,
    LAN_CONNECTING,
    LAN_HOST_LOBBY,
    LAN_GUEST_SEARCH,
    LAN_PLAYING,
    LAN_ERROR
} LanModeState;

typedef enum {
    CMD_ORDER = 1,
    CMD_BUILD,
    CMD_QUEUE_UNIT,
    CMD_QUEUE_AGE
} NetCmdType;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t type; // 1=HELLO, 2=JOIN, 3=START, 4=CMD, 5=SYNC_FACTIONS_BLD, 6=SYNC_UNITS_CHUNK
    uint8_t seq;
    uint8_t civ;
    uint8_t extra;
    uint32_t seed;
} NetHeader;

typedef struct __attribute__((packed)) {
    NetHeader hdr;
    uint8_t cmdType;
    uint8_t param1;
    uint8_t forceAttack;
    uint8_t unitCount;
    int32_t txFp;
    int32_t tyFp;
    uint8_t unitIdx[EMP_MAX_CMD_UNITS];
} NetCmdPacket;

typedef struct {
    LanModeState state;
    uint8_t isHost;
    uint8_t isNifi;
    uint8_t wifiReady;
    uint8_t peerFound;
    uint8_t peerCiv;
    uint32_t matchSeed;
    char myIpStr[20];
    char peerIpStr[20];
    char statusText[48];
    uint32_t peerAddr;
    int sock;
    int timer;
    uint8_t seqCounter;
} LanSession;

struct GameState;

void lan_init(LanSession *lan);
void lan_close(LanSession *lan);
void lan_start_connect(LanSession *lan, uint8_t asHost, uint8_t myCiv);
void lan_start_nifi(LanSession *lan, uint8_t asHost, uint8_t myCiv);
void lan_tick_lobby(LanSession *lan, struct GameState *g, uint8_t myCiv);
void lan_guest_send_join(LanSession *lan, uint8_t myCiv);
void lan_host_send_start(LanSession *lan, uint8_t hostCiv, uint8_t guestCiv, uint8_t mapType, uint32_t seed);
void lan_send_cmd(LanSession *lan, const NetCmdPacket *cmd);
void lan_tick_match(LanSession *lan, struct GameState *g);
void lan_shutdown(void);

#endif
