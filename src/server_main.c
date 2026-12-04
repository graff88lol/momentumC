#include "protocol.h"
#include "net.h"
#include "box2d/box2d.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    NetBlueprintBlock bp;
    b2Vec2 dir;
    float throttle;
    float cooldown;
    float hp;
    float max_hp;
    b2ShapeId shape_id;
    bool active;
} ServerBlock;

typedef struct {
    bool connected;
    struct sockaddr_in addr;
    double last_seen;

    b2BodyId body_id;
    b2Vec2 spawn_pos;
    ServerBlock blocks[MAX_BLOCKS];
    int block_count;

    ClientInputPacket last_input;
} ServerPlayer;

typedef struct {
    b2Vec2 pos;
    b2Vec2 vel;
    float damage;
    b2BodyId owner_body;
    bool active;
} ServerProjectile;

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void create_arena_walls(b2WorldId world_id) {
    b2BodyDef wall_def = b2DefaultBodyDef();
    b2BodyId arena_body = b2CreateBody(world_id, &wall_def);
    b2ShapeDef shape_def = b2DefaultShapeDef();

    float w = ARENA_WIDTH_M;
    float h = ARENA_HEIGHT_M;
    float t = 1.0f; // Толщина стен 1 метр

    // Пол, Потолок, Левая и Правая стены
    b2Polygon bottom = b2MakeOffsetBox(w * 0.5f, t, (b2Vec2){w * 0.5f, h}, b2MakeRot(0.0f));
    b2Polygon top    = b2MakeOffsetBox(w * 0.5f, t, (b2Vec2){w * 0.5f, 0.0f}, b2MakeRot(0.0f));
    b2Polygon left   = b2MakeOffsetBox(t, h * 0.5f, (b2Vec2){0.0f, h * 0.5f}, b2MakeRot(0.0f));
    b2Polygon right  = b2MakeOffsetBox(t, h * 0.5f, (b2Vec2){w, h * 0.5f}, b2MakeRot(0.0f));

    b2CreatePolygonShape(arena_body, &shape_def, &bottom);
    b2CreatePolygonShape(arena_body, &shape_def, &top);
    b2CreatePolygonShape(arena_body, &shape_def, &left);
    b2CreatePolygonShape(arena_body, &shape_def, &right);
}

static void build_player_ship(b2WorldId world_id, ServerPlayer* p, const NetBlueprintBlock* bp, int count) {
    if (b2Body_IsValid(p->body_id)) {
        b2DestroyBody(p->body_id);
    }
    memset(p->blocks, 0, sizeof(p->blocks));
    p->block_count = 0;

    b2BodyDef ship_def = b2DefaultBodyDef();
    ship_def.type = b2_dynamicBody;
    ship_def.position = p->spawn_pos;
    ship_def.angularDamping = 0.5f;
    ship_def.linearDamping = 0.15f;
    p->body_id = b2CreateBody(world_id, &ship_def);

    for (int i = 0; i < count && i < MAX_BLOCKS; i++) {
        if (bp[i].type == BLOCK_NONE) continue;

        ServerBlock* b = &p->blocks[p->block_count++];
        b->bp = bp[i];
        b->active = true;
        b->dir = (b2Vec2){cosf(bp[i].angle), sinf(bp[i].angle)};

        if (bp[i].type == BLOCK_THRUSTER) b->max_hp = HP_THRUSTER;
        else if (bp[i].type == BLOCK_CANNON) b->max_hp = HP_CANNON;
        else b->max_hp = HP_HULL;
        b->hp = b->max_hp;

        b2Polygon box = b2MakeOffsetBox(0.5f, 0.5f, (b2Vec2){(float)bp[i].gx, (float)bp[i].gy}, b2MakeRot(0.0f));
        b2ShapeDef shape_def = b2DefaultShapeDef();
        shape_def.density = 1.0f;
        shape_def.userData = b;
        b->shape_id = b2CreatePolygonShape(p->body_id, &shape_def, &box);
    }

    b2Body_UpdateMassFromShapes(p->body_id);
}

static void build_default_ship(b2WorldId world_id, ServerPlayer* p, float facing_dir) {
    // Стартовый симметричный корабль, чтобы можно было летать сразу после коннекта
    NetBlueprintBlock bp[7] = {
        { 0,  0, BLOCK_HULL,     0.0f, 0.0f},
        {-1,  0, BLOCK_HULL,     0.0f, 0.0f},
        { 1,  0, BLOCK_HULL,     0.0f, 0.0f},
        { 0,  1, BLOCK_THRUSTER, -3.14159f * 0.5f, 55.0f}, // Тяга вверх
        {-1,  1, BLOCK_THRUSTER, 0.0f, 30.0f},             // Тяга вправо
        { 1,  1, BLOCK_THRUSTER, 3.14159f, 30.0f},         // Тяга влево
        { (int8_t)facing_dir, -1, BLOCK_CANNON, (facing_dir > 0 ? -0.25f : -3.14159f + 0.25f), 0.0f}
    };
    build_player_ship(world_id, p, bp, 7);
}

