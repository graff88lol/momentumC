#include "raylib.h"
#include "box2d/box2d.h"
#include <math.h>
#include <stdlib.h>
#include <time.h>

#define PPM 32.0f
#define MAX_BLOCKS 32
#define TOTAL_BLOCKS 15
#define THRUSTER_COUNT 8

typedef struct {
    b2Vec2 grid_pos;    // Локальные координаты блока в сетке (метры)
    b2Vec2 thrust_dir;  // Единичный вектор куда ТОЛКАЕТ двигатель (локальный)
    float max_force;    // Максимальная тяга (Ньютоны)
    float throttle;     // Текущая тяга [0..1]
    b2ShapeId shape_id; // Хитбокс в Box2D
    bool active;
    Color color;
} ShipBlock;

typedef struct {
    b2BodyId body_id;
    ShipBlock blocks[MAX_BLOCKS];
    int block_count;
} Ship;

typedef struct {
    b2Vec2 move;   // Мировые оси: x [-1..1], y [-1..1]
    float torque;  // Локальное вращение: [-1..1]
} ShipCommand;

void add_ship_block(Ship* ship, float gx, float gy, b2Vec2 thrust_dir, float force, Color color) {
    if (ship->block_count >= MAX_BLOCKS) return;

    ShipBlock* b = &ship->blocks[ship->block_count++];
    b->grid_pos = (b2Vec2){gx, gy};
    b->thrust_dir = thrust_dir;
    b->max_force = force;
    b->throttle = 0.0f;
    b->active = true;
    b->color = color;

    b2Polygon box = b2MakeOffsetBox(0.5f, 0.5f, b->grid_pos, b2MakeRot(0.0f));
    b2ShapeDef shape_def = b2DefaultShapeDef();
    shape_def.density = 1.0f;
    b->shape_id = b2CreatePolygonShape(ship->body_id, &shape_def, &box);
}

void generate_random_ship(b2WorldId world_id, Ship* ship, b2Vec2 spawn_pos) {
    if (b2Body_IsValid(ship->body_id)) {
        b2DestroyBody(ship->body_id);
    }
    *ship = (Ship){0};

    b2BodyDef ship_def = b2DefaultBodyDef();
    ship_def.type = b2_dynamicBody;
    ship_def.position = spawn_pos;
    ship_def.angularDamping = 0.4f;
    ship_def.linearDamping = 0.1f;
    ship->body_id = b2CreateBody(world_id, &ship_def);

    int coords[TOTAL_BLOCKS][2];
    coords[0][0] = 0;
    coords[0][1] = 0;
    int placed = 1;

    const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

    while (placed < TOTAL_BLOCKS) {
        int base_idx = GetRandomValue(0, placed - 1);
        int d = GetRandomValue(0, 3);
        int nx = coords[base_idx][0] + dirs[d][0];
        int ny = coords[base_idx][1] + dirs[d][1];

        bool exists = false;
        for (int i = 0; i < placed; i++) {
            if (coords[i][0] == nx && coords[i][1] == ny) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            coords[placed][0] = nx;
            coords[placed][1] = ny;
            placed++;
        }
    }

    bool is_thruster[TOTAL_BLOCKS] = {false};
    int assigned = 0;
    while (assigned < THRUSTER_COUNT && assigned < TOTAL_BLOCKS - 1) {
        int idx = GetRandomValue(1, TOTAL_BLOCKS - 1);
        if (!is_thruster[idx]) {
            is_thruster[idx] = true;
            assigned++;
        }
    }

    for (int i = 0; i < TOTAL_BLOCKS; i++) {
        if (is_thruster[i]) {
            float angle_rad = (float)GetRandomValue(0, 359) * DEG2RAD;
            b2Vec2 dir = {cosf(angle_rad), sinf(angle_rad)};
            add_ship_block(ship, (float)coords[i][0], (float)coords[i][1], dir, 45.0f, DARKBLUE);
        } else {
            Color hull_color = (i == 0) ? GOLD : GRAY;
            add_ship_block(ship, (float)coords[i][0], (float)coords[i][1], (b2Vec2){0.0f, 0.0f}, 0.0f, hull_color);
        }
    }

    b2Body_UpdateMassFromShapes(ship->body_id);
}

void remove_random_thruster(Ship* ship) {
    for (int i = ship->block_count - 1; i >= 1; i--) {
        if (ship->blocks[i].active && ship->blocks[i].max_force > 0.0f) {
            ship->blocks[i].active = false;
            b2DestroyShape(ship->blocks[i].shape_id, true);
            break;
        }
    }
}

