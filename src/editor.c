#include "editor.h"
#include <math.h>
#include <string.h>

void editor_init(ShipEditor* ed) {
    *ed = (ShipEditor){0};
    ed->selected_tool = BLOCK_HULL;
    ed->brush_angle = -PI / 2.0f;
}

// Синхронизируем чертеж редактора с реальным состоянием корабля с сервера (учитывая повреждения и собранные ресурсы)
void editor_sync_from_net_ship(ShipEditor* ed, const NetShipState* ship) {
    if (!ship || !ship->connected) return;
    ed->count = 0;
    for (int i = 0; i < ship->block_count && i < MAX_BLOCKS; i++) {
        if (!ship->blocks[i].active) continue;
        NetBlueprintBlock* dst = &ed->blocks[ed->count++];
        dst->gx = ship->blocks[i].gx;
        dst->gy = ship->blocks[i].gy;
        dst->type = ship->blocks[i].type;
        dst->angle = ship->blocks[i].angle;
        dst->max_force = (ship->blocks[i].type == BLOCK_THRUSTER) ? THRUSTER_FORCE : 0.0f;
        dst->stored_count = ship->blocks[i].stored_count;
        memcpy(dst->stored_res, ship->blocks[i].stored_res, STORAGE_CAPACITY);
    }
}

void editor_count_stored_resources(const ShipEditor* ed, int* out_steel, int* out_mech, int* out_fuel) {
    int s = 0, m = 0, f = 0;
    for (int i = 0; i < ed->count; i++) {
        if (ed->blocks[i].type != BLOCK_STORAGE) continue;
        for (int r = 0; r < ed->blocks[i].stored_count; r++) {
            uint8_t rt = ed->blocks[i].stored_res[r];
            if (rt == RES_STEEL) s++;
            else if (rt == RES_MECH) m++;
            else if (rt == RES_FUEL) f++;
        }
    }
    if (out_steel) *out_steel = s;
    if (out_mech) *out_mech = m;
    if (out_fuel) *out_fuel = f;
}

// Забрать 1 единицу нужного ресурса из любого хранилища корабля
static bool consume_one_resource(ShipEditor* ed, ResourceType req) {
    for (int i = 0; i < ed->count; i++) {
        NetBlueprintBlock* b = &ed->blocks[i];
        if (b->type != BLOCK_STORAGE) continue;
        for (int r = 0; r < b->stored_count; r++) {
            if (b->stored_res[r] == req) {
                b->stored_res[r] = b->stored_res[b->stored_count - 1];
                b->stored_res[b->stored_count - 1] = RES_NONE;
                b->stored_count--;
                return true;
            }
        }
    }
    return false;
}

// Вернуть 1 единицу ресурса обратно в любое хранилище (если есть место)
static void refund_one_resource(ShipEditor* ed, ResourceType res) {
    for (int i = 0; i < ed->count; i++) {
        NetBlueprintBlock* b = &ed->blocks[i];
        if (b->type == BLOCK_STORAGE && b->stored_count < STORAGE_CAPACITY) {
            b->stored_res[b->stored_count++] = res;
            return;
        }
    }
}

static void get_block_cost(BlockType t, int* s, int* m, int* f) {
    *s = 0; *m = 0; *f = 0;
    if (t == BLOCK_HULL)          { *s = 2; }
    else if (t == BLOCK_THRUSTER) { *s = 1; *f = 1; }
    else if (t == BLOCK_CANNON)   { *s = 1; *m = 1; *f = 1; }
    else if (t == BLOCK_STORAGE)  { *s = 1; *m = 1; }
}

static bool try_pay_for_block(ShipEditor* ed, BlockType t) {
    int req_s, req_m, req_f;
    get_block_cost(t, &req_s, &req_m, &req_f);

    int have_s, have_m, have_f;
    editor_count_stored_resources(ed, &have_s, &have_m, &have_f);
    if (have_s < req_s || have_m < req_m || have_f < req_f) return false;

    for (int i = 0; i < req_s; i++) consume_one_resource(ed, RES_STEEL);
    for (int i = 0; i < req_m; i++) consume_one_resource(ed, RES_MECH);
    for (int i = 0; i < req_f; i++) consume_one_resource(ed, RES_FUEL);
    return true;
}

static void refund_block_cost(ShipEditor* ed, BlockType t) {
    int req_s, req_m, req_f;
    get_block_cost(t, &req_s, &req_m, &req_f);
    for (int i = 0; i < req_s; i++) refund_one_resource(ed, RES_STEEL);
    for (int i = 0; i < req_m; i++) refund_one_resource(ed, RES_MECH);
    for (int i = 0; i < req_f; i++) refund_one_resource(ed, RES_FUEL);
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
    if (IsKeyPressed(KEY_FOUR))  ed->selected_tool = BLOCK_STORAGE;

    float wheel = GetMouseWheelMove();
    if (wheel != 0.0f) ed->brush_angle += (wheel > 0 ? 15.0f : -15.0f) * DEG2RAD;
    if (IsKeyPressed(KEY_Q)) ed->brush_angle -= 45.0f * DEG2RAD;
    if (IsKeyPressed(KEY_E)) ed->brush_angle += 45.0f * DEG2RAD;

    Vector2 mouse = GetMousePosition();
    int gx = (int)roundf((mouse.x - grid_center_px.x) / cell_size_px);
    int gy = (int)roundf((mouse.y - grid_center_px.y) / cell_size_px);
    if (gx < -GRID_RADIUS || gx > GRID_RADIUS || gy < -GRID_RADIUS || gy > GRID_RADIUS) return;

    int idx = find_block_at(ed, gx, gy);

    // ЛКМ: повернуть существующий двигатель/пушку или построить новый за ресурсы
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (idx >= 0) {
            if (ed->blocks[idx].type == BLOCK_THRUSTER || ed->blocks[idx].type == BLOCK_CANNON) {
                ed->blocks[idx].angle += 45.0f * DEG2RAD;
            }
        } else if (ed->count < MAX_BLOCKS) {
            if (try_pay_for_block(ed, ed->selected_tool)) {
                ed->blocks[ed->count++] = (NetBlueprintBlock){
                    .gx = (int8_t)gx,
                    .gy = (int8_t)gy,
                    .type = (uint8_t)ed->selected_tool,
                    .angle = ed->brush_angle,
                    .max_force = (ed->selected_tool == BLOCK_THRUSTER) ? THRUSTER_FORCE : 0.0f,
                    .stored_count = 0
                };
            }
        }
    }

    // ПКМ: разобрать блок (кроме (0,0) и непустого хранилища) и вернуть ресурсы в хранилище
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && idx >= 0) {
        if (gx != 0 || gy != 0) {
            BlockType removed_type = (BlockType)ed->blocks[idx].type;
            if (removed_type == BLOCK_STORAGE && ed->blocks[idx].stored_count > 0) {
                return; // Сначала нужно освободить ресурсы внутри хранилища
            }
            ed->blocks[idx] = ed->blocks[ed->count - 1];
            ed->count--;
            refund_block_cost(ed, removed_type);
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

