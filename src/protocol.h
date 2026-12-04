#pragma once

#include <stdint.h>
#include <stdbool.h>

#define SERVER_PORT 7777
#define PPM 32.0f

#define WORLD_GRID_W 64
#define WORLD_GRID_H 64
#define VIEW_RADIUS_X 23.0f
#define VIEW_RADIUS_Y 14.5f

#define MAX_VISIBLE_WORLD_BLOCKS 512
#define MAX_WORLD_RESOURCES 256
#define MAX_VISIBLE_RESOURCES 128

#define MAX_BLOCKS 32
#define MAX_PLAYERS 2
#define MAX_PROJECTILES 64
#define GRID_RADIUS 6
#define STORAGE_CAPACITY 4

#define THRUSTER_FORCE 130.0f
#define HP_HULL 40.0f
#define HP_THRUSTER 15.0f
#define HP_CANNON 40.0f
#define HP_STORAGE 40.0f
#define CANNON_DAMAGE 10.0f
#define CANNON_COOLDOWN 1.0f

typedef enum {
    BLOCK_NONE = 0,
    BLOCK_HULL,     // Щит (обычный блок): 2 стали
    BLOCK_THRUSTER, // Двигатель: 1 сталь, 1 топливо
    BLOCK_CANNON,   // Пушка: 1 сталь, 1 механизм, 1 топливо
    BLOCK_STORAGE   // Хранилище: 1 сталь, 1 механизм
} BlockType;

typedef enum {
    RES_NONE = 0,
    RES_STEEL,      // Сталь
    RES_MECH,       // Механизмы
    RES_FUEL        // Топливо
} ResourceType;

typedef enum {
    WORLD_TILE_EMPTY = 0,
    WORLD_TILE_HULL,
    WORLD_TILE_INDESTRUCTIBLE
} WorldTileType;

typedef enum {
    PKT_CLIENT_INPUT = 1,
    PKT_CLIENT_BLUEPRINT = 2,
    PKT_SERVER_STATE = 3
} PacketType;

#pragma pack(push, 1)

typedef struct {
    int8_t gx, gy;
    uint8_t type;
    float angle;
    float max_force;
    uint8_t stored_count;
    uint8_t stored_res[STORAGE_CAPACITY]; // ResourceType внутри хранилища
} NetBlueprintBlock;

typedef struct {
    uint8_t pkt_type;
    float move_x;
    float move_y;
    float torque;
    uint8_t fire;
} ClientInputPacket;

typedef struct {
    uint8_t pkt_type;
    uint8_t block_count;
    NetBlueprintBlock blocks[MAX_BLOCKS];
} ClientBlueprintPacket;

typedef struct {
    int8_t gx, gy;
    uint8_t type;
    uint8_t active;
    float angle;
    float hp;
    float max_hp;
    float throttle;
    float cooldown_ratio;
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
    uint8_t gx, gy;
    uint8_t type;
    float hp;
} NetWorldTile;

typedef struct {
    uint8_t type; // ResourceType
    float x, y;
    float angle;
} NetWorldResource;

typedef struct {
    uint8_t pkt_type;
    uint8_t your_player_id;
    float server_time; // Для синхронного вращения ресурсов в хранилище
    float cam_x, cam_y;
    NetShipState ships[MAX_PLAYERS];
    NetProjectileState projectiles[MAX_PROJECTILES];
    uint16_t visible_tile_count;
    NetWorldTile visible_tiles[MAX_VISIBLE_WORLD_BLOCKS];
    uint16_t visible_res_count;
    NetWorldResource visible_resources[MAX_VISIBLE_RESOURCES];
} ServerStatePacket;

#pragma pack(pop)