static void spawn_projectile(ServerProjectile* projs, b2Vec2 pos, b2Vec2 vel, float damage, b2BodyId owner) {
    for (int i = 0; i < MAX_PROJECTILES; i++) {
        if (!projs[i].active) {
            projs[i] = (ServerProjectile){pos, vel, damage, owner, true};
            return;
        }
    }
}

static void step_player_ship(ServerPlayer* p, ServerProjectile* projs, float dt) {
    if (!p->connected || !b2Body_IsValid(p->body_id)) return;

    const float EPS = 0.05f;
    b2Vec2 com = b2Body_GetLocalCenter(p->body_id);
    b2Vec2 ship_vel = b2Body_GetLinearVelocity(p->body_id);
    ClientInputPacket in = p->last_input;

    for (int i = 0; i < p->block_count; i++) {
        ServerBlock* b = &p->blocks[i];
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

            if (lin + ang > EPS) {
                b->throttle = 1.0f;
                b2Vec2 world_force = b2Body_GetWorldVector(p->body_id, (b2Vec2){b->dir.x * b->bp.max_force, b->dir.y * b->bp.max_force});
                b2Vec2 world_pt = b2Body_GetWorldPoint(p->body_id, (b2Vec2){(float)b->bp.gx, (float)b->bp.gy});
                b2Body_ApplyForce(p->body_id, world_force, world_pt, true);
            }
        } else if (b->bp.type == BLOCK_CANNON && in.fire && b->cooldown <= 0.0f) {
            b2Vec2 world_dir = b2Body_GetWorldVector(p->body_id, b->dir);
            b2Vec2 world_pos = b2Body_GetWorldPoint(p->body_id, (b2Vec2){(float)b->bp.gx, (float)b->bp.gy});

            b2Vec2 muzzle = {world_pos.x + world_dir.x * 0.75f, world_pos.y + world_dir.y * 0.75f};
            b2Vec2 pvel = {ship_vel.x + world_dir.x * 24.0f, ship_vel.y + world_dir.y * 24.0f};

            spawn_projectile(projs, muzzle, pvel, CANNON_DAMAGE, p->body_id);
            b->cooldown = CANNON_COOLDOWN;

            b2Vec2 recoil = {-world_dir.x * 12.0f, -world_dir.y * 12.0f};
            b2Body_ApplyLinearImpulse(p->body_id, recoil, world_pos, true);
        }
    }
}

static void step_projectiles(b2WorldId world_id, ServerProjectile* projs, float dt) {
    b2Vec2 gravity = b2World_GetGravity(world_id);
    b2QueryFilter filter = b2DefaultQueryFilter();

    for (int i = 0; i < MAX_PROJECTILES; i++) {
        ServerProjectile* pr = &projs[i];
        if (!pr->active) continue;

        pr->vel.x += gravity.x * dt;
        pr->vel.y += gravity.y * dt;
        b2Vec2 step = {pr->vel.x * dt, pr->vel.y * dt};

        b2RayResult hit = b2World_CastRayClosest(world_id, pr->pos, step, filter);
        if (hit.hit) {
            b2BodyId hit_body = b2Shape_GetBody(hit.shapeId);
            if (!B2_ID_EQUALS(hit_body, pr->owner_body)) {
                ServerBlock* blk = (ServerBlock*)b2Shape_GetUserData(hit.shapeId);
                if (blk && blk->active) {
                    blk->hp -= pr->damage;
                    if (blk->hp <= 0.0f) {
                        blk->hp = 0.0f;
                        blk->active = false;
                        b2DestroyShape(blk->shape_id, true);
                    }
                }
                pr->active = false;
                continue;
            }
        }

        pr->pos.x += step.x;
        pr->pos.y += step.y;
        if (pr->pos.x < 0.0f || pr->pos.x > ARENA_WIDTH_M || pr->pos.y < 0.0f || pr->pos.y > ARENA_HEIGHT_M) {
            pr->active = false;
        }
    }
}

static int find_or_register_player(b2WorldId world_id, ServerPlayer* players, const struct sockaddr_in* from, double t) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (players[i].connected &&
            players[i].addr.sin_addr.s_addr == from->sin_addr.s_addr &&
            players[i].addr.sin_port == from->sin_port) {
            players[i].last_seen = t;
            return i;
        }
    }
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (!players[i].connected) {
            players[i].connected = true;
            players[i].addr = *from;
            players[i].last_seen = t;
            players[i].spawn_pos = (i == 0) ? (b2Vec2){8.0f, 11.0f} : (b2Vec2){32.0f, 11.0f};
            build_default_ship(world_id, &players[i], (i == 0) ? 1.0f : -1.0f);
            printf("[SERVER] Player #%d connected!\n", i + 1);
            return i;
        }
    }
    return -1;
}

