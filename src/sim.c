#include "sim.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

// Детерминированный ГПСЧ (Xorshift32), чтобы у клиента и сервера карта и дроп совпадали 1-в-1
static uint32_t sim_rand_u32(SimWorld* sim) {
    uint32_t x = sim->rng_state;
    if (x == 0) x = 0x12345678u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    sim->rng_state = x;
    return x;
}

static float sim_randf(SimWorld* sim, float min_v, float max_v) {
    float t = (float)(sim_rand_u32(sim) & 0xFFFFFFu) / (float)0x1000000u;
    return min_v + t * (max_v - min_v);
}

static int sim_randi(SimWorld* sim, int max_exclusive) {
    if (max_exclusive <= 0) return 0;
    return (int)(sim_rand_u32(sim) % (uint32_t)max_exclusive);
}

static void sim_spawn_resource(SimWorld* sim, uint8_t type, b2Vec2 pos, b2Vec2 vel) {
    if (type == RES_NONE) return;
    for (int i = 0; i < MAX_WORLD_RESOURCES; i++) {
        if (!sim->resources[i].active) {
            b2BodyDef bd = b2DefaultBodyDef();
            bd.type = b2_dynamicBody;
            bd.position = pos;
            bd.linearVelocity = vel;
            bd.angularVelocity = sim_randf(sim, -3.0f, 3.0f);
            bd.linearDamping = 0.25f;
            bd.angularDamping = 0.25f;

            b2BodyId body = b2CreateBody(sim->world_id, &bd);

            b2Vec2 pts[8];
            float r = 0.2f;
            for (int v = 0; v < 8; v++) {
                float a = (float)v * (3.14159265f * 2.0f / 8.0f);
                pts[v] = (b2Vec2){cosf(a) * r, sinf(a) * r};
            }
            b2Hull hull = b2ComputeHull(pts, 8);
            b2Polygon poly = b2MakePolygon(&hull, 0.0f);

            b2ShapeDef sd = b2DefaultShapeDef();
            sd.density = 0.5f;
            sd.material.restitution = 0.4f;
            b2CreatePolygonShape(body, &sd, &poly);

            sim->resources[i] = (SimResource){true, type, body};
            return;
        }
    }
}

static void sim_drop_block_loot(SimWorld* sim, uint8_t block_type, const uint8_t* stored, int stored_count, b2Vec2 world_pos) {
    uint8_t recipe[4] = {0};
    int recipe_len = 0;

    if (block_type == BLOCK_HULL) {
        recipe[0] = RES_STEEL; recipe[1] = RES_STEEL; recipe_len = 2;
    } else if (block_type == BLOCK_THRUSTER) {
        recipe[0] = RES_STEEL; recipe[1] = RES_FUEL; recipe_len = 2;
    } else if (block_type == BLOCK_CANNON) {
        recipe[0] = RES_STEEL; recipe[1] = RES_MECH; recipe[2] = RES_FUEL; recipe_len = 3;
    } else if (block_type == BLOCK_STORAGE) {
        recipe[0] = RES_STEEL; recipe[1] = RES_MECH; recipe_len = 2;
    }

    for (int i = 0; i < recipe_len; i++) {
        if (sim_randf(sim, 0.0f, 1.0f) < 0.30f) {
            b2Vec2 vel = {sim_randf(sim, -4.0f, 4.0f), sim_randf(sim, -5.0f, 1.0f)};
            sim_spawn_resource(sim, recipe[i], world_pos, vel);
        }
    }
    for (int i = 0; i < stored_count; i++) {
        if (sim_randf(sim, 0.0f, 1.0f) < 0.70f) {
            b2Vec2 vel = {sim_randf(sim, -5.0f, 5.0f), sim_randf(sim, -6.0f, 1.0f)};
            sim_spawn_resource(sim, stored[i], world_pos, vel);
        }
    }
}

