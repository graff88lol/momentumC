#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SERVER_PORT 7777
#define PPM 32.0f

#define WORLD_GRID_W 64
#define WORLD_GRID_H 64
#define VIEW_RADIUS_X 23.0f
#define VIEW_RADIUS_Y 14.5f

// #define MAX_VISIBLE_WORLD_BLOCKS 4 //64 //512
#define MAX_WORLD_RESOURCES 256
// #define MAX_VISIBLE_RESOURCES 4 //32 //128

#define HANGAR_COUNT 3
#define HANGAR_RADIUS 2.6f
#define RESOURCE_TICK_SEC 60.0f

// #define MAX_BLOCKS 32
#define MAX_PLAYERS 2
// #define MAX_PROJECTILES 64
#define GRID_RADIUS 6
#define STORAGE_CAPACITY 4

#define MAX_VISIBLE_WORLD_BLOCKS 55
#define MAX_VISIBLE_RESOURCES 12
#define MAX_BLOCKS 16
#define MAX_PROJECTILES 20

#define THRUSTER_FORCE 130.0f
#define HP_HULL 40.0f
#define HP_THRUSTER 15.0f
#define HP_CANNON 40.0f
#define HP_STORAGE 40.0f
#define CANNON_DAMAGE 10.0f
#define CANNON_COOLDOWN 1.0f

typedef enum { BLOCK_NONE = 0, BLOCK_HULL, BLOCK_THRUSTER, BLOCK_CANNON, BLOCK_STORAGE } BlockType;

typedef enum { RES_NONE = 0, RES_STEEL, RES_MECH, RES_FUEL } ResourceType;

typedef enum { WORLD_TILE_EMPTY = 0, WORLD_TILE_HULL, WORLD_TILE_INDESTRUCTIBLE } WorldTileType;

typedef enum {
    PKT_CLIENT_INPUT = 1,
    PKT_CLIENT_BLUEPRINT = 2,
    PKT_SERVER_STATE = 3,
    PKT_CLIENT_ENTER_HANGAR = 4,
    PKT_CLIENT_RESPAWN = 5
} PacketType;

#pragma pack(push, 1)

typedef struct {
    int16_t steel;
    int16_t mech;
    int16_t fuel;
} HangarStock;

typedef struct {
    float x, y;
    HangarStock my_stock; // Склад текущего игрока в этом ангаре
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
    float move_x;
    float move_y;
    float torque;
    uint8_t fire;
} ClientInputPacket;

// Отправляется при выходе из редактора в ангаре
typedef struct {
    uint8_t pkt_type;
    uint8_t hangar_id;
    HangarStock updated_stock; // Обновленный остаток на складе этого ангара
    uint8_t block_count;
    NetBlueprintBlock blocks[MAX_BLOCKS];
} ClientBlueprintPacket;

typedef struct {
    int8_t gx, gy;
    uint8_t type;
    uint8_t active;
    float angle;
    uint8_t hp;     // Было float (4 байта) -> теперь 1 байт (хватает до 255 ХП)
    uint8_t max_hp; // Было float (4 байта) -> теперь 1 байт
    uint8_t throttle_u8; // 0..255 вместо float
    uint8_t cd_u8;       // 0..255 вместо float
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
    uint8_t hp; // Было float (4 байта) -> теперь 1 байт!
} NetWorldTile;

typedef struct {
    uint8_t type;
    float x, y;
    float angle;
} NetWorldResource;

typedef struct {
    uint8_t pkt_type;
    uint8_t your_player_id;
    int8_t docked_hangar_id; // -1 если не в ангаре, иначе 0..2
    uint8_t in_hangar; // 1 если корабль сейчас внутри ангара (убран из мира)
    float server_time;
    float next_income_sec;
    float cam_x, cam_y;
    NetHangarInfo hangars[HANGAR_COUNT];
    NetShipState ships[MAX_PLAYERS];
    NetProjectileState projectiles[MAX_PROJECTILES];
    uint16_t visible_tile_count;
    NetWorldTile visible_tiles[MAX_VISIBLE_WORLD_BLOCKS];
    uint16_t visible_res_count;
    NetWorldResource visible_resources[MAX_VISIBLE_RESOURCES];
} ServerStatePacket;

#pragma pack(pop)
