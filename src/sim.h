#pragma once

#include "protocol.h"
#include "box2d/box2d.h"

typedef enum {
    OBJ_SHIP_BLOCK = 1,
    OBJ_WORLD_TILE = 2,
    OBJ_DEBRIS_BLOCK = 3
} PhysicsObjKind;

typedef struct {
    PhysicsObjKind kind;
    void* ptr;
} BodyUserTag;

typedef struct {
    NetBlueprintBlock bp;
    b2Vec2 dir;
    float throttle;
    float cooldown;
    float hp;
    float max_hp;
    float fuel;
    b2ShapeId shape_id;
    BodyUserTag tag;
    bool active;
} SimBlock;

typedef struct {
    uint8_t gx, gy;
    uint8_t type;
    float hp;
    b2ShapeId shape_id;
    BodyUserTag tag;
} SimWorldTile;

typedef struct {
    bool active;
    uint8_t type;
    b2BodyId body_id;
} SimResource;

typedef struct {
    b2Vec2 pos;
    HangarStock player_stocks[MAX_PLAYERS];
} SimHangar;

typedef struct {
    bool connected;
    bool in_hangar;
    int current_hangar_id;
    uint16_t ship_revision;

    b2BodyId body_id;
    b2Vec2 spawn_pos;
    SimBlock blocks[MAX_BLOCKS];
    int block_count;

    ClientInputPacket last_input;
} SimPlayer;

typedef struct {
    b2Vec2 pos;
    b2Vec2 vel;
    float damage;
    b2BodyId owner_body;
    bool active;
} SimProjectile;

typedef struct {
    bool active;
    NetBlueprintBlock bp;
    float hp;
    float max_hp;
    float fuel;
    b2BodyId body_id;
    BodyUserTag tag;
} SimDebris;

typedef struct {
    b2WorldId world_id;
    b2BodyId world_body;
    uint32_t rng_state;
    uint32_t world_seed;
    float sim_time;

    SimWorldTile world[WORLD_GRID_H][WORLD_GRID_W];
    SimHangar hangars[HANGAR_COUNT];
    b2Vec2 spawn_points[MAX_PLAYERS];
    SimPlayer players[MAX_PLAYERS];
    SimProjectile projs[MAX_PROJECTILES];
    SimResource resources[MAX_WORLD_RESOURCES];
    SimDebris debris[MAX_DEBRIS];
} SimWorld;

void sim_init(SimWorld* sim, uint32_t seed);
void sim_destroy(SimWorld* sim);
void sim_step(SimWorld* sim, float dt);

int sim_get_docked_hangar(const SimWorld* sim, int pid);
void sim_build_player_ship(SimWorld* sim, int pid, b2Vec2 pos, const NetBlueprintBlock* bp, int count);
void sim_build_default_ship(SimWorld* sim, int pid);
void sim_enter_hangar(SimWorld* sim, int pid, int hangar_id);
void sim_respawn_player(SimWorld* sim, int pid);
// В src/sim.h:
void sim_detach_disconnected_blocks(SimWorld* sim, SimPlayer* p);