ShipCommand get_player_command(void) {
    ShipCommand cmd = {0};
    if (IsKeyDown(KEY_W))      cmd.move.y = -1.0f;
    else if (IsKeyDown(KEY_S)) cmd.move.y =  1.0f;
    else if (IsKeyDown(KEY_A)) cmd.move.x = -1.0f;
    else if (IsKeyDown(KEY_D)) cmd.move.x =  1.0f;
    else if (IsKeyDown(KEY_Q)) cmd.torque = -1.0f;
    else if (IsKeyDown(KEY_E)) cmd.torque =  1.0f;
    return cmd;
}

void ship_execute_command(Ship* ship, ShipCommand cmd) {
    const float EPS = 0.05f;
    b2Vec2 com = b2Body_GetLocalCenter(ship->body_id);

    for (int i = 0; i < ship->block_count; i++) {
        ShipBlock* b = &ship->blocks[i];
        b->throttle = 0.0f;
        if (!b->active || b->max_force <= 0.0f) continue;

        b2Vec2 world_thrust_dir = b2Body_GetWorldVector(ship->body_id, b->thrust_dir);
        float linear_alignment = world_thrust_dir.x * cmd.move.x + world_thrust_dir.y * cmd.move.y;

        float rx = b->grid_pos.x - com.x;
        float ry = b->grid_pos.y - com.y;
        float engine_torque = rx * b->thrust_dir.y - ry * b->thrust_dir.x;
        float angular_alignment = engine_torque * cmd.torque;

        if (linear_alignment + angular_alignment > EPS) {
            b->throttle = 1.0f;
        }
    }
}

void apply_ship_thrust(Ship* ship) {
    for (int i = 0; i < ship->block_count; i++) {
        ShipBlock* b = &ship->blocks[i];
        if (!b->active || b->throttle <= 0.0f) continue;

        b2Vec2 local_force = {
            b->thrust_dir.x * b->max_force * b->throttle,
            b->thrust_dir.y * b->max_force * b->throttle
        };
        b2Vec2 world_force = b2Body_GetWorldVector(ship->body_id, local_force);
        b2Vec2 world_point = b2Body_GetWorldPoint(ship->body_id, b->grid_pos);

        b2Body_ApplyForce(ship->body_id, world_force, world_point, true);
    }
}

void draw_thruster_nozzle(Ship* ship, ShipBlock* b) {
    b2Vec2 world_pos = b2Body_GetWorldPoint(ship->body_id, b->grid_pos);
    // Струя газов вылетает против вектора тяги
    b2Vec2 exhaust_dir = b2Body_GetWorldVector(ship->body_id, (b2Vec2){-b->thrust_dir.x, -b->thrust_dir.y});
    b2Vec2 perp = {-exhaust_dir.y, exhaust_dir.x};

    Vector2 center = {world_pos.x * PPM, world_pos.y * PPM};
    float inner_dist = PPM * 0.35f;
    float outer_dist = PPM * 0.68f;
    float w_in = PPM * 0.14f;
    float w_out = PPM * 0.26f;

    Vector2 p1 = {center.x + exhaust_dir.x * inner_dist - perp.x * w_in,  center.y + exhaust_dir.y * inner_dist - perp.y * w_in};
    Vector2 p2 = {center.x + exhaust_dir.x * inner_dist + perp.x * w_in,  center.y + exhaust_dir.y * inner_dist + perp.y * w_in};
    Vector2 p3 = {center.x + exhaust_dir.x * outer_dist + perp.x * w_out, center.y + exhaust_dir.y * outer_dist + perp.y * w_out};
    Vector2 p4 = {center.x + exhaust_dir.x * outer_dist - perp.x * w_out, center.y + exhaust_dir.y * outer_dist - perp.y * w_out};

    // Рисуем огонь при включенной тяге
    if (b->throttle > 0.0f) {
        float flicker = (float)GetRandomValue(85, 135) / 100.0f;
        float flame_len = outer_dist + PPM * 1.15f * b->throttle * flicker;
        Vector2 tip = {center.x + exhaust_dir.x * flame_len, center.y + exhaust_dir.y * flame_len};

        // Мягкий ореол вокруг факела
        Vector2 nozzle_exit = {center.x + exhaust_dir.x * outer_dist, center.y + exhaust_dir.y * outer_dist};
        DrawCircleGradient(nozzle_exit, PPM * 0.65f, Fade(ORANGE, 0.45f), BLANK);

        // Внешний оранжево-красный факел (порядок p4 -> p3 -> tip = против часовой стрелки!)
        DrawTriangle(p4, p3, tip, ORANGE);

        // Средний желтый язык пламени
        float mid_len = outer_dist + PPM * 0.70f * b->throttle * flicker;
        Vector2 mid_tip = {center.x + exhaust_dir.x * mid_len, center.y + exhaust_dir.y * mid_len};
        DrawTriangle(p4, p3, mid_tip, YELLOW);

        // Горячее белое ядро у самого среза сопла
        float core_len = outer_dist + PPM * 0.32f * b->throttle;
        Vector2 core_tip = {center.x + exhaust_dir.x * core_len, center.y + exhaust_dir.y * core_len};
        DrawTriangle(p4, p3, core_tip, RAYWHITE);
    }

    // Корпус сопла (порядок p1 -> p4 -> p3 и p1 -> p3 -> p2 = против часовой стрелки)
    DrawTriangle(p1, p4, p3, DARKGRAY);
    DrawTriangle(p1, p3, p2, DARKGRAY);
    DrawLineEx(p1, p4, 1.5f, LIGHTGRAY);
    DrawLineEx(p2, p3, 1.5f, LIGHTGRAY);
    DrawLineEx(p4, p3, 2.0f, GRAY);
}