void sim_init(SimWorld* sim, uint32_t seed) {
    memset(sim, 0, sizeof(*sim));
    sim->world_seed = seed;
    sim->rng_state = seed ? seed : 0xCAFEBABEu;

    b2WorldDef wdef = b2DefaultWorldDef();
    wdef.gravity = (b2Vec2){0.0f, 9.8f};
    sim->world_id = b2CreateWorld(&wdef);

    b2BodyDef bdef = b2DefaultBodyDef();
    sim->world_body = b2CreateBody(sim->world_id, &bdef);
    b2ShapeDef sdef = b2DefaultShapeDef();

    float cx = WORLD_GRID_W * 0.5f;
    float cy = WORLD_GRID_H * 0.5f;
    float base_r = 23.0f;
    float a1 = sim_randf(sim, 2.0f, 4.0f), p1 = sim_randf(sim, 0.0f, 6.28f);
    float a2 = sim_randf(sim, 1.5f, 3.0f), p2 = sim_randf(sim, 0.0f, 6.28f);
    float a3 = sim_randf(sim, 1.0f, 2.5f), p3 = sim_randf(sim, 0.0f, 6.28f);

    bool inside[WORLD_GRID_H][WORLD_GRID_W] = {false};

    for (int y = 1; y < WORLD_GRID_H - 1; y++) {
        for (int x = 1; x < WORLD_GRID_W - 1; x++) {
            float dx = (float)x + 0.5f - cx;
            float dy = (float)y + 0.5f - cy;
            float dist = sqrtf(dx * dx + dy * dy);
            float ang = atan2f(dy, dx);

            float max_r = base_r + a1 * sinf(2.0f * ang + p1) + a2 * cosf(3.0f * ang + p2) + a3 * sinf(5.0f * ang + p3);
            if (dist < max_r) inside[y][x] = true;
        }
    }

    const float hangar_angles[HANGAR_COUNT] = {2.70f, 0.44f, -1.5708f};
    for (int h = 0; h < HANGAR_COUNT; h++) {
        float ang = hangar_angles[h];
        float max_r = base_r + a1 * sinf(2.0f * ang + p1) + a2 * cosf(3.0f * ang + p2) + a3 * sinf(5.0f * ang + p3);
        float hr = max_r - 3.8f;
        sim->hangars[h].pos = (b2Vec2){cx + cosf(ang) * hr, cy + sinf(ang) * hr};

        int hx = (int)sim->hangars[h].pos.x;
        int hy = (int)sim->hangars[h].pos.y;
        for (int dy = -2; dy <= 2; dy++) {
            for (int dx = -2; dx <= 2; dx++) {
                if (hx + dx > 1 && hx + dx < WORLD_GRID_W - 2 && hy + dy > 1 && hy + dy < WORLD_GRID_H - 2) {
                    inside[hy + dy][hx + dx] = true;
                }
            }
        }
    }

    const int dirs8[8][2] = {{1,0},{-1,0},{0,1},{0,-1},{1,1},{-1,1},{1,-1},{-1,-1}};
    for (int y = 0; y < WORLD_GRID_H; y++) {
        for (int x = 0; x < WORLD_GRID_W; x++) {
            if (inside[y][x]) continue;
            bool touches_inside = false;
            for (int d = 0; d < 8; d++) {
                int nx = x + dirs8[d][0];
                int ny = y + dirs8[d][1];
                if (nx >= 0 && nx < WORLD_GRID_W && ny >= 0 && ny < WORLD_GRID_H && inside[ny][nx]) {
                    touches_inside = true;
                    break;
                }
            }
            if (touches_inside) {
                SimWorldTile* t = &sim->world[y][x];
                t->gx = (uint8_t)x;
                t->gy = (uint8_t)y;
                t->type = WORLD_TILE_INDESTRUCTIBLE;
                t->hp = -1.0f;
                t->tag = (BodyUserTag){OBJ_WORLD_TILE, t};

                b2Polygon box = b2MakeOffsetBox(0.5f, 0.5f, (b2Vec2){x + 0.5f, y + 0.5f}, b2MakeRot(0.0f));
                sdef.userData = &t->tag;
                t->shape_id = b2CreatePolygonShape(sim->world_body, &sdef, &box);
            }
        }
    }

    sim->spawn_points[0] = sim->hangars[0].pos;
    sim->spawn_points[1] = sim->hangars[1].pos;

    const int dirs4[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
    for (int c = 0; c < 18; c++) {
        int sx = (int)cx + sim_randi(sim, 32) - 16;
        int sy = (int)cy + sim_randi(sim, 32) - 16;
        int cluster_size = 3 + sim_randi(sim, 6);

        for (int step = 0; step < cluster_size; step++) {
            if (sx > 2 && sx < WORLD_GRID_W - 3 && sy > 2 && sy < WORLD_GRID_H - 3 && inside[sy][sx]) {
                bool near_hangar = false;
                for (int h = 0; h < HANGAR_COUNT; h++) {
                    if (hypotf((sx + 0.5f) - sim->hangars[h].pos.x, (sy + 0.5f) - sim->hangars[h].pos.y) < 5.0f) {
                        near_hangar = true;
                        break;
                    }
                }
                if (!near_hangar && sim->world[sy][sx].type == WORLD_TILE_EMPTY) {
                    SimWorldTile* t = &sim->world[sy][sx];
                    t->gx = (uint8_t)sx;
                    t->gy = (uint8_t)sy;
                    t->type = WORLD_TILE_HULL;
                    t->hp = HP_HULL;
                    t->tag = (BodyUserTag){OBJ_WORLD_TILE, t};

                    b2Polygon box = b2MakeOffsetBox(0.5f, 0.5f, (b2Vec2){sx + 0.5f, sy + 0.5f}, b2MakeRot(0.0f));
                    sdef.userData = &t->tag;
                    t->shape_id = b2CreatePolygonShape(sim->world_body, &sdef, &box);
                }
            }
            int d = sim_randi(sim, 4);
            sx += dirs4[d][0];
            sy += dirs4[d][1];
        }
    }

    for (int r = 0; r < 30; r++) {
        int rx = (int)cx + sim_randi(sim, 34) - 17;
        int ry = (int)cy + sim_randi(sim, 34) - 17;
        if (rx > 2 && rx < WORLD_GRID_W - 3 && ry > 2 && ry < WORLD_GRID_H - 3 &&
            inside[ry][rx] && sim->world[ry][rx].type == WORLD_TILE_EMPTY) {
            uint8_t rtype = (uint8_t)(1 + sim_randi(sim, 3));
            sim_spawn_resource(sim, rtype, (b2Vec2){rx + 0.5f, ry + 0.5f}, (b2Vec2){0.0f, 0.0f});
        }
    }
}

void sim_destroy(SimWorld* sim) {
    if (b2World_IsValid(sim->world_id)) {
        b2DestroyWorld(sim->world_id);
        sim->world_id = b2_nullWorldId;
    }
}
int sim_get_docked_hangar(const SimWorld* sim, int pid) {
    const SimPlayer* p = &sim->players[pid];
    if (!p->connected || p->in_hangar || !b2Body_IsValid(p->body_id)) return -1;
    b2Vec2 com = b2Body_GetWorldCenter(p->body_id);
    for (int h = 0; h < HANGAR_COUNT; h++) {
        if (hypotf(com.x - sim->hangars[h].pos.x, com.y - sim->hangars[h].pos.y) <= HANGAR_RADIUS) {
            return h;
        }
    }
    return -1;
}

void sim_build_player_ship(SimWorld* sim, int pid, b2Vec2 pos, const NetBlueprintBlock* bp, int count) {
    SimPlayer* p = &sim->players[pid];
    if (b2Body_IsValid(p->body_id)) {
        b2DestroyBody(p->body_id);
    }
    memset(p->blocks, 0, sizeof(p->blocks));
    p->block_count = 0;
    p->ship_revision++;

    b2BodyDef ship_def = b2DefaultBodyDef();
    ship_def.type = b2_dynamicBody;
    ship_def.position = pos;
    ship_def.angularDamping = 0.5f;
    ship_def.linearDamping = 0.15f;
    p->body_id = b2CreateBody(sim->world_id, &ship_def);

    for (int i = 0; i < count && i < MAX_BLOCKS; i++) {
        if (bp[i].type == BLOCK_NONE) continue;

        SimBlock* b = &p->blocks[p->block_count++];
        b->bp = bp[i];
        if (b->bp.stored_count > STORAGE_CAPACITY) b->bp.stored_count = STORAGE_CAPACITY;
        b->active = true;
        b->dir = (b2Vec2){cosf(bp[i].angle), sinf(bp[i].angle)};
        b->tag = (BodyUserTag){OBJ_SHIP_BLOCK, b};

        if (bp[i].type == BLOCK_THRUSTER) {
            b->max_hp = HP_THRUSTER;
            b->bp.max_force = THRUSTER_FORCE;
        } else if (bp[i].type == BLOCK_CANNON) {
            b->max_hp = HP_CANNON;
        } else if (bp[i].type == BLOCK_STORAGE) {
            b->max_hp = HP_STORAGE;
        } else if (bp[i].type == BLOCK_FUEL_TANK) { // <--- ДОБАВИТЬ
            b->max_hp = HP_FUEL_TANK;
            b->fuel = FUEL_TANK_CAPACITY; // Полная заправка при выходе из ангара
        } else {
            b->max_hp = HP_HULL;
        }
        b->hp = b->max_hp;

        b2Polygon box = b2MakeOffsetBox(0.5f, 0.5f, (b2Vec2){(float)bp[i].gx, (float)bp[i].gy}, b2MakeRot(0.0f));
        b2ShapeDef shape_def = b2DefaultShapeDef();
        shape_def.density = 1.0f;
        shape_def.userData = &b->tag;
        b->shape_id = b2CreatePolygonShape(p->body_id, &shape_def, &box);
    }

    b2Body_UpdateMassFromShapes(p->body_id);
}

void sim_build_default_ship(SimWorld* sim, int pid) {
    SimPlayer* p = &sim->players[pid];
    float facing_dir = (pid == 0) ? 1.0f : -1.0f;
    float cannon_angle = (facing_dir > 0.0f) ? 0.0f : 3.14159265f;
    NetBlueprintBlock bp[10] = {
        { 0,  0, BLOCK_HULL,      0.0f, 0.0f, 0, {0}},
        {-1,  0, BLOCK_HULL,      0.0f, 0.0f, 0, {0}},
        { 1,  0, BLOCK_HULL,      0.0f, 0.0f, 0, {0}},
        { 0, -1, BLOCK_STORAGE,   0.0f, 0.0f, 0, {0}},
        { 0, -2, BLOCK_CANNON,    cannon_angle, 0.0f, 0, {0}},
        { 0,  1, BLOCK_FUEL_TANK, 0.0f, 0.0f, 0, {0}}, // <--- ДОБАВИТЬ: стартовый топливный бак
        {-1,  1, BLOCK_THRUSTER,  -3.14159265f * 0.5f, THRUSTER_FORCE, 0, {0}},
        { 1,  1, BLOCK_THRUSTER,  -3.14159265f * 0.5f, THRUSTER_FORCE, 0, {0}},
        {-2,  0, BLOCK_THRUSTER,  0.0f, THRUSTER_FORCE, 0, {0}},
        { 2,  0, BLOCK_THRUSTER,  3.14159265f, THRUSTER_FORCE, 0, {0}}
    };
    sim_build_player_ship(sim, pid, p->spawn_pos, bp, 10);
}

void sim_enter_hangar(SimWorld* sim, int pid, int hangar_id) {
    SimPlayer* p = &sim->players[pid];
    if (p->in_hangar || hangar_id < 0 || hangar_id >= HANGAR_COUNT) return;
    if (b2Body_IsValid(p->body_id)) {
        b2DestroyBody(p->body_id);
        p->body_id = b2_nullBodyId;
    }
    p->in_hangar = true;
    p->current_hangar_id = hangar_id;
    p->last_input = (ClientInputPacket){0};
}

void sim_respawn_player(SimWorld* sim, int pid) {
    SimPlayer* p = &sim->players[pid];
    b2Vec2 crash_pos = p->spawn_pos;

    if (!p->in_hangar && b2Body_IsValid(p->body_id)) {
        crash_pos = b2Body_GetWorldCenter(p->body_id);
        for (int i = 0; i < p->block_count; i++) {
            SimBlock* b = &p->blocks[i];
            if (!b->active) continue;
            b2Vec2 bpos = b2Body_GetWorldPoint(p->body_id, (b2Vec2){(float)b->bp.gx, (float)b->bp.gy});
            sim_drop_block_loot(sim, b->bp.type, b->bp.stored_res, b->bp.stored_count, bpos);
            b->active = false;
        }
        b2DestroyBody(p->body_id);
        p->body_id = b2_nullBodyId;
    }

    int best_h = 0;
    float best_dist = 1e9f;
    for (int h = 0; h < HANGAR_COUNT; h++) {
        float d = hypotf(sim->hangars[h].pos.x - crash_pos.x, sim->hangars[h].pos.y - crash_pos.y);
        if (d < best_dist) {
            best_dist = d;
            best_h = h;
        }
    }

    p->spawn_pos = sim->hangars[best_h].pos;
    p->in_hangar = false;
    p->current_hangar_id = best_h;
    sim_build_default_ship(sim, pid);
    sim_enter_hangar(sim, pid, best_h); // <--- ДОБАВИТЬ: после респавна игрок появляется в ангаре
}

static void sim_spawn_projectile(SimWorld* sim, b2Vec2 pos, b2Vec2 vel, float damage, b2BodyId owner) {
    for (int i = 0; i < MAX_PROJECTILES; i++) {
        if (!sim->projs[i].active) {
            sim->projs[i] = (SimProjectile){pos, vel, damage, owner, true};
            return;
        }
    }
}

static void sim_step_ship(SimWorld* sim, int pid, float dt) {
    SimPlayer* p = &sim->players[pid];
    if (!p->connected || p->in_hangar || !b2Body_IsValid(p->body_id)) return;

    const float EPS = 0.05f;
    b2Vec2 com = b2Body_GetLocalCenter(p->body_id);
    b2Vec2 ship_vel = b2Body_GetLinearVelocity(p->body_id);
    ClientInputPacket in = p->last_input;

    // ---> ДОБАВИТЬ: Считаем общее топливо во всех живых баках <---
    float total_fuel = 0.0f;
    int active_tanks = 0;
    for (int i = 0; i < p->block_count; i++) {
        if (p->blocks[i].active && p->blocks[i].bp.type == BLOCK_FUEL_TANK && p->blocks[i].fuel > 0.0f) {
            total_fuel += p->blocks[i].fuel;
            active_tanks++;
        }
    }
    int firing_thrusters = 0;

    for (int i = 0; i < p->block_count; i++) {
        SimBlock* b = &p->blocks[i];
        if (!b->active) continue;

        if (b->cooldown > 0.0f) {
            b->cooldown -= dt;
            if (b->cooldown < 0.0f) b->cooldown = 0.0f;
        }

        if (b->bp.type == BLOCK_THRUSTER) {
            b->throttle = 0.0f;
            b2Vec2 world_dir = b2Body_GetWorldVector(p->body_id, b->dir);
            float lin = world_dir.x * in.move_x + world_dir.y * in.move_y;

            float rx = (float)b->bp.gx - com.x;
            float ry = (float)b->bp.gy - com.y;
            float ang = (rx * b->dir.y - ry * b->dir.x) * in.torque;

            if (lin + ang > EPS && total_fuel > 0.001f) { // <--- ИЗМЕНИТЬ: работает только при наличии топлива
                b->throttle = 1.0f;
                firing_thrusters++;
                b2Vec2 world_force = b2Body_GetWorldVector(p->body_id, (b2Vec2){b->dir.x * b->bp.max_force, b->dir.y * b->bp.max_force});
                b2Vec2 world_pt = b2Body_GetWorldPoint(p->body_id, (b2Vec2){(float)b->bp.gx, (float)b->bp.gy});
                b2Body_ApplyForce(p->body_id, world_force, world_pt, true);
            }
        } else if (b->bp.type == BLOCK_CANNON && in.fire && b->cooldown <= 0.0f) {
            b2Vec2 world_dir = b2Body_GetWorldVector(p->body_id, b->dir);
            b2Vec2 world_pos = b2Body_GetWorldPoint(p->body_id, (b2Vec2){(float)b->bp.gx, (float)b->bp.gy});

            b2Vec2 muzzle = {world_pos.x + world_dir.x * 0.75f, world_pos.y + world_dir.y * 0.75f};
            b2Vec2 pvel = {ship_vel.x + world_dir.x * 26.0f, ship_vel.y + world_dir.y * 26.0f};

            sim_spawn_projectile(sim, muzzle, pvel, CANNON_DAMAGE, p->body_id);
            b->cooldown = CANNON_COOLDOWN;

            b2Vec2 recoil = {-world_dir.x * 12.0f, -world_dir.y * 12.0f};
            b2Body_ApplyLinearImpulse(p->body_id, recoil, world_pos, true);
        }
    }

    // ---> ДОБАВИТЬ: Равномерно тратим топливо во всех непустых баках <---
    if (firing_thrusters > 0 && active_tanks > 0) {
        float burn = ((float)firing_thrusters * FUEL_BURN_PER_THRUSTER * dt) / (float)active_tanks;
        for (int i = 0; i < p->block_count; i++) {
            if (p->blocks[i].active && p->blocks[i].bp.type == BLOCK_FUEL_TANK && p->blocks[i].fuel > 0.0f) {
                p->blocks[i].fuel -= burn;
                if (p->blocks[i].fuel < 0.0f) p->blocks[i].fuel = 0.0f;
            }
        }
    }

    // Сбор ресурсов при касании любой частью корабля
    bool has_free_slot = false;
    for (int i = 0; i < p->block_count; i++) {
        if (p->blocks[i].active && p->blocks[i].bp.type == BLOCK_STORAGE &&
            p->blocks[i].bp.stored_count < STORAGE_CAPACITY) {
            has_free_slot = true;
            break;
        }
    }
    if (!has_free_slot) return;

    for (int r = 0; r < MAX_WORLD_RESOURCES; r++) {
        if (!sim->resources[r].active) continue;
        b2Vec2 rpos = b2Body_GetPosition(sim->resources[r].body_id);

        bool touched = false;
        for (int i = 0; i < p->block_count; i++) {
            SimBlock* b = &p->blocks[i];
            if (!b->active) continue;
            b2Vec2 bpos = b2Body_GetWorldPoint(p->body_id, (b2Vec2){(float)b->bp.gx, (float)b->bp.gy});
            if (hypotf(rpos.x - bpos.x, rpos.y - bpos.y) <= 0.85f) {
                touched = true;
                break;
            }
        }
        if (touched) {
            for (int i = 0; i < p->block_count; i++) {
                SimBlock* sb = &p->blocks[i];
                if (sb->active && sb->bp.type == BLOCK_STORAGE && sb->bp.stored_count < STORAGE_CAPACITY) {
                    sb->bp.stored_res[sb->bp.stored_count++] = sim->resources[r].type;
                    b2DestroyBody(sim->resources[r].body_id);
                    sim->resources[r].active = false;
                    break;
                }
            }
        }
    }
}
static void sim_explode_fuel_tank(SimWorld* sim, b2Vec2 pos, float fuel_amount) {
    float ratio = fuel_amount / FUEL_TANK_CAPACITY;
    if (ratio < 0.15f) ratio = 0.15f;

    float radius = FUEL_EXPLOSION_RADIUS * (0.5f + 0.5f * ratio);
    float max_dmg = FUEL_EXPLOSION_MAX_DMG * ratio;
    float max_imp = FUEL_EXPLOSION_IMPULSE * ratio;

    for (int p = 0; p < MAX_PLAYERS; p++) {
        SimPlayer* sp = &sim->players[p];
        if (!sp->connected || sp->in_hangar || !b2Body_IsValid(sp->body_id)) continue;

        bool hit_ship = false;
        for (int b = 0; b < sp->block_count; b++) {
            SimBlock* blk = &sp->blocks[b];
            if (!blk->active) continue;

            b2Vec2 bpos = b2Body_GetWorldPoint(sp->body_id, (b2Vec2){(float)blk->bp.gx, (float)blk->bp.gy});
            float dx = bpos.x - pos.x;
            float dy = bpos.y - pos.y;
            float dist = hypotf(dx, dy);

            if (dist <= radius) {
                float falloff = 1.0f - (dist / radius);
                blk->hp -= max_dmg * falloff;

                if (dist > 0.01f) {
                    b2Vec2 imp = {(dx / dist) * max_imp * falloff, (dy / dist) * max_imp * falloff};
                    b2Body_ApplyLinearImpulse(sp->body_id, imp, bpos, true);
                }

                if (blk->hp <= 0.0f) {
                    float saved_fuel = blk->fuel;
                    blk->hp = 0.0f;
                    blk->active = false;
                    b2DestroyShape(blk->shape_id, false);
                    hit_ship = true;
                    if (blk->bp.type == BLOCK_FUEL_TANK && saved_fuel > 5.0f) {
                        sim_explode_fuel_tank(sim, bpos, saved_fuel * 0.5f);
                    }
                }
            }
        }
        if (hit_ship) {
            b2Body_UpdateMassFromShapes(sp->body_id);
            sim_detach_disconnected_blocks(sim, sp);
        }
    }

    int min_x = (int)floorf(pos.x - radius);
    int max_x = (int)ceilf(pos.x + radius);
    int min_y = (int)floorf(pos.y - radius);
    int max_y = (int)ceilf(pos.y + radius);
    for (int y = min_y; y <= max_y; y++) {
        for (int x = min_x; x <= max_x; x++) {
            if (x < 0 || x >= WORLD_GRID_W || y < 0 || y >= WORLD_GRID_H) continue;
            SimWorldTile* t = &sim->world[y][x];
            if (t->type != WORLD_TILE_HULL) continue;
            float dist = hypotf((x + 0.5f) - pos.x, (y + 0.5f) - pos.y);
            if (dist <= radius) {
                t->hp -= max_dmg * (1.0f - dist / radius);
                if (t->hp <= 0.0f) {
                    sim_drop_block_loot(sim, BLOCK_HULL, NULL, 0, (b2Vec2){x + 0.5f, y + 0.5f});
                    t->type = WORLD_TILE_EMPTY;
                    t->hp = 0.0f;
                    b2DestroyShape(t->shape_id, false);
                }
            }
        }
    }
}


static void sim_spawn_debris(SimWorld* sim, const SimBlock* src_blk, b2BodyId ship_body) {
    for (int i = 0; i < MAX_DEBRIS; i++) {
        if (!sim->debris[i].active) {
            b2Vec2 world_pos = b2Body_GetWorldPoint(ship_body, (b2Vec2){(float)src_blk->bp.gx, (float)src_blk->bp.gy});
            b2Rot rot = b2Body_GetRotation(ship_body);
            b2Vec2 vel = b2Body_GetLinearVelocity(ship_body);

            b2BodyDef bd = b2DefaultBodyDef();
            bd.type = b2_dynamicBody;
            bd.position = world_pos;
            bd.rotation = rot;
            bd.linearVelocity = (b2Vec2){vel.x + sim_randf(sim, -2.5f, 2.5f), vel.y + sim_randf(sim, -2.5f, 2.5f)};
            bd.angularVelocity = b2Body_GetAngularVelocity(ship_body) + sim_randf(sim, -4.0f, 4.0f);
            bd.linearDamping = 0.2f;
            bd.angularDamping = 0.2f;

            b2BodyId body = b2CreateBody(sim->world_id, &bd);
            SimDebris* d = &sim->debris[i];
            d->active = true;
            d->bp = src_blk->bp;
            d->hp = src_blk->hp;
            d->max_hp = src_blk->max_hp;
            d->fuel = src_blk->fuel; // <--- ДОБАВИТЬ: переносим топливо в оторванный бак
            d->body_id = body;
            d->tag = (BodyUserTag){OBJ_DEBRIS_BLOCK, d}; // Не забудь добавить OBJ_DEBRIS_BLOCK = 3 в PhysicsObjKind!

            b2Polygon box = b2MakeBox(0.5f, 0.5f);
            b2ShapeDef sd = b2DefaultShapeDef();
            sd.density = 1.0f;
            sd.userData = &d->tag;
            b2CreatePolygonShape(body, &sd, &box);
            return;
        }
    }
}

// Поиск связности (BFS) от центрального ядра (0,0): все отрезанные блоки отпадают как обломки
void sim_detach_disconnected_blocks(SimWorld* sim, SimPlayer* p) {
    if (!p || !p->connected || p->in_hangar || !b2Body_IsValid(p->body_id)) return;

    int core_idx = -1;
    for (int i = 0; i < p->block_count; i++) {
        if (p->blocks[i].active && p->blocks[i].bp.gx == 0 && p->blocks[i].bp.gy == 0) {
            core_idx = i;
            break;
        }
    }

    bool visited[MAX_BLOCKS] = {false};
    int queue[MAX_BLOCKS];
    int head = 0, tail = 0;

    if (core_idx >= 0) {
        visited[core_idx] = true;
        queue[tail++] = core_idx;
    }

    while (head < tail) {
        int cur = queue[head++];
        int cx = p->blocks[cur].bp.gx;
        int cy = p->blocks[cur].bp.gy;

        for (int i = 0; i < p->block_count; i++) {
            if (visited[i] || !p->blocks[i].active) continue;
            int dx = abs(p->blocks[i].bp.gx - cx);
            int dy = abs(p->blocks[i].bp.gy - cy);
            if (dx + dy == 1) {
                visited[i] = true;
                queue[tail++] = i;
            }
        }
    }

    bool any_detached = false;
    for (int i = 0; i < p->block_count; i++) {
        if (p->blocks[i].active && !visited[i]) {
            sim_spawn_debris(sim, &p->blocks[i], p->body_id);
            b2DestroyShape(p->blocks[i].shape_id, false);
            p->blocks[i].active = false;
            p->blocks[i].hp = 0.0f;
            any_detached = true;
        }
    }

    if (any_detached) {
        b2Body_UpdateMassFromShapes(p->body_id);
    }
}

static void sim_step_debris(SimWorld* sim, float dt) {
    for (int i = 0; i < MAX_DEBRIS; i++) {
        SimDebris* d = &sim->debris[i];
        if (!d->active) continue;

        d->hp -= DEBRIS_DECAY_PER_SEC * dt;
        if (d->hp <= 0.0f) {
            b2Vec2 pos = b2Body_GetPosition(d->body_id);
            if (d->bp.type == BLOCK_FUEL_TANK) {
                sim_explode_fuel_tank(sim, pos, d->fuel);
            } else {
                sim_drop_block_loot(sim, d->bp.type, d->bp.stored_res, d->bp.stored_count, pos);
            }
            b2DestroyBody(d->body_id);
            d->active = false;
        }
    }
}

void sim_step(SimWorld* sim, float dt) {
    sim->sim_time += dt;

    for (int i = 0; i < MAX_PLAYERS; i++) {
        sim_step_ship(sim, i, dt);
    }

    b2Vec2 gravity = b2World_GetGravity(sim->world_id);
    b2QueryFilter filter = b2DefaultQueryFilter();

    for (int i = 0; i < MAX_PROJECTILES; i++) {
        SimProjectile* pr = &sim->projs[i];
        if (!pr->active) continue;

        pr->vel.x += gravity.x * dt;
        pr->vel.y += gravity.y * dt;
        b2Vec2 step = {pr->vel.x * dt, pr->vel.y * dt};

        b2RayResult hit = b2World_CastRayClosest(sim->world_id, pr->pos, step, filter);
        if (hit.hit && hit.fraction > 0.001f) {
            b2BodyId hit_body = b2Shape_GetBody(hit.shapeId);
            if (!B2_ID_EQUALS(hit_body, pr->owner_body)) {
                BodyUserTag* tag = (BodyUserTag*)b2Shape_GetUserData(hit.shapeId);
                if (tag) {
                    if (tag->kind == OBJ_SHIP_BLOCK) {
                        SimBlock* blk = (SimBlock*)tag->ptr;
                        if (blk && blk->active) {
                            blk->hp -= pr->damage;
                            if (blk->hp <= 0.0f) {
                                b2Vec2 drop_pos = b2Body_GetWorldPoint(
                                    hit_body, (b2Vec2){(float)blk->bp.gx, (float)blk->bp.gy});
                                uint8_t btype = blk->bp.type;
                                float saved_fuel = blk->fuel;
                                uint8_t saved_res[STORAGE_CAPACITY];
                                uint8_t saved_cnt = blk->bp.stored_count;
                                memcpy(saved_res, blk->bp.stored_res, STORAGE_CAPACITY);

                                blk->hp = 0.0f;
                                blk->active = false;
                                b2DestroyShape(blk->shape_id, true);

                                for (int p = 0; p < MAX_PLAYERS; p++) {
                                    if (B2_ID_EQUALS(sim->players[p].body_id, hit_body)) {
                                        sim_detach_disconnected_blocks(sim, &sim->players[p]);
                                        break;
                                    }
                                }

                                if (btype == BLOCK_FUEL_TANK) {
                                    sim_explode_fuel_tank(sim, drop_pos, saved_fuel);
                                } else {
                                    sim_drop_block_loot(sim, btype, saved_res, saved_cnt, drop_pos);
                                }
                            }
                        }
                    } else if (tag->kind == OBJ_DEBRIS_BLOCK) {
                        SimDebris* deb = (SimDebris*)tag->ptr;
                        if (deb && deb->active) {
                            deb->hp -= pr->damage;
                            if (deb->hp <= 0.0f) {
                                b2Vec2 pos = b2Body_GetPosition(deb->body_id);
                                if (deb->bp.type == BLOCK_FUEL_TANK) {
                                    sim_explode_fuel_tank(sim, pos, deb->fuel);
                                } else {
                                    sim_drop_block_loot(sim, deb->bp.type, deb->bp.stored_res,
                                                        deb->bp.stored_count, pos);
                                }
                                b2DestroyBody(deb->body_id);
                                deb->active = false;
                            }
                        }
                    } else if (tag->kind == OBJ_WORLD_TILE) {
                        SimWorldTile* tile = (SimWorldTile*)tag->ptr;
                        if (tile && tile->type == WORLD_TILE_HULL) {
                            tile->hp -= pr->damage;
                            if (tile->hp <= 0.0f) {
                                b2Vec2 drop_pos = {(float)tile->gx + 0.5f, (float)tile->gy + 0.5f};
                                sim_drop_block_loot(sim, BLOCK_HULL, NULL, 0, drop_pos);
                                tile->type = WORLD_TILE_EMPTY;
                                tile->hp = 0.0f;
                                b2DestroyShape(tile->shape_id, false);
                            }
                        }
                    }
                }
                pr->active = false;
                continue;
            }
        }

        pr->pos.x += step.x;
        pr->pos.y += step.y;
        if (pr->pos.x < 0.0f || pr->pos.x > WORLD_GRID_W || pr->pos.y < 0.0f || pr->pos.y > WORLD_GRID_H) {
            pr->active = false;
        }
    }

    sim_step_debris(sim, dt);
    b2World_Step(sim->world_id, dt, 4);
}