int main(int argc, char** argv) {
    uint16_t port = (argc > 1) ? (uint16_t)atoi(argv[1]) : SERVER_PORT;

    UdpSocket sock;
    if (!net_open_server(&sock, port)) {
        fprintf(stderr, "Failed to bind UDP port %u\n", port);
        return 1;
    }

    b2WorldDef world_def = b2DefaultWorldDef();
    world_def.gravity = (b2Vec2){0.0f, 9.8f};
    b2WorldId world_id = b2CreateWorld(&world_def);
    create_arena_walls(world_id);

    ServerPlayer players[MAX_PLAYERS] = {0};
    ServerProjectile projs[MAX_PROJECTILES] = {0};

    printf("[SERVER] Listening on UDP 0.0.0.0:%u ...\n", port);

    const float dt = 1.0f / 60.0f;
    uint8_t recv_buf[4096];

    while (1) {
        double frame_start = now_sec();

        // 1. Вычитываем все входящие пакеты от клиентов
        struct sockaddr_in from;
        int bytes;
        while ((bytes = net_recv_from(&sock, recv_buf, sizeof(recv_buf), &from)) > 0) {
            int pid = find_or_register_player(world_id, players, &from, frame_start);
            if (pid < 0) continue;

            uint8_t pkt_type = recv_buf[0];
            if (pkt_type == PKT_CLIENT_INPUT && bytes >= (int)sizeof(ClientInputPacket)) {
                memcpy(&players[pid].last_input, recv_buf, sizeof(ClientInputPacket));
} else if (pkt_type == PKT_CLIENT_BLUEPRINT && bytes >= (int)sizeof(ClientBlueprintPacket)) {
ClientBlueprintPacket* bp_pkt = (ClientBlueprintPacket*)recv_buf;
build_player_ship(world_id, &players[pid], bp_pkt->blocks, bp_pkt->block_count);
printf("[SERVER] Player #%d deployed new ship (%d blocks)\n", pid + 1, bp_pkt->block_count);
}
}
// Отключаем игроков по таймауту (10 сек без пакетов)
for (int i = 0; i < MAX_PLAYERS; i++) {
if (players[i].connected && (frame_start - players[i].last_seen) > 10.0) {
printf("[SERVER] Player #%d timed out.\n", i + 1);
if (b2Body_IsValid(players[i].body_id)) b2DestroyBody(players[i].body_id);
players[i] = (ServerPlayer){0};
}
}
// 2. Шаг симуляции
for (int i = 0; i < MAX_PLAYERS; i++) {
step_player_ship(&players[i], projs, dt);
}
step_projectiles(world_id, projs, dt);
b2World_Step(world_id, dt, 4);
// 3. Формируем снапшот и рассылаем всем подключенным игрокам
ServerStatePacket state = {0};
state.pkt_type = PKT_SERVER_STATE;
for (int i = 0; i < MAX_PLAYERS; i++) {
state.ships[i].connected = players[i].connected ? 1 : 0;
if (!players[i].connected || !b2Body_IsValid(players[i].body_id)) continue;
b2Vec2 pos = b2Body_GetPosition(players[i].body_id);
b2Rot rot = b2Body_GetRotation(players[i].body_id);
b2Vec2 com = b2Body_GetWorldCenter(players[i].body_id);
state.ships[i].pos_x = pos.x;
state.ships[i].pos_y = pos.y;
state.ships[i].angle = b2Rot_GetAngle(rot);
state.ships[i].com_x = com.x;
state.ships[i].com_y = com.y;
state.ships[i].block_count = (uint8_t)players[i].block_count;
for (int b = 0; b < players[i].block_count; b++) {
ServerBlock* sb = &players[i].blocks[b];
NetBlockState* nb = &state.ships[i].blocks[b];
nb->gx = sb->bp.gx;
nb->gy = sb->bp.gy;
nb->type = sb->bp.type;
nb->active = sb->active ? 1 : 0;
nb->angle = sb->bp.angle;
nb->hp = sb->hp;
nb->max_hp = sb->max_hp;
nb->throttle = sb->throttle;
nb->cooldown_ratio = sb->cooldown / CANNON_COOLDOWN;
}
}
for (int i = 0; i < MAX_PROJECTILES; i++) {
state.projectiles[i].active = projs[i].active ? 1 : 0;
state.projectiles[i].x = projs[i].pos.x;
state.projectiles[i].y = projs[i].pos.y;
state.projectiles[i].vx = projs[i].vel.x;
state.projectiles[i].vy = projs[i].vel.y;
}
for (int i = 0; i < MAX_PLAYERS; i++) {
if (players[i].connected) {
state.your_player_id = (uint8_t)i;
net_send_to(&sock, &state, sizeof(state), &players[i].addr);
}
}
// Выдерживаем стабильные 60 Гц
double elapsed = now_sec() - frame_start;
if (elapsed < dt) {
usleep((useconds_t)((dt - elapsed) * 1e6));
}
}
b2DestroyWorld(world_id);
net_close(&sock);
return 0;
}
