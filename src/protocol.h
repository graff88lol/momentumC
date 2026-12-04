#pragma once

#include <stdint.h>
#include <stdbool.h>

#define SERVER_PORT 7777
#define PPM 32.0f
#define ARENA_WIDTH_M 40.0f   // 1280 px
#define ARENA_HEIGHT_M 22.5f  // 720 px

#define MAX_BLOCKS 32
#define MAX_PLAYERS 2
#define MAX_PROJECTILES 64
#define GRID_RADIUS 6

#define HP_HULL 40.0f
#define HP_THRUSTER 15.0f
#define HP_CANNON 40.0f
#define CANNON_DAMAGE 10.0f
#define CANNON_COOLDOWN 1.0f

#define THRUSTER_FORCE 120.0f // Было 45.0f — теперь один двигатель тянет ~12 блоков вверх

typedef enum {
    BLOCK_NONE = 0,
    BLOCK_HULL,
    BLOCK_THRUSTER,
    BLOCK_CANNON
} BlockType;

typedef enum {
    PKT_CLIENT_INPUT = 1,
    PKT_CLIENT_BLUEPRINT = 2,
    PKT_SERVER_STATE = 3
} PacketType;

#pragma pack(push, 1)

typedef struct {
    int8_t gx, gy;
    uint8_t type;       // BlockType
    float angle;        // Радианы
    float max_force;
} NetBlueprintBlock;

// Пакет 1: Клиент -> Сервер (управление каждый кадр)
typedef struct {
    uint8_t pkt_type;   // PKT_CLIENT_INPUT
    float move_x;
    float move_y;
    float torque;
    uint8_t fire;
} ClientInputPacket;

// Пакет 2: Клиент -> Сервер (отправка нового корабля после выхода из редактора)
typedef struct {
    uint8_t pkt_type;   // PKT_CLIENT_BLUEPRINT
    uint8_t block_count;
    NetBlueprintBlock blocks[MAX_BLOCKS];
} ClientBlueprintPacket;

// Состояние одного блока в снимке мира
typedef struct {
    int8_t gx, gy;
    uint8_t type;
    uint8_t active;
    float angle;        // Локальный угол сопла/ствола
    float hp;
    float max_hp;
    float throttle;     // Для отрисовки пламени у всех игроков
    float cooldown_ratio;
} NetBlockState;

// Состояние одного корабля в снимке мира
typedef struct {
    uint8_t connected;
    float pos_x, pos_y;
    float angle;        // Угол корпуса корабля
    float com_x, com_y; // Мировой центр масс
    uint8_t block_count;
    NetBlockState blocks[MAX_BLOCKS];
} NetShipState;

typedef struct {
    uint8_t active;
    float x, y;
    float vx, vy;
} NetProjectileState;

// Пакет 3: Сервер -> Клиент (полный снимок мира, < 1400 байт -> влезает в 1 UDP пакет)
typedef struct {
    uint8_t pkt_type;       // PKT_SERVER_STATE
    uint8_t your_player_id; // 0 или 1
    NetShipState ships[MAX_PLAYERS];
    NetProjectileState projectiles[MAX_PROJECTILES];
} ServerStatePacket;

#pragma pack(pop)

