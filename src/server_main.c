#include "protocol.h"
#include "net.h"
#include "box2d/box2d.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <unistd.h>

typedef enum {
    OBJ_SHIP_BLOCK = 1,
    OBJ_WORLD_TILE = 2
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
    b2ShapeId shape_id;
    BodyUserTag tag;
    bool active;
} ServerBlock;

typedef struct {
    uint8_t gx, gy;
    uint8_t type; // WorldTileType
    float hp;
    b2ShapeId shape_id;
    BodyUserTag tag;
} ServerWorldTile;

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

static ServerWorldTile g_world[WORLD_GRID_H][WORLD_GRID_W];
static b2BodyId g_world_body;
static b2Vec2 g_spawn_points[MAX_PLAYERS];

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static float randf(float min_v, float max_v) {
    return min_v + ((float)rand() / (float)RAND_MAX) * (max_v - min_v);
}

static bool is_in_view(float cx, float cy, float tx, float ty) {
    return fabsf(tx - cx) <= VIEW_RADIUS_X && fabsf(ty - cy) <= VIEW_RADIUS_Y;
}

static void generate_random_world(b2WorldId world_id) {
    memset(g_world, 0, sizeof(g_world));

    b2BodyDef wdef = b2DefaultBodyDef();
    g_world_body = b2CreateBody(world_id, &wdef);
    b2ShapeDef sdef = b2DefaultShapeDef();

    // Параметры случайной замкнутой кривой в полярных координатах
    float cx = WORLD_GRID_W * 0.5f;
    float cy = WORLD_GRID_H * 0.5f;
    float base_r = 22.0f;
    float a1 = randf(2.0f, 4.5f), p1 = randf(0.0f, 6.28f);
    float a2 = randf(1.5f, 3.5f), p2 = randf(0.0f, 6.28f);
    float a3 = randf(1.0f, 2.5f), p3 = randf(0.0f, 6.28f);

    bool inside[WORLD_GRID_H][WORLD_GRID_W] = {false};

    for (int y = 1; y < WORLD_GRID_H - 1; y++) {
        for (int x = 1; x < WORLD_GRID_W - 1; x++) {
            float dx = (float)x + 0.5f - cx;
            float dy = (float)y + 0.5f - cy;
            float dist = sqrtf(dx * dx + dy * dy);
            float ang = atan2f(dy, dx);

            float max_r = base_r
                        + a1 * sinf(2.0f * ang + p1)
                        + a2 * cosf(3.0f * ang + p2)
                        + a3 * sinf(5.0f * ang + p3);

            if (dist < max_r) {
                inside[y][x] = true;
            }
        }
    }

    // Ставим неразрушимый периметр по контуру замкнутой фигуры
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
                ServerWorldTile* t = &g_world[y][x];
                t->gx = (uint8_t)x;
                t->gy = (uint8_t)y;
                t->type = WORLD_TILE_INDESTRUCTIBLE;
                t->hp = -1.0f;
                t->tag = (BodyUserTag){OBJ_WORLD_TILE, t};

                b2Polygon box = b2MakeOffsetBox(0.5f, 0.5f, (b2Vec2){x + 0.5f, y + 0.5f}, b2MakeRot(0.0f));
                sdef.userData = &t->tag;
                t->shape_id = b2CreatePolygonShape(g_world_body, &sdef, &box);
            }
        }
    }

    // Определяем точки спавна игроков слева и справа от центра внутри пещеры
    g_spawn_points[0] = (b2Vec2){cx - 11.0f, cy};
    g_spawn_points[1] = (b2Vec2){cx + 11.0f, cy};

    // Генерируем 18 случайных разрушимых кластеров из блоков корпуса внутри пещеры
    const int dirs4[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
    for (int c = 0; c < 18; c++) {
        int sx = (int)cx + (rand() % 32) - 16;
        int sy = (int)cy + (rand() % 32) - 16;
        int cluster_size = 3 + (rand() % 6);

        for (int step = 0; step < cluster_size; step++) {
            if (sx > 2 && sx < WORLD_GRID_W - 3 && sy > 2 && sy < WORLD_GRID_H - 3 && inside[sy][sx]) {
                // Не спавним блоки поверх точек появления кораблей (радиус 5м)
                float d0 = hypotf((sx + 0.5f) - g_spawn_points[0].x, (sy + 0.5f) - g_spawn_points[0].y);
                float d1 = hypotf((sx + 0.5f) - g_spawn_points[1].x, (sy + 0.5f) - g_spawn_points[1].y);

                if (d0 > 5.0f && d1 > 5.0f && g_world[sy][sx].type == WORLD_TILE_EMPTY) {
                    ServerWorldTile* t = &g_world[sy][sx];
                    t->gx = (uint8_t)sx;
                    t->gy = (uint8_t)sy;
                    t->type = WORLD_TILE_HULL;
                    t->hp = HP_HULL;
                    t->tag = (BodyUserTag){OBJ_WORLD_TILE, t};

                    b2Polygon box = b2MakeOffsetBox(0.5f, 0.5f, (b2Vec2){sx + 0.5f, sy + 0.5f}, b2MakeRot(0.0f));
                    sdef.userData = &t->tag;
                    t->shape_id = b2CreatePolygonShape(g_world_body, &sdef, &box);
                }
            }
            int d = rand() % 4;
            sx += dirs4[d][0];
            sy += dirs4[d][1];
        }
    }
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
        b->tag = (BodyUserTag){OBJ_SHIP_BLOCK, b};

        if (bp[i].type == BLOCK_THRUSTER) {
            b->max_hp = HP_THRUSTER;
            b->bp.max_force = THRUSTER_FORCE;
        } else if (bp[i].type == BLOCK_CANNON) {
            b->max_hp = HP_CANNON;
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

static void build_default_ship(b2WorldId world_id, ServerPlayer* p, float facing_dir) {
    NetBlueprintBlock bp[7] = {
        { 0,  0, BLOCK_HULL,     0.0f, 0.0f},
        {-1,  0, BLOCK_HULL,     0.0f, 0.0f},
        { 1,  0, BLOCK_HULL,     0.0f, 0.0f},
        { 0,  1, BLOCK_THRUSTER, -3.14159f * 0.5f, THRUSTER_FORCE},
        {-1,  1, BLOCK_THRUSTER, 0.0f, THRUSTER_FORCE},
        { 1,  1, BLOCK_THRUSTER, 3.14159f, THRUSTER_FORCE},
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
b2Vec2 pvel = {ship_vel.x + world_dir.x * 26.0f, ship_vel.y + world_dir.y * 26.0f};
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
BodyUserTag* tag = (BodyUserTag*)b2Shape_GetUserData(hit.shapeId);
if (tag) {
if (tag->kind == OBJ_SHIP_BLOCK) {
ServerBlock* blk = (ServerBlock*)tag->ptr;
if (blk && blk->active) {
blk->hp -= pr->damage;
if (blk->hp <= 0.0f) {
blk->hp = 0.0f;
blk->active = false;
b2DestroyShape(blk->shape_id, true);
}
}
} else if (tag->kind == OBJ_WORLD_TILE) {
ServerWorldTile* tile = (ServerWorldTile*)tag->ptr;
if (tile && tile->type == WORLD_TILE_HULL) {
tile->hp -= pr->damage;
if (tile->hp <= 0.0f) {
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
players[i].spawn_pos = g_spawn_points[i];
build_default_ship(world_id, &players[i], (i == 0) ? 1.0f : -1.0f);
printf("[SERVER] Player #%d connected!\n", i + 1);
return i;
}
}
return -1;
}
int main(int argc, char** argv) {
srand((unsigned int)time(NULL));
uint16_t port = (argc > 1) ? (uint16_t)atoi(argv[1]) : SERVER_PORT;
UdpSocket sock;
if (!net_open_server(&sock, port)) {
fprintf(stderr, "Failed to bind UDP port %u\n", port);
return 1;
}
b2WorldDef world_def = b2DefaultWorldDef();
world_def.gravity = (b2Vec2){0.0f, 9.8f};
b2WorldId world_id = b2CreateWorld(&world_def);
generate_random_world(world_id);
ServerPlayer players[MAX_PLAYERS] = {0};
ServerProjectile projs[MAX_PROJECTILES] = {0};
printf("[SERVER] Listening on UDP 0.0.0.0:%u (World %dx%d generated)\n", port, WORLD_GRID_W, WORLD_GRID_H);
const float dt = 1.0f / 60.0f;
uint8_t recv_buf[4096];
while (1) {
double frame_start = now_sec();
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
for (int i = 0; i < MAX_PLAYERS; i++) {
if (players[i].connected && (frame_start - players[i].last_seen) > 10.0) {
printf("[SERVER] Player #%d timed out.\n", i + 1);
if (b2Body_IsValid(players[i].body_id)) b2DestroyBody(players[i].body_id);
players[i] = (ServerPlayer){0};
}
}
for (int i = 0; i < MAX_PLAYERS; i++) {
step_player_ship(&players[i], projs, dt);
}
step_projectiles(world_id, projs, dt);
b2World_Step(world_id, dt, 4);
// Персональная фильтрация видимости (AOI) и отправка каждому игроку
for (int target = 0; target < MAX_PLAYERS; target++) {
if (!players[target].connected || !b2Body_IsValid(players[target].body_id)) continue;
b2Vec2 my_com = b2Body_GetWorldCenter(players[target].body_id);
ServerStatePacket state = {0};
state.pkt_type = PKT_SERVER_STATE;
state.your_player_id = (uint8_t)target;
state.cam_x = my_com.x;
state.cam_y = my_com.y;
// 1. Корабли (только в пределах поля зрения)
for (int i = 0; i < MAX_PLAYERS; i++) {
state.ships[i].connected = players[i].connected ? 1 : 0;
if (!players[i].connected || !b2Body_IsValid(players[i].body_id)) continue;
b2Vec2 com = b2Body_GetWorldCenter(players[i].body_id);
if (i != target && !is_in_view(my_com.x, my_com.y, com.x, com.y)) {
state.ships[i].visible = 0;
continue; // Вне поля зрения — не отправляем координаты и блоки врага!
}
state.ships[i].visible = 1;
b2Vec2 pos = b2Body_GetPosition(players[i].body_id);
b2Rot rot = b2Body_GetRotation(players[i].body_id);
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
// 2. Снаряды (только в пределах поля зрения)
for (int i = 0; i < MAX_PROJECTILES; i++) {
if (!projs[i].active) continue;
if (!is_in_view(my_com.x, my_com.y, projs[i].pos.x, projs[i].pos.y)) continue;
state.projectiles[i].active = 1;
state.projectiles[i].x = projs[i].pos.x;
state.projectiles[i].y = projs[i].pos.y;
state.projectiles[i].vx = projs[i].vel.x;
state.projectiles[i].vy = projs[i].vel.y;
}
// 3. Видимые блоки мира в окне обзора вокруг игрока
int min_gx = (int)floorf(my_com.x - VIEW_RADIUS_X);
int max_gx = (int)ceilf(my_com.x + VIEW_RADIUS_X);
int min_gy = (int)floorf(my_com.y - VIEW_RADIUS_Y);
int max_gy = (int)ceilf(my_com.y + VIEW_RADIUS_Y);
if (min_gx < 0) min_gx = 0;
if (max_gx >= WORLD_GRID_W) max_gx = WORLD_GRID_W - 1;
if (min_gy < 0) min_gy = 0;
if (max_gy >= WORLD_GRID_H) max_gy = WORLD_GRID_H - 1;
uint16_t vis_count = 0;
for (int y = min_gy; y <= max_gy; y++) {
for (int x = min_gx; x <= max_gx; x++) {
if (g_world[y][x].type != WORLD_TILE_EMPTY && vis_count < MAX_VISIBLE_WORLD_BLOCKS) {
state.visible_tiles[vis_count++] = (NetWorldTile){
.gx = (uint8_t)x,
.gy = (uint8_t)y,
.type = g_world[y][x].type,
.hp = g_world[y][x].hp
};
}
}
}
state.visible_tile_count = vis_count;
// Отправляем только реально заполненную часть пакета (экономия трафика!)
size_t header_and_entities = offsetof(ServerStatePacket, visible_tiles);
size_t packet_size = header_and_entities + sizeof(NetWorldTile) * vis_count;
net_send_to(&sock, &state, packet_size, &players[target].addr);
}
double elapsed = now_sec() - frame_start;
if (elapsed < dt) {
usleep((useconds_t)((dt - elapsed) * 1e6));
}
}
b2DestroyWorld(world_id);
net_close(&sock);
return 0;
}
