#pragma once

#include <stdbool.h>
#include <stdint.h>

// Сеть и экран
#define SERVER_PORT 7777
#define PPM 32.0f

// Мир и обзор
#define WORLD_GRID_W 64
#define WORLD_GRID_H 64
#define VIEW_RADIUS_X 23.0f
#define VIEW_RADIUS_Y 14.5f

// Сетевые лимиты (подобраны так, чтобы пакет был < 1200 байт)
#define MAX_PLAYERS 2
#define MAX_BLOCKS 20
#define MAX_PROJECTILES 16
#define MAX_VISIBLE_RESOURCES 12
#define MAX_TILE_DELTAS 12
#define MAX_WORLD_RESOURCES 256

// Корабль и строительство
#define GRID_RADIUS 6
#define STORAGE_CAPACITY 4
#define THRUSTER_FORCE 130.0f

// Характеристики блоков и оружия
#define HP_HULL 40.0f
#define HP_THRUSTER 15.0f
#define HP_CANNON 40.0f
#define HP_STORAGE 40.0f
#define CANNON_DAMAGE 10.0f
#define CANNON_COOLDOWN 1.0f

// Ангары и экономика
#define HANGAR_COUNT 3
#define HANGAR_RADIUS 2.6f
#define RESOURCE_TICK_SEC 60.0f


typedef enum {
    BLOCK_NONE = 0,
    BLOCK_HULL,
    BLOCK_THRUSTER,
    BLOCK_CANNON,
    BLOCK_STORAGE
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
    PKT_SERVER_STATE = 3,
    PKT_CLIENT_ENTER_HANGAR = 4,
    PKT_CLIENT_RESPAWN = 5,
    PKT_CLIENT_REQ_MAP = 6,
    PKT_SERVER_MAP_CHUNK = 7
} PacketType;

#pragma pack(push, 1)

typedef struct {
    int16_t steel;
    int16_t mech;
    int16_t fuel;
} HangarStock;

typedef struct {
    float x, y;
    HangarStock my_stock;
} NetHangarInfo;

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
    uint32_t ack_tile_seq; // Последний номер события разрушения, полученный клиентом
    uint8_t has_map;       // 1 если клиент уже загрузил карту мира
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

typedef struct {
    int8_t gx, gy;
    uint8_t type;
    uint8_t active;
    float angle;
    uint8_t hp;
    uint8_t max_hp;
    uint8_t throttle_u8;
    uint8_t cd_u8;
    uint8_t stored_count;
    uint8_t stored_res[STORAGE_CAPACITY];
} NetBlockState;

typedef struct {
    uint8_t connected;
    uint8_t visible;
    float pos_x, pos_y;
    float angle;
    float com_x, com_y;
    uint8_t block_count;
    NetBlockState blocks[MAX_BLOCKS];
} NetShipState;

typedef struct {
    uint8_t active;
    float x, y;
    float vx, vy;
} NetProjectileState;

typedef struct {
    uint32_t seq;
    uint8_t gx, gy;
    uint8_t type;
    uint8_t hp;
} NetTileDelta;

typedef struct {
    uint8_t type;
    float x, y;
    float angle;
} NetWorldResource;

// Чанк карты при входе (64x64 разбиваем на 8 чанков по 8 строк = ~520 байт каждый, влезет в любой MTU!)
typedef struct {
    uint8_t pkt_type;      // PKT_SERVER_MAP_CHUNK
    uint8_t chunk_idx;     // 0..7
    uint32_t current_seq;  // Актуальный счетчик событий на момент отправки
    uint8_t types[8][WORLD_GRID_W];
    uint8_t hps[8][WORLD_GRID_W];
} ServerMapChunkPacket;

// Основной тик-пакет (< 1100 байт!)
typedef struct {
    uint8_t pkt_type;      // PKT_SERVER_STATE
    uint8_t your_player_id;
    int8_t docked_hangar_id;
    uint8_t in_hangar;
    float server_time;
    float next_income_sec;
    float cam_x, cam_y;
    NetHangarInfo hangars[HANGAR_COUNT];
    NetShipState ships[MAX_PLAYERS];
    NetProjectileState projectiles[MAX_PROJECTILES];
    uint16_t visible_res_count;
    NetWorldResource visible_resources[MAX_VISIBLE_RESOURCES];
    uint8_t delta_count;
    NetTileDelta deltas[MAX_TILE_DELTAS];
} ServerStatePacket;

#pragma pack(pop)

