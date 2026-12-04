#pragma once

#include <stdint.h>
#include <stdbool.h>

#define SERVER_PORT 7777
#define PPM 32.0f

#define WORLD_GRID_W 64
#define WORLD_GRID_H 64
#define VIEW_RADIUS_X 23.0f      // Чуть больше половины экрана (1280 / 32 / 2 = 20м)
#define VIEW_RADIUS_Y 14.5f      // Чуть больше половины экрана (720 / 32 / 2 = 11.25м)

#define MAX_VISIBLE_WORLD_BLOCKS 512
#define MAX_BLOCKS 32
#define MAX_PLAYERS 2
#define MAX_PROJECTILES 64
#define GRID_RADIUS 6

#define THRUSTER_FORCE 130.0f
#define HP_HULL 40.0f
#define HP_THRUSTER 15.0f
#define HP_CANNON 40.0f
#define CANNON_DAMAGE 10.0f
#define CANNON_COOLDOWN 1.0f

typedef enum {
    BLOCK_NONE = 0,
    BLOCK_HULL,
    BLOCK_THRUSTER,
    BLOCK_CANNON
} BlockType;

typedef enum {
    WORLD_TILE_EMPTY = 0,
    WORLD_TILE_HULL,         // Разрушимый блок корпуса (40 HP)
    WORLD_TILE_INDESTRUCTIBLE // Неразрушимый периметр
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
} NetBlockState;

typedef struct {
    uint8_t connected;
    uint8_t visible;         // 1 если в поле зрения, 0 если скрыт сервером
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
    uint8_t type;            // WorldTileType
    float hp;
} NetWorldTile;

typedef struct {
    uint8_t pkt_type;
    uint8_t your_player_id;
    float cam_x, cam_y;      // Координаты камеры (центр вашего корабля)
    NetShipState ships[MAX_PLAYERS];
    NetProjectileState projectiles[MAX_PROJECTILES];
    uint16_t visible_tile_count;
    NetWorldTile visible_tiles[MAX_VISIBLE_WORLD_BLOCKS];
} ServerStatePacket;

#pragma pack(pop)

