#include "editor.h"
#include <math.h>

static void generate_random_bp(ShipEditor* ed) {
    int coords[MAX_BLOCKS][2];
    coords[0][0] = 0;
    coords[0][1] = 0;
    int placed = 1;
    const int total = 15;

    const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    while (placed < total && placed < MAX_BLOCKS) {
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

    uint8_t types[MAX_BLOCKS];
    for (int i = 0; i < placed; i++) types[i] = BLOCK_HULL;

    int t = 0;
    while (t < 7 && t < placed - 1) {
        int idx = GetRandomValue(1, placed - 1);
        if (types[idx] == BLOCK_HULL) { types[idx] = BLOCK_THRUSTER; t++; }
    }
    int c = 0;
    while (c < 2 && (t + c) < placed - 1) {
        int idx = GetRandomValue(1, placed - 1);
        if (types[idx] == BLOCK_HULL) { types[idx] = BLOCK_CANNON; c++; }
    }

    ed->count = placed;
    for (int i = 0; i < placed; i++) {
        ed->blocks[i].gx = (int8_t)coords[i][0];
        ed->blocks[i].gy = (int8_t)coords[i][1];
        ed->blocks[i].type = types[i];
        if (types[i] == BLOCK_THRUSTER) {
            ed->blocks[i].angle = (float)(GetRandomValue(0, 23) * 15) * DEG2RAD;
            ed->blocks[i].max_force = THRUSTER_FORCE;
        } else if (types[i] == BLOCK_CANNON) {
            ed->blocks[i].angle = (float)(GetRandomValue(0, 7) * 45) * DEG2RAD;
            ed->blocks[i].max_force = 0.0f;
        } else {
            ed->blocks[i].angle = 0.0f;
            ed->blocks[i].max_force = 0.0f;
        }
    }
}

void editor_init(ShipEditor* ed) {
    *ed = (ShipEditor){0};
    ed->selected_tool = BLOCK_THRUSTER;
    ed->brush_angle = -PI / 2.0f;
    generate_random_bp(ed);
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
    if (wheel != 0.0f) ed->brush_angle += (wheel > 0 ? 15.0f : -15.0f) * DEG2RAD;
    if (IsKeyPressed(KEY_Q)) ed->brush_angle -= 45.0f * DEG2RAD;
    if (IsKeyPressed(KEY_E)) ed->brush_angle += 45.0f * DEG2RAD;

    if (IsKeyPressed(KEY_R)) generate_random_bp(ed);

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
            ed->blocks[ed->count++] = (NetBlueprintBlock){
                .gx = (int8_t)gx,
                .gy = (int8_t)gy,
                .type = (uint8_t)ed->selected_tool,
                .angle = ed->brush_angle,
                .max_force = (ed->selected_tool == BLOCK_THRUSTER) ? THRUSTER_FORCE : 0.0f
            };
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

