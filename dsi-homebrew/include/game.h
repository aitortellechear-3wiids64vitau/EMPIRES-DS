#ifndef EMPIRES_GAME_H
#define EMPIRES_GAME_H

#include <nds.h>
#include <stdint.h>
#include "net.h"

#define DS_W 256
#define DS_H 192
#define MAP_SIZE 64
#define FP_SHIFT 8
#define FP_ONE (1 << FP_SHIFT)

#define MAX_UNITS 176
#define MAX_BUILDINGS 80
#define MAX_PROJ 64
#define MAX_ANIMALS 36

#define ISO_TW 24
#define ISO_TH 12

typedef enum {
    TILE_GRASS = 0,
    TILE_DIRT,
    TILE_SAND,
    TILE_WATER,
    TILE_FOREST,
    TILE_BERRY,
    TILE_GOLD,
    TILE_STONE,
    TILE_SNOW,
    TILE_ROCK
} TileType;

typedef enum {
    MAP_PLAINS = 0,
    MAP_ISLANDS,
    MAP_PASS,
    MAP_SNOW,
    MAP_SEED,
    MAP_COUNT
} MapType;

typedef enum {
    BIOME_GRASS = 0,
    BIOME_DESERT,
    BIOME_SNOW,
    BIOME_COUNT
} MapBiome;

typedef enum {
    DIFF_EASY = 0,
    DIFF_NORMAL,
    DIFF_HARD,
    DIFF_PEACEFUL,
    DIFF_COUNT
} DifficultyId;

typedef enum {
    SCREEN_INTRO = 0,
    SCREEN_TITLE,
    SCREEN_MENU,
    SCREEN_GAME
} AppScreen;

typedef enum {
    MENU_TAB_MAPA = 0,
    MENU_TAB_JUEGO,
    MENU_TAB_PAIS,
    MENU_TAB_ONLINE,
    MENU_TAB_START,
    MENU_TAB_COUNT
} MenuTab;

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
    UNIT_SPEARMAN,
    UNIT_ARCHER,
    UNIT_SKIRMISHER,
    UNIT_SCOUT,
    UNIT_KNIGHT,
    UNIT_UNIQUE,
    UNIT_RAM,
    UNIT_MANGONEL,
    UNIT_FISHING,
    UNIT_GALLEY,
    UNIT_TYPE_COUNT
} UnitType;

typedef enum {
    BLD_TC = 0,
    BLD_HOUSE,
    BLD_BARRACKS,
    BLD_RANGE,
    BLD_STABLE,
    BLD_BLACKSMITH,
    BLD_SIEGE,
    BLD_DOCK,
    BLD_CASTLE,
    BLD_TOWER,
    BLD_WALL,
    BLD_MILL,
    BLD_FARM,
    BLD_LUMBER_CAMP,
    BLD_MINING_CAMP,
    BLD_TYPE_COUNT
} BuildingType;

typedef enum {
    USTATE_IDLE = 0,
    USTATE_MOVE,
    USTATE_GATHER,
    USTATE_RETURN,
    USTATE_BUILD,
    USTATE_ATTACK,
    USTATE_GARRISON
} UnitState;

typedef enum {
    STANCE_AGGRESSIVE = 0,
    STANCE_CHILL = 1
} MilStance;

typedef enum {
    ECO_MANUAL = 0,
    ECO_BALANCED,
    ECO_WOOD_GOLD,
    ECO_FOOD_WOOD,
    ECO_FOOD_GOLD,
    ECO_STONE_GOLD,
    ECO_NAVAL,
    ECO_FOOD_ONLY,
    ECO_WOOD_ONLY,
    ECO_BUILD,
    ECO_COUNT
} EcoPreset;

typedef enum {
    ANIMAL_SHEEP = 0,
    ANIMAL_COW,
    ANIMAL_DEER,
    ANIMAL_TYPE_COUNT
} AnimalType;

typedef struct {
    uint8_t active;
    uint8_t type;
    uint8_t facingLeft;
    uint8_t wanderTimer;
    int16_t foodLeft;
    int16_t animTick;
    int32_t xFp;
    int32_t yFp;
    int32_t targetXFp;
    int32_t targetYFp;
} Animal;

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
    uint8_t isNaval;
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
    uint8_t nearWater;
} BuildingStats;

typedef struct {
    uint8_t active;
    uint8_t owner;
    uint8_t type;
    uint8_t state;
    uint8_t selected;
    uint8_t carryType; // 0=wood,1=food,2=gold,3=stone
    uint8_t facingLeft;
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
    uint8_t garrisonCount;
    int16_t tx;
    int16_t ty;
    int16_t hp;
    int16_t maxHp;
    int16_t buildProg;
    int16_t queueType; // -1 none, 0..UNIT_TYPE_COUNT-1 unit, 100 age up, 101 atk upg, 102 arm upg
    int16_t queueTimer;
    int16_t atkCooldown;
    int16_t foodLeft;
} Building;

