#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SERVER_PORT 7777
#define PPM 32.0f

#define WORLD_GRID_W 64
#define WORLD_GRID_H 64
#define VIEW_RADIUS_X 23.0f
#define VIEW_RADIUS_Y 14.5f

#define MAX_PLAYERS 4
#define MAX_BLOCKS 16
#define MAX_PROJECTILES 32
#define MAX_WORLD_RESOURCES 128

#define MAX_DEBRIS 48
#define DEBRIS_DECAY_PER_SEC 6.0f

#define GRID_RADIUS 6
#define STORAGE_CAPACITY 4
#define THRUSTER_FORCE 130.0f


#define HANGAR_COUNT 3
#define HANGAR_RADIUS 2.6f
#define RESOURCE_TICK_SEC 60.0f

#define SIM_TIME_SCALE 0.4f // Скорость течения времени в физике (0.4 = замедление в 2.5 раза)


#define HP_HULL 40.0f
#define HP_THRUSTER 15.0f
#define HP_CANNON 40.0f
#define HP_STORAGE 40.0f
#define HP_FUEL_TANK 25.0f

#define FUEL_TANK_CAPACITY 100.0f
#define FUEL_BURN_PER_THRUSTER 4.5f
#define FUEL_EXPLOSION_RADIUS 3.5f
#define FUEL_EXPLOSION_MAX_DMG 45.0f
#define FUEL_EXPLOSION_IMPULSE 35.0f

#define CANNON_DAMAGE 10.0f
#define CANNON_COOLDOWN 1.0f

typedef enum {
    BLOCK_NONE = 0,
    BLOCK_HULL,
    BLOCK_THRUSTER,
    BLOCK_CANNON,
    BLOCK_STORAGE,
    BLOCK_FUEL_TANK
} BlockType;


typedef enum {
    WORLD_TILE_EMPTY = 0,
    WORLD_TILE_HULL,
    WORLD_TILE_INDESTRUCTIBLE
} WorldTileType;

typedef enum {
    RES_NONE = 0,
    RES_STEEL,
    RES_MECH,
    RES_FUEL
} ResourceType;

typedef enum {
    PKT_CLIENT_INPUT = 1,
    PKT_CLIENT_BLUEPRINT = 2,
    PKT_CLIENT_ENTER_HANGAR = 3,
    PKT_CLIENT_RESPAWN = 4,
    PKT_SERVER_STATE = 5
} PacketType;

#pragma pack(push, 1)

typedef struct {
    int16_t steel;
    int16_t mech;
    int16_t fuel;
} HangarStock;

typedef struct {
    int8_t gx, gy;
    uint8_t type;
    float angle;
    float max_force;
    uint8_t stored_count;
    uint8_t stored_res[STORAGE_CAPACITY];
} NetBlueprintBlock;

typedef struct {
    uint8_t pkt_type;
    uint16_t ack_revisions[MAX_PLAYERS]; // Ревизии кораблей, которые клиент уже получил
    float move_x;
    float move_y;
    float torque;
    uint8_t fire;
} ClientInputPacket;

typedef struct {
    uint8_t pkt_type;
    uint8_t hangar_id;
    HangarStock updated_stock;
    uint8_t block_count;
    NetBlueprintBlock blocks[MAX_BLOCKS];
} ClientBlueprintPacket;

// Компактное состояние одного корабля для сверки физики (всего ~75 байт!)
typedef struct {
    uint8_t connected;
    uint8_t in_hangar;
    uint8_t current_hangar_id;
    float pos_x, pos_y;
    float vel_x, vel_y;
    float angle;
    float ang_vel;
    ClientInputPacket last_input;
    uint16_t active_mask;      // Битовая маска живых блоков (до 16 блоков = 2 байта!)
    uint8_t block_hp[MAX_BLOCKS];
    uint16_t ship_revision;    // Увеличивается при пересборке в ангаре или респавне
} NetShipSync;

// Полный чертеж корабля (передается внутри пакета только при смене ship_revision)
typedef struct {
    uint16_t revision;
    uint8_t block_count;
    NetBlueprintBlock blocks[MAX_BLOCKS];
} NetShipBlueprintSync;

// Крошечный тик-пакет (< 450 байт при обычном полете!)
typedef struct {
    uint8_t pkt_type;          // PKT_SERVER_STATE
    uint8_t your_player_id;
    uint32_t world_seed;       // Единый сид генерации карты для всех клиентов
    uint32_t sim_tick;
    float next_income_sec;
    HangarStock my_hangar_stocks[HANGAR_COUNT];
    NetShipSync ships[MAX_PLAYERS];
    uint8_t includes_blueprints; // 1 если клиент еще не подтвердил актуальные ревизии кораблей
    NetShipBlueprintSync blueprints[MAX_PLAYERS];
} ServerStatePacket;

#pragma pack(pop)

