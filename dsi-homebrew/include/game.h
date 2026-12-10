#ifndef EMPIRES_GAME_H
#define EMPIRES_GAME_H

#include <nds.h>
#include <stdint.h>

#define DS_W 256
#define DS_H 192
#define MAP_SIZE 56
#define FP_SHIFT 8
#define FP_ONE (1 << FP_SHIFT)

#define MAX_UNITS 96
#define MAX_BUILDINGS 48
#define MAX_PROJ 32

#define ISO_TW 24
#define ISO_TH 12

typedef enum {
    TILE_GRASS = 0,
    TILE_DIRT,
    TILE_WATER,
    TILE_FOREST,
    TILE_BERRY,
    TILE_GOLD,
    TILE_STONE
} TileType;

typedef enum {
    FACTION_PLAYER = 0,
    FACTION_AI1 = 1,
    FACTION_AI2 = 2
} FactionId;

typedef enum {
    CIV_BURGUNDIANS = 0,
    CIV_FRANKS,
    CIV_EGYPTIANS,
    CIV_MAYANS,
    CIV_TURKS,
    CIV_JAPANESE,
    CIV_TEUTONS,
    CIV_PORTUGUESE,
    CIV_ITALIANS,
    CIV_RUS,
    CIV_COUNT
} CivId;

typedef enum {
    AGE_DARK = 0,
    AGE_FEUDAL = 1,
    AGE_CASTLE = 2,
    AGE_IMPERIAL = 3
} AgeId;

typedef enum {
    UNIT_VILLAGER = 0,
    UNIT_MILITIA,
    UNIT_ARCHER,
    UNIT_KNIGHT,
    UNIT_UNIQUE,
    UNIT_TYPE_COUNT
} UnitType;

typedef enum {
    BLD_TC = 0,
    BLD_HOUSE,
    BLD_BARRACKS,
    BLD_RANGE,
    BLD_STABLE,
    BLD_CASTLE,
    BLD_TOWER,
    BLD_TYPE_COUNT
} BuildingType;

typedef enum {
    USTATE_IDLE = 0,
    USTATE_MOVE,
    USTATE_GATHER,
    USTATE_RETURN,
    USTATE_BUILD,
    USTATE_ATTACK
} UnitState;

typedef struct {
    const char *name;
    const char *uniqueName;
    const char *bonusShort;
    int gatherBonusPct;
    int cavHpPct;
    int archDiscountPct;
    int buildSpeedPct;
    int goldDiscountPct;
} CivDef;

typedef struct {
    const char *name;
    int maxHp;
    int atk;
    int rangeFp;
    int speedFp;
    int costFood;
    int costWood;
    int costGold;
    int trainFrames;
} UnitStats;

typedef struct {
    const char *name;
    int maxHp;
    int size;
    int costWood;
    int costStone;
    int popBonus;
    int atk;
    int rangeFp;
} BuildingStats;

typedef struct {
    uint8_t active;
    uint8_t owner;
    uint8_t type;
    uint8_t state;
    uint8_t selected;
    uint8_t carryType; // 0=wood,1=food,2=gold,3=stone
    int16_t carryAmt;
    int32_t xFp;
    int32_t yFp;
    int32_t targetXFp;
    int32_t targetYFp;
    int16_t targetTx;
    int16_t targetTy;
    int16_t targetEntity;
    int16_t hp;
    int16_t maxHp;
    int16_t cooldown;
    int16_t animTick;
} Unit;

typedef struct {
    uint8_t active;
    uint8_t owner;
    uint8_t type;
    uint8_t built;
    uint8_t selected;
    int16_t tx;
    int16_t ty;
    int16_t hp;
    int16_t maxHp;
    int16_t buildProg;
    int16_t queueType; // -1 none, 0..UNIT_TYPE_COUNT-1 unit, 100 age up
    int16_t queueTimer;
    int16_t atkCooldown;
} Building;

typedef struct {
    uint8_t active;
    uint8_t owner;
    int32_t xFp;
    int32_t yFp;
    int32_t vxFp;
    int32_t vyFp;
    int16_t life;
    int16_t dmg;
    int16_t targetUnit;
} Projectile;

typedef struct {
    CivId civ;
    AgeId age;
    int wood;
    int food;
    int gold;
    int stone;
    int pop;
    int popCap;
    int kills;
    int aiTimer;
    int aiWave;
} FactionState;

typedef struct {
    uint8_t inMenu;
    uint8_t paused;
    uint8_t gameOver;
    uint8_t playerWon;
    uint8_t gameOnBottom;
    uint8_t buildMenuOpen;
    int8_t buildPlaceType; // -1 = none
    uint8_t touchActionMode; // 0=smart, 1=attack-move
    uint8_t rivalCount; // 0, 1, 2
    CivId menuCiv;

    uint8_t tiles[MAP_SIZE][MAP_SIZE];
    uint16_t resLeft[MAP_SIZE][MAP_SIZE];
    uint8_t fog[MAP_SIZE][MAP_SIZE]; // 0=unexplored, 1=explored, 2=visible

    FactionState factions[3];
    Unit units[MAX_UNITS];
    Building buildings[MAX_BUILDINGS];
    Projectile proj[MAX_PROJ];

    int camX;
    int camY;
    int cursorX;
    int cursorY;
    int32_t frameCount;

    uint8_t dragging;
    int dragStartX;
    int dragStartY;
    int dragCurX;
    int dragCurY;

    int selectedBuilding; // -1 none
    char statusMsg[40];
    int statusTimer;
} GameState;

extern const CivDef CIV_DEFS[CIV_COUNT];
extern const UnitStats UNIT_STATS[UNIT_TYPE_COUNT];
extern const BuildingStats BLD_STATS[BLD_TYPE_COUNT];

void game_init_menu(GameState *g);
void game_start_match(GameState *g);
void game_update(GameState *g, u16 down, u16 held, touchPosition touch, uint8_t wasTouch);
void game_tile_to_screen(const GameState *g, int32_t txFp, int32_t tyFp, int *sx, int *sy);
void game_screen_to_tile(const GameState *g, int sx, int sy, int32_t *txFp, int32_t *tyFp);
void game_center_on_tc(GameState *g);
void game_select_idle_villager(GameState *g);
void game_set_status(GameState *g, const char *msg);
void game_issue_smart_command(GameState *g, int32_t txFp, int32_t tyFp, uint8_t forceAttack);
void game_queue_unit(GameState *g, int bIdx, UnitType uType);
void game_queue_age_up(GameState *g, int bIdx);

void render_game_screen(const GameState *g, u16 *fb);
void render_hud_screen(const GameState *g, u16 *fb);
void render_menu_top(const GameState *g, u16 *fb);
void render_menu_bottom(const GameState *g, u16 *fb);

#endif