typedef struct {
    uint8_t active;
    uint8_t owner;
    uint8_t isStone;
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
    int atkUpgrade;
    int armUpgrade;
    int aiTimer;
    int aiWave;
} FactionState;

typedef struct GameState {
    uint8_t inMenu;
    AppScreen screen;
    uint8_t introDone;
    uint16_t introTimer;
    MenuTab menuTab;
    uint8_t menuRow;
    uint8_t paused;
    uint8_t gameOver;
    uint8_t playerWon;
    uint8_t spectateWorld;
    uint8_t gameOverSel;
    uint8_t gameOnBottom;
    uint8_t buildMenuOpen;
    uint8_t buildPage;
    int8_t buildPlaceType; // -1 = none
    uint8_t touchActionMode; // 0=smart, 1=attack-move
    uint8_t rivalCount; // 0, 1, 2
    uint8_t localFaction; // FACTION_PLAYER (solo/host) or FACTION_AI1 (LAN guest)
    uint8_t isDsiHardware;
    DifficultyId difficulty;
    CivId menuCiv;
    CivId aiCiv[3];
    MapType menuMap;
    MapBiome menuBiome;
    MapBiome activeBiome;
    uint32_t mapSeed;
    uint8_t onlineEnabled;
    uint8_t onlineIsWifi;
    uint8_t onlineHostMode;
    uint8_t selectHeldUsed;
    uint8_t pauseSel;
    uint8_t hasSaveFile;
    uint8_t stateInited;
    uint8_t yMenuOpen;
    uint8_t yMenuSel;
    uint8_t controlsOpen;
    uint8_t autoExplore;
    uint8_t autoFarms;
    uint8_t ecoPreset;
    uint8_t milStance;
    uint8_t zoomLevel;
    uint16_t attackSfxCd;
    uint16_t animalSfxCd;
    int32_t lastAFrame;

    uint8_t tiles[MAP_SIZE][MAP_SIZE];
    uint16_t resLeft[MAP_SIZE][MAP_SIZE];
    uint8_t fog[MAP_SIZE][MAP_SIZE]; // 0=unexplored, 1=explored, 2=visible

    FactionState factions[3];
    Unit units[MAX_UNITS];
    Building buildings[MAX_BUILDINGS];
    Projectile proj[MAX_PROJ];
    Animal animals[MAX_ANIMALS];

    int camX;
    int camY;
    int cursorX;
    int cursorY;
    int32_t frameCount;

    int32_t pingXFp;
    int32_t pingYFp;
    int16_t pingTimer;

    uint8_t dragging;
    int dragStartX;
    int dragStartY;
    int dragCurX;
    int dragCurY;

    int selectedBuilding; // -1 none
    char statusMsg[40];
    int statusTimer;
    char hoverMsg[28];

    LanSession lan;
} GameState;

extern const CivDef CIV_DEFS[CIV_COUNT];
extern const UnitStats UNIT_STATS[UNIT_TYPE_COUNT];
extern const BuildingStats BLD_STATS[BLD_TYPE_COUNT];

void game_init_menu(GameState *g);
void game_reroll_seed(GameState *g);
void game_start_match(GameState *g);
void game_start_match_seeded(GameState *g, CivId p1Civ, CivId p2Civ, uint32_t seed);
void game_start_match_full(GameState *g, CivId p1Civ, CivId p2Civ, MapType mapType, uint32_t seed);
void game_update(GameState *g, u16 down, u16 held, u16 up, touchPosition touch);
void game_tile_to_screen(const GameState *g, int32_t txFp, int32_t tyFp, int *sx, int *sy);
void game_screen_to_tile(const GameState *g, int sx, int sy, int32_t *txFp, int32_t *tyFp);
void game_center_on_tc(GameState *g);
void game_select_idle_villager(GameState *g);
void game_set_status(GameState *g, const char *msg);
void game_apply_remote_cmd(GameState *g, uint8_t faction, const NetCmdPacket *cmd);
uint8_t game_can_place_building(const GameState *g, BuildingType bt, int tx, int ty);
uint8_t game_building_min_age(BuildingType bt);
uint8_t game_unit_min_age(UnitType ut);
uint8_t game_can_advance_age(const GameState *g, uint8_t owner, int *outFood, int *outGold, int *outBldHave, int *outBldNeed);
uint8_t game_check_save_exists(void);
uint8_t game_save_sd(GameState *g);
uint8_t game_load_sd(GameState *g);

void render_game_screen(const GameState *g, u16 *fb);
void render_hud_screen(const GameState *g, u16 *fb);
void render_menu_top(const GameState *g, u16 *fb);
void render_menu_bottom(const GameState *g, u16 *fb);
void render_invalidate_minimap(void);

#endif
