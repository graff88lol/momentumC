#pragma once

#include "raylib.h"
#include "box2d/box2d.h"
#include <stdbool.h>

#define PPM 32.0f
#define MAX_BLOCKS 64
#define MAX_SHIPS 4
#define MAX_PROJECTILES 128
#define GRID_RADIUS 6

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

typedef struct {
    int gx, gy;
    BlockType type;
    float angle;      // Направление тяги (для двигателя) или ствола (для пушки)
    float max_force;
} BlueprintBlock;

typedef struct {
    BlueprintBlock bp;
    b2Vec2 dir;       // Единичный вектор направления в локальных координатах
    float throttle;
    float cooldown;   // Текущий таймер перезарядки пушки
    float hp;
    float max_hp;
    b2ShapeId shape_id;
    bool active;
} ShipBlock;

typedef struct {
    b2BodyId body_id;
    ShipBlock blocks[MAX_BLOCKS];
    int block_count;
} Ship;

typedef struct {
    b2Vec2 pos;
    b2Vec2 vel;
    float damage;
    b2BodyId owner_body;
    bool active;
} Projectile;

typedef struct {
    b2Vec2 move;
    float torque;
    bool fire;
} ShipCommand;

void ship_build_from_blueprint(b2WorldId world_id, Ship* ship, const BlueprintBlock* bp, int count, b2Vec2 spawn_pos);
void ship_generate_random_blueprint(BlueprintBlock* out_bp, int* out_count, int total_blocks, int thrusters, int cannons);
void ship_update_and_execute(b2WorldId world_id, Ship* ship, ShipCommand cmd, Projectile* projs, int max_projs, float dt);
void ship_apply_thrust(Ship* ship);
void ship_damage_block(Ship* ship, ShipBlock* block, float damage);

void projectiles_update(b2WorldId world_id, Projectile* projs, int max_projs, Ship* ships, int ship_count, float dt);

