#include "editor.h"
#include <math.h>

void editor_init(ShipEditor* ed, int thrusters, int cannons) {
    *ed = (ShipEditor){0};
    ed->selected_tool = BLOCK_THRUSTER;
    ed->brush_angle = -PI / 2.0f;
    ship_generate_random_blueprint(ed->blocks, &ed->count, 15, thrusters, cannons);
}

static int find_block_at(const ShipEditor* ed, int gx, int gy) {
    for (int i = 0; i < ed->count; i++) {
        if (ed->blocks[i].gx == gx && ed->blocks[i].gy == gy) return i;
    }
    return -1;
}

void editor_update(ShipEditor* ed, Vector2 grid_center_px, float cell_size_px) {
    if (IsKeyPressed(KEY_ONE))   ed->selected_tool = BLOCK_HULL;
    if (IsKeyPressed(KEY_TWO))   ed->selected_tool = BLOCK_THRUSTER;
    if (IsKeyPressed(KEY_THREE)) ed->selected_tool = BLOCK_CANNON;

    float wheel = GetMouseWheelMove();
    if (wheel != 0.0f) {
        ed->brush_angle += (wheel > 0 ? 15.0f : -15.0f) * DEG2RAD;
    }
    if (IsKeyPressed(KEY_Q)) ed->brush_angle -= 45.0f * DEG2RAD;
    if (IsKeyPressed(KEY_E)) ed->brush_angle += 45.0f * DEG2RAD;

    if (IsKeyPressed(KEY_R)) {
        ship_generate_random_blueprint(ed->blocks, &ed->count, 15, 7, 2);
    }

    Vector2 mouse = GetMousePosition();
    int gx = (int)roundf((mouse.x - grid_center_px.x) / cell_size_px);
    int gy = (int)roundf((mouse.y - grid_center_px.y) / cell_size_px);

    if (gx < -GRID_RADIUS || gx > GRID_RADIUS || gy < -GRID_RADIUS || gy > GRID_RADIUS) return;

    int idx = find_block_at(ed, gx, gy);

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (idx >= 0) {
            if (ed->blocks[idx].type == BLOCK_THRUSTER || ed->blocks[idx].type == BLOCK_CANNON) {
                ed->blocks[idx].angle += 45.0f * DEG2RAD;
            }
        } else if (ed->count < MAX_BLOCKS) {
            BlueprintBlock nb = {
                .gx = gx,
                .gy = gy,
                .type = ed->selected_tool,
                .angle = ed->brush_angle,
                .max_force = (ed->selected_tool == BLOCK_THRUSTER) ? 45.0f : 0.0f
            };
            ed->blocks[ed->count++] = nb;
        }
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && idx >= 0) {
        if (gx != 0 || gy != 0) {
            ed->blocks[idx] = ed->blocks[ed->count - 1];
            ed->count--;
        }
    }
}

Vector2 editor_compute_com(const ShipEditor* ed) {
    if (ed->count == 0) return (Vector2){0, 0};
    float sx = 0.0f, sy = 0.0f;
    for (int i = 0; i < ed->count; i++) {
        sx += (float)ed->blocks[i].gx;
        sy += (float)ed->blocks[i].gy;
    }
    return (Vector2){sx / (float)ed->count, sy / (float)ed->count};
}