int main(void) {
    SetRandomSeed((unsigned int)time(NULL));
    InitWindow(1280, 720, "HighFleet Random Ship - Raylib + Box2D v3");
    SetTargetFPS(60);

    b2WorldDef world_def = b2DefaultWorldDef();
    world_def.gravity = (b2Vec2){0.0f, 9.8f};
    b2WorldId world_id = b2CreateWorld(&world_def);

    b2BodyDef ground_def = b2DefaultBodyDef();
    ground_def.position = (b2Vec2){20.0f, 22.0f};
    b2BodyId ground_id = b2CreateBody(world_id, &ground_def);
    b2Polygon ground_box = b2MakeBox(25.0f, 1.0f);
    b2ShapeDef ground_shape = b2DefaultShapeDef();
    b2CreatePolygonShape(ground_id, &ground_shape, &ground_box);

    Ship ship = {0};
    b2Vec2 spawn_pos = {20.0f, 10.0f};
    generate_random_ship(world_id, &ship, spawn_pos);

    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_R)) {
            generate_random_ship(world_id, &ship, spawn_pos);
        }
        if (IsKeyPressed(KEY_X)) {
            remove_random_thruster(&ship);
        }

        ShipCommand cmd = get_player_command();
        ship_execute_command(&ship, cmd);
        apply_ship_thrust(&ship);

        b2World_Step(world_id, 1.0f / 60.0f, 4);

        BeginDrawing();
        ClearBackground((Color){18, 22, 28, 255});

        DrawRectangle(0, (int)((22.0f - 1.0f) * PPM), 1280, (int)(2.0f * PPM), (Color){35, 55, 45, 255});

        b2Rot rot = b2Body_GetRotation(ship.body_id);
        float angle_deg = b2Rot_GetAngle(rot) * RAD2DEG;

        for (int i = 0; i < ship.block_count; i++) {
            ShipBlock* b = &ship.blocks[i];
            if (!b->active) continue;

            b2Vec2 world_pos = b2Body_GetWorldPoint(ship.body_id, b->grid_pos);
            Rectangle rect = {world_pos.x * PPM, world_pos.y * PPM, PPM, PPM};
            Vector2 origin = {PPM * 0.5f, PPM * 0.5f};

            DrawRectanglePro(rect, origin, angle_deg, b->color);
        }

        for (int i = 0; i < ship.block_count; i++) {
            ShipBlock* b = &ship.blocks[i];
            if (b->active && b->max_force > 0.0f) {
                draw_thruster_nozzle(&ship, b);
            }
        }

        b2Vec2 world_com = b2Body_GetWorldCenter(ship.body_id);
        int cx = (int)(world_com.x * PPM);
        int cy = (int)(world_com.y * PPM);
        DrawCircle(cx, cy, 5.0f, RED);
        DrawCircleLines(cx, cy, 8.0f, RED);

        DrawText("WASD - World Thrust | QE - Rotate | R - New Random Ship | X - Destroy Thruster", 20, 20, 20, RAYWHITE);
        EndDrawing();
    }

    b2DestroyWorld(world_id);
    CloseWindow();
    return 0;
}

