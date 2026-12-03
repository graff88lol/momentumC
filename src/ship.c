#include "ship.h"
#include <math.h>

void ship_build_from_blueprint(b2WorldId world_id, Ship* ship, const BlueprintBlock* bp, int count, b2Vec2 spawn_pos) {
    if (b2Body_IsValid(ship->body_id)) {
        b2DestroyBody(ship->body_id);
    }
    *ship = (Ship){0};

    b2BodyDef ship_def = b2DefaultBodyDef();
    ship_def.type = b2_dynamicBody;
    ship_def.position = spawn_pos;
    ship_def.angularDamping = 0.5f;
    ship_def.linearDamping = 0.15f;
    ship->body_id = b2CreateBody(world_id, &ship_def);

    for (int i = 0; i < count && i < MAX_BLOCKS; i++) {
        if (bp[i].type == BLOCK_NONE) continue;

        ShipBlock* b = &ship->blocks[ship->block_count++];
        b->bp = bp[i];
        b->throttle = 0.0f;
        b->cooldown = 0.0f;
        b->active = true;

        if (bp[i].type == BLOCK_THRUSTER) {
            b->dir = (b2Vec2){cosf(bp[i].angle), sinf(bp[i].angle)};
            b->max_hp = HP_THRUSTER;
        } else if (bp[i].type == BLOCK_CANNON) {
            b->dir = (b2Vec2){cosf(bp[i].angle), sinf(bp[i].angle)};
            b->max_hp = HP_CANNON;
        } else {
            b->dir = (b2Vec2){0.0f, 0.0f};
            b->max_hp = HP_HULL;
        }
        b->hp = b->max_hp;

        b2Vec2 local_pos = {(float)bp[i].gx, (float)bp[i].gy};
        b2Polygon box = b2MakeOffsetBox(0.5f, 0.5f, local_pos, b2MakeRot(0.0f));
        b2ShapeDef shape_def = b2DefaultShapeDef();
        shape_def.density = 1.0f;
        shape_def.userData = b;
        b->shape_id = b2CreatePolygonShape(ship->body_id, &shape_def, &box);
    }

    b2Body_UpdateMassFromShapes(ship->body_id);
}

void ship_generate_random_blueprint(BlueprintBlock* out_bp, int* out_count, int total_blocks, int thrusters, int cannons) {
    int coords[MAX_BLOCKS][2];
    coords[0][0] = 0;
    coords[0][1] = 0;
    int placed = 1;

    const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    while (placed < total_blocks && placed < MAX_BLOCKS) {
        int base_idx = GetRandomValue(0, placed - 1);
        int d = GetRandomValue(0, 3);
        int nx = coords[base_idx][0] + dirs[d][0];
        int ny = coords[base_idx][1] + dirs[d][1];

        if (nx < -GRID_RADIUS || nx > GRID_RADIUS || ny < -GRID_RADIUS || ny > GRID_RADIUS) continue;

        bool exists = false;
        for (int i = 0; i < placed; i++) {
            if (coords[i][0] == nx && coords[i][1] == ny) { exists = true; break; }
        }
        if (!exists) {
            coords[placed][0] = nx;
            coords[placed][1] = ny;
            placed++;
        }
    }

    BlockType types[MAX_BLOCKS];
    for (int i = 0; i < placed; i++) types[i] = BLOCK_HULL;

    int assigned_t = 0;
    while (assigned_t < thrusters && assigned_t < placed - 1) {
        int idx = GetRandomValue(1, placed - 1);
        if (types[idx] == BLOCK_HULL) {
            types[idx] = BLOCK_THRUSTER;
            assigned_t++;
        }
    }

    int assigned_c = 0;
    while (assigned_c < cannons && (assigned_t + assigned_c) < placed - 1) {
        int idx = GetRandomValue(1, placed - 1);
        if (types[idx] == BLOCK_HULL) {
            types[idx] = BLOCK_CANNON;
            assigned_c++;
        }
    }

    *out_count = placed;
    for (int i = 0; i < placed; i++) {
        out_bp[i].gx = coords[i][0];
        out_bp[i].gy = coords[i][1];
        out_bp[i].type = types[i];
        if (types[i] == BLOCK_THRUSTER) {
            out_bp[i].angle = (float)(GetRandomValue(0, 23) * 15) * DEG2RAD;
            out_bp[i].max_force = 45.0f;
        } else if (types[i] == BLOCK_CANNON) {
            out_bp[i].angle = (float)(GetRandomValue(0, 7) * 45) * DEG2RAD;
            out_bp[i].max_force = 0.0f;
        } else {
            out_bp[i].angle = 0.0f;
            out_bp[i].max_force = 0.0f;
        }
    }
}

static void spawn_projectile(Projectile* projs, int max_projs, b2Vec2 pos, b2Vec2 vel, float damage, b2BodyId owner) {
    for (int i = 0; i < max_projs; i++) {
        if (!projs[i].active) {
            projs[i].pos = pos;
            projs[i].vel = vel;
            projs[i].damage = damage;
            projs[i].owner_body = owner;
            projs[i].active = true;
            return;
        }
    }
}

