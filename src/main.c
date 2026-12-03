#include "raylib.h"
#include "box2d/box2d.h"
#include "ship.h"
#include "editor.h"
#include "render.h"
#include <time.h>

typedef enum {
    MODE_FLIGHT,
    MODE_EDITOR
} GameMode;

static ShipCommand get_player_command(void) {
    ShipCommand cmd = {0};
    if (IsKeyDown(KEY_W))      cmd.move.y = -1.0f;
    else if (IsKeyDown(KEY_S)) cmd.move.y =  1.0f;
    else if (IsKeyDown(KEY_A)) cmd.move.x = -1.0f;
    else if (IsKeyDown(KEY_D)) cmd.move.x =  1.0f;
    else if (IsKeyDown(KEY_Q)) cmd.torque = -1.0f;
    else if (IsKeyDown(KEY_E)) cmd.torque =  1.0f;

    if (IsKeyDown(KEY_SPACE))  cmd.fire = true;
    return cmd;
}

int main(void) {
    SetRandomSeed((unsigned int)time(NULL));
    InitWindow(1280, 720, "MomentumC - Multi-Ship & Cannons");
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

    const int SHIP_COUNT = 2;
    Ship ships[MAX_SHIPS] = {0};
    ShipEditor editors[MAX_SHIPS] = {0};
    b2Vec2 spawn_positions[MAX_SHIPS] = {
        {10.0f, 10.0f},
        {30.0f, 10.0f}
    };

    for (int i = 0; i < SHIP_COUNT; i++) {
        editor_init(&editors[i], 7, 2);
        ship_build_from_blueprint(world_id, &ships[i], editors[i].blocks, editors[i].count, spawn_positions[i]);
    }

    Projectile projectiles[MAX_PROJECTILES] = {0};
    int active_ship = 0;

    GameMode mode = MODE_FLIGHT;
    Vector2 editor_center = {640.0f, 380.0f};
    float editor_cell_px = 44.0f;
    float dt = 1.0f / 60.0f;

    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_C)) {
            active_ship = (active_ship + 1) % SHIP_COUNT;
        }

        if (IsKeyPressed(KEY_TAB)) {
            if (mode == MODE_FLIGHT) {
                mode = MODE_EDITOR;
            } else {
                ship_build_from_blueprint(world_id, &ships[active_ship], editors[active_ship].blocks, editors[active_ship].count, spawn_positions[active_ship]);
                mode = MODE_FLIGHT;
            }
        }

        if (mode == MODE_FLIGHT) {
            if (IsKeyPressed(KEY_R)) {
                for (int i = 0; i < SHIP_COUNT; i++) {
                    ship_generate_random_blueprint(editors[i].blocks, &editors[i].count, 15, 7, 2);
                    ship_build_from_blueprint(world_id, &ships[i], editors[i].blocks, editors[i].count, spawn_positions[i]);
                }
            }

            for (int i = 0; i < SHIP_COUNT; i++) {
                ShipCommand cmd = {0};
                if (i == active_ship) {
                    cmd = get_player_command();
                } else {
                    b2Vec2 pos = b2Body_GetPosition(ships[i].body_id);
                    if (pos.y > 11.0f) cmd.move.y = -1.0f;
                }
                ship_update_and_execute(world_id, &ships[i], cmd, projectiles, MAX_PROJECTILES, dt);
                ship_apply_thrust(&ships[i]);
            }

            projectiles_update(world_id, projectiles, MAX_PROJECTILES, ships, SHIP_COUNT, dt);
            b2World_Step(world_id, dt, 4);
        } else {
            editor_update(&editors[active_ship], editor_center, editor_cell_px);
        }

        BeginDrawing();
        ClearBackground((Color){18, 22, 28, 255});

        if (mode == MODE_FLIGHT) {
            render_flight_scene(ships, SHIP_COUNT, active_ship, projectiles, MAX_PROJECTILES);
        } else {
            render_editor_scene(&editors[active_ship], active_ship, editor_center, editor_cell_px);
        }

        EndDrawing();
    }

    b2DestroyWorld(world_id);
    CloseWindow();
    return 0;
}

