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
    return cmd;
}

int main(void) {
    SetRandomSeed((unsigned int)time(NULL));
    InitWindow(1280, 720, "MomentumC - Ship Editor & Flight");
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

    ShipEditor editor;
    editor_init(&editor);

    Ship ship = {0};
    b2Vec2 spawn_pos = {20.0f, 10.0f};
    ship_build_from_blueprint(world_id, &ship, editor.blocks, editor.count, spawn_pos);

    GameMode mode = MODE_FLIGHT;
    Vector2 editor_center = {640.0f, 380.0f};
    float editor_cell_px = 44.0f;

    while (!WindowShouldClose()) {
        // Переключение между полетом и редактором
        if (IsKeyPressed(KEY_TAB)) {
            if (mode == MODE_FLIGHT) {
                mode = MODE_EDITOR;
            } else {
                ship_build_from_blueprint(world_id, &ship, editor.blocks, editor.count, spawn_pos);
                mode = MODE_FLIGHT;
            }
        }

        if (mode == MODE_FLIGHT) {
            if (IsKeyPressed(KEY_R)) {
                ship_generate_random_blueprint(editor.blocks, &editor.count, 15, 8);
                ship_build_from_blueprint(world_id, &ship, editor.blocks, editor.count, spawn_pos);
            }
            if (IsKeyPressed(KEY_X)) {
                ship_remove_random_thruster(&ship);
            }

            ShipCommand cmd = get_player_command();
            ship_execute_command(&ship, cmd);
            ship_apply_thrust(&ship);
            b2World_Step(world_id, 1.0f / 60.0f, 4);
        } else {
            editor_update(&editor, editor_center, editor_cell_px);
        }

        BeginDrawing();
        ClearBackground((Color){18, 22, 28, 255});

        if (mode == MODE_FLIGHT) {
            render_flight_scene(&ship);
        } else {
            render_editor_scene(&editor, editor_center, editor_cell_px);
        }

        EndDrawing();
    }

    b2DestroyWorld(world_id);
    CloseWindow();
    return 0;
}