void ship_update_and_execute(b2WorldId world_id, Ship* ship, ShipCommand cmd, Projectile* projs, int max_projs, float dt) {
    (void)world_id;
    const float EPS = 0.05f;
    b2Vec2 com = b2Body_GetLocalCenter(ship->body_id);
    b2Vec2 ship_vel = b2Body_GetLinearVelocity(ship->body_id);

    for (int i = 0; i < ship->block_count; i++) {
        ShipBlock* b = &ship->blocks[i];
        if (!b->active) continue;

        if (b->cooldown > 0.0f) {
            b->cooldown -= dt;
            if (b->cooldown < 0.0f) b->cooldown = 0.0f;
        }

        if (b->bp.type == BLOCK_THRUSTER) {
            b->throttle = 0.0f;
            b2Vec2 world_thrust_dir = b2Body_GetWorldVector(ship->body_id, b->dir);
            float linear_alignment = world_thrust_dir.x * cmd.move.x + world_thrust_dir.y * cmd.move.y;

            float rx = (float)b->bp.gx - com.x;
            float ry = (float)b->bp.gy - com.y;
            float engine_torque = rx * b->dir.y - ry * b->dir.x;
            float angular_alignment = engine_torque * cmd.torque;

            if (linear_alignment + angular_alignment > EPS) {
                b->throttle = 1.0f;
            }
        } else if (b->bp.type == BLOCK_CANNON) {
            if (cmd.fire && b->cooldown <= 0.0f) {
                b2Vec2 world_dir = b2Body_GetWorldVector(ship->body_id, b->dir);
                b2Vec2 world_pos = b2Body_GetWorldPoint(ship->body_id, (b2Vec2){(float)b->bp.gx, (float)b->bp.gy});

                b2Vec2 muzzle_pos = {
                    world_pos.x + world_dir.x * 0.75f,
                    world_pos.y + world_dir.y * 0.75f
                };
                float muzzle_speed = 24.0f;
                b2Vec2 proj_vel = {
                    ship_vel.x + world_dir.x * muzzle_speed,
                    ship_vel.y + world_dir.y * muzzle_speed
                };

                spawn_projectile(projs, max_projs, muzzle_pos, proj_vel, CANNON_DAMAGE, ship->body_id);
                b->cooldown = CANNON_COOLDOWN;

                b2Vec2 recoil = {-world_dir.x * 12.0f, -world_dir.y * 12.0f};
                b2Body_ApplyLinearImpulse(ship->body_id, recoil, world_pos, true);
            }
        }
    }
}

void ship_apply_thrust(Ship* ship) {
    for (int i = 0; i < ship->block_count; i++) {
        ShipBlock* b = &ship->blocks[i];
        if (!b->active || b->bp.type != BLOCK_THRUSTER || b->throttle <= 0.0f) continue;

        b2Vec2 local_force = {
            b->dir.x * b->bp.max_force * b->throttle,
            b->dir.y * b->bp.max_force * b->throttle
        };
        b2Vec2 world_force = b2Body_GetWorldVector(ship->body_id, local_force);
        b2Vec2 world_point = b2Body_GetWorldPoint(ship->body_id, (b2Vec2){(float)b->bp.gx, (float)b->bp.gy});

        b2Body_ApplyForce(ship->body_id, world_force, world_point, true);
    }
}

void ship_damage_block(Ship* ship, ShipBlock* block, float damage) {
    if (!block || !block->active) return;

    block->hp -= damage;
    if (block->hp <= 0.0f) {
        block->hp = 0.0f;
        block->active = false;
        b2DestroyShape(block->shape_id, true);
    }
}

void projectiles_update(b2WorldId world_id, Projectile* projs, int max_projs, Ship* ships, int ship_count, float dt) {
    b2Vec2 gravity = b2World_GetGravity(world_id);
    b2QueryFilter filter = b2DefaultQueryFilter();

    for (int i = 0; i < max_projs; i++) {
        Projectile* p = &projs[i];
        if (!p->active) continue;

        p->vel.x += gravity.x * dt;
        p->vel.y += gravity.y * dt;

        b2Vec2 step = {p->vel.x * dt, p->vel.y * dt};

        b2RayResult hit = b2World_CastRayClosest(world_id, p->pos, step, filter);
        if (hit.hit) {
            b2BodyId hit_body = b2Shape_GetBody(hit.shapeId);
            if (!B2_ID_EQUALS(hit_body, p->owner_body)) {
                void* user_data = b2Shape_GetUserData(hit.shapeId);
                if (user_data != NULL) {
                    ShipBlock* hit_block = (ShipBlock*)user_data;
                    for (int s = 0; s < ship_count; s++) {
                        if (B2_ID_EQUALS(ships[s].body_id, hit_body)) {
                            ship_damage_block(&ships[s], hit_block, p->damage);
                            break;
                        }
                    }
                }
                p->active = false;
                continue;
            }
        }

        p->pos.x += step.x;
        p->pos.y += step.y;

        if (p->pos.x < -10.0f || p->pos.x > 60.0f || p->pos.y > 35.0f || p->pos.y < -20.0f) {
            p->active = false;
        }
    }
}

