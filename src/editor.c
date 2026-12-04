#include "editor.h"
#include <math.h>
#include <string.h>

void editor_init(ShipEditor* ed) {
    *ed = (ShipEditor){0};
    ed->active_hangar_id = -1;
    ed->selected_tool = BLOCK_HULL;
    ed->brush_angle = -PI / 2.0f;
}

// Вход в ангар: копируем блоки корабля и ВЫГРУЖАЕМ все ресурсы из корабельных
// хранилищ на склад ангара
void editor_enter_hangar(ShipEditor* ed, int hangar_id, HangarStock stock, const NetShipState* ship) {
    ed->active_hangar_id = hangar_id;
    ed->hangar_stock = stock;
    ed->count = 0;

    if (!ship || !ship->connected) return;

    for (int i = 0; i < ship->block_count && i < MAX_BLOCKS; i++) {
        if (!ship->blocks[i].active) continue;

        // Выгружаем содержимое корабельного хранилища на склад ангара
        if (ship->blocks[i].type == BLOCK_STORAGE) {
            for (int r = 0; r < ship->blocks[i].stored_count; r++) {
                uint8_t rt = ship->blocks[i].stored_res[r];
                if (rt == RES_STEEL)
                    ed->hangar_stock.steel++;
                else if (rt == RES_MECH)
                    ed->hangar_stock.mech++;
                else if (rt == RES_FUEL)
                    ed->hangar_stock.fuel++;
            }
        }

        NetBlueprintBlock* dst = &ed->blocks[ed->count++];
        dst->gx = ship->blocks[i].gx;
        dst->gy = ship->blocks[i].gy;
        dst->type = ship->blocks[i].type;
        dst->angle = ship->blocks[i].angle;
        dst->max_force = (ship->blocks[i].type == BLOCK_THRUSTER) ? THRUSTER_FORCE : 0.0f;
        dst->stored_count = 0; // На корабле трюм теперь пуст, всё на складе ангара
        memset(dst->stored_res, 0, STORAGE_CAPACITY);
    }
}

static void get_block_cost(BlockType t, int* s, int* m, int* f) {
    *s = 0;
    *m = 0;
    *f = 0;
    if (t == BLOCK_HULL) {
        *s = 2;
    } else if (t == BLOCK_THRUSTER) {
        *s = 1;
        *f = 1;
    } else if (t == BLOCK_CANNON) {
        *s = 1;
        *m = 1;
        *f = 1;
    } else if (t == BLOCK_STORAGE) {
        *s = 1;
        *m = 1;
    }
}

static bool try_pay_from_hangar(ShipEditor* ed, BlockType t) {
    int req_s, req_m, req_f;
    get_block_cost(t, &req_s, &req_m, &req_f);

    if (ed->hangar_stock.steel < req_s || ed->hangar_stock.mech < req_m || ed->hangar_stock.fuel < req_f) {
        return false;
    }

    ed->hangar_stock.steel -= (int16_t)req_s;
    ed->hangar_stock.mech -= (int16_t)req_m;
    ed->hangar_stock.fuel -= (int16_t)req_f;
    return true;
}

static void refund_to_hangar(ShipEditor* ed, BlockType t) {
    int req_s, req_m, req_f;
    get_block_cost(t, &req_s, &req_m, &req_f);

    ed->hangar_stock.steel += (int16_t)req_s;
    ed->hangar_stock.mech += (int16_t)req_m;
    ed->hangar_stock.fuel += (int16_t)req_f;
}

static int find_block_at(const ShipEditor* ed, int gx, int gy) {
    for (int i = 0; i < ed->count; i++) {
        if (ed->blocks[i].gx == gx && ed->blocks[i].gy == gy) return i;
    }
    return -1;
}

void editor_update(ShipEditor* ed, Vector2 grid_center_px, float cell_size_px) {
    if (IsKeyPressed(KEY_ONE)) ed->selected_tool = BLOCK_HULL;
    if (IsKeyPressed(KEY_TWO)) ed->selected_tool = BLOCK_THRUSTER;
    if (IsKeyPressed(KEY_THREE)) ed->selected_tool = BLOCK_CANNON;
    if (IsKeyPressed(KEY_FOUR)) ed->selected_tool = BLOCK_STORAGE;

    float wheel = GetMouseWheelMove();
    if (wheel != 0.0f) ed->brush_angle += (wheel > 0 ? 15.0f : -15.0f) * DEG2RAD;
    if (IsKeyPressed(KEY_Q)) ed->brush_angle -= 45.0f * DEG2RAD;
    if (IsKeyPressed(KEY_E)) ed->brush_angle += 45.0f * DEG2RAD;

    Vector2 mouse = GetMousePosition();
    int gx = (int)roundf((mouse.x - grid_center_px.x) / cell_size_px);
    int gy = (int)roundf((mouse.y - grid_center_px.y) / cell_size_px);
    if (gx < -GRID_RADIUS || gx > GRID_RADIUS || gy < -GRID_RADIUS || gy > GRID_RADIUS) return;

    int idx = find_block_at(ed, gx, gy);

    // ЛКМ: повернуть блок или построить за счет склада ангара
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (idx >= 0) {
            if (ed->blocks[idx].type == BLOCK_THRUSTER || ed->blocks[idx].type == BLOCK_CANNON) {
                ed->blocks[idx].angle += 45.0f * DEG2RAD;
            }
        } else if (ed->count < MAX_BLOCKS) {
            if (try_pay_from_hangar(ed, ed->selected_tool)) {
                ed->blocks[ed->count++] = (NetBlueprintBlock){
                    .gx = (int8_t)gx,
                    .gy = (int8_t)gy,
                    .type = (uint8_t)ed->selected_tool,
                    .angle = ed->brush_angle,
                    .max_force = (ed->selected_tool == BLOCK_THRUSTER) ? THRUSTER_FORCE : 0.0f,
                    .stored_count = 0};
            }
        }
    }

    // ПКМ: разобрать блок и вернуть ресурсы на склад ангара
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && idx >= 0) {
        if (gx != 0 || gy != 0) {
            BlockType removed_type = (BlockType)ed->blocks[idx].type;
            ed->blocks[idx] = ed->blocks[ed->count - 1];
            ed->count--;
            refund_to_hangar(ed, removed_type);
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
