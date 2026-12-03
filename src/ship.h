#ifndef SHIP_H
#define SHIP_H

#include "raylib.h"
#include "box2d/box2d.h"
#include <stdbool.h>

#define PPM 32.0f
#define MAX_BLOCKS 64
#define GRID_RADIUS 6 // Сетка редактора от -6 до +6 (13x13)

typedef enum {
    BLOCK_NONE = 0,
    BLOCK_HULL,
    BLOCK_THRUSTER
} BlockType;

// Чертеж блока (хранится независимо от физического тела Box2D)
typedef struct {
    int gx, gy;          // Координаты в сетке корабля
    BlockType type;
    float thrust_angle;  // Угол направления тяги (радианы)
    float max_force;
} BlueprintBlock;

typedef struct {
    BlueprintBlock bp;
    b2Vec2 thrust_dir;
    float throttle;
    b2ShapeId shape_id;
    bool active;
} ShipBlock;

typedef struct {
    b2BodyId body_id;
    ShipBlock blocks[MAX_BLOCKS];
    int block_count;
} Ship;

typedef struct {
    b2Vec2 move;
    float torque;
} ShipCommand;

void ship_build_from_blueprint(b2WorldId world_id, Ship* ship, const BlueprintBlock* bp, int count, b2Vec2 spawn_pos);
void ship_generate_random_blueprint(BlueprintBlock* out_bp, int* out_count, int total_blocks, int thrusters);
void ship_remove_random_thruster(Ship* ship);
void ship_execute_command(Ship* ship, ShipCommand cmd);
void ship_apply_thrust(Ship* ship);

#endif

