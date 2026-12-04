#include "render.h"
#include <math.h>

static Color get_resource_color(uint8_t res_type) {
    if (res_type == RES_STEEL) return (Color){180, 190, 205, 255};
    if (res_type == RES_MECH) return (Color){230, 130, 40, 255};
    if (res_type == RES_FUEL) return (Color){50, 200, 240, 255};
    return WHITE;
}

static void draw_resource_octagon(Vector2 center_px, uint8_t res_type, float angle_deg, float scale_px) {
    float radius = scale_px / 5.0f;
    Color col = get_resource_color(res_type);
    DrawPoly(center_px, 8, radius, angle_deg, col);
    DrawPolyLinesEx(center_px, 8, radius, angle_deg, 1.5f, BLACK);
}

static void draw_storage_contents(Vector2 block_center_px, const uint8_t* stored_res, uint8_t count,
                                  float time_sec, float scale_px) {
    if (count == 0) return;

    float orbit_radius = scale_px * 0.5f;
    float base_angle = time_sec * (2.0f * PI / 3.0f);
    float step = (2.0f * PI) / (float)count;

    for (uint8_t i = 0; i < count; i++) {
        float a = base_angle + step * (float)i;
        Vector2 item_pos = {block_center_px.x + cosf(a) * orbit_radius,
                            block_center_px.y + sinf(a) * orbit_radius};
        draw_resource_octagon(item_pos, stored_res[i], a * RAD2DEG, scale_px);
    }
}

static void draw_nozzle_world(Vector2 center_px, Vector2 thrust_dir, float throttle, float scale_px) {
    Vector2 exhaust = {-thrust_dir.x, -thrust_dir.y};
    Vector2 perp = {-exhaust.y, exhaust.x};

    float inner_dist = scale_px * 0.35f;
    float outer_dist = scale_px * 0.68f;
    float w_in = scale_px * 0.14f;
    float w_out = scale_px * 0.26f;

    Vector2 p1 = {center_px.x + exhaust.x * inner_dist - perp.x * w_in,
                  center_px.y + exhaust.y * inner_dist - perp.y * w_in};
    Vector2 p2 = {center_px.x + exhaust.x * inner_dist + perp.x * w_in,
                  center_px.y + exhaust.y * inner_dist + perp.y * w_in};
    Vector2 p3 = {center_px.x + exhaust.x * outer_dist + perp.x * w_out,
                  center_px.y + exhaust.y * outer_dist + perp.y * w_out};
    Vector2 p4 = {center_px.x + exhaust.x * outer_dist - perp.x * w_out,
                  center_px.y + exhaust.y * outer_dist - perp.y * w_out};

    if (throttle > 0.0f) {
        float flicker = (float)GetRandomValue(85, 135) / 100.0f;
        float flame_len = outer_dist + scale_px * 1.15f * throttle * flicker;
        Vector2 tip = {center_px.x + exhaust.x * flame_len, center_px.y + exhaust.y * flame_len};

        Vector2 nozzle_exit = {center_px.x + exhaust.x * outer_dist, center_px.y + exhaust.y * outer_dist};
        DrawCircleV(nozzle_exit, scale_px * 0.55f, Fade(ORANGE, 0.30f));

        DrawTriangle(p4, p3, tip, ORANGE);

        float mid_len = outer_dist + scale_px * 0.70f * throttle * flicker;
        Vector2 mid_tip = {center_px.x + exhaust.x * mid_len, center_px.y + exhaust.y * mid_len};
        DrawTriangle(p4, p3, mid_tip, YELLOW);

        float core_len = outer_dist + scale_px * 0.32f * throttle;
        Vector2 core_tip = {center_px.x + exhaust.x * core_len, center_px.y + exhaust.y * core_len};
        DrawTriangle(p4, p3, core_tip, RAYWHITE);
    }

    DrawTriangle(p1, p4, p3, DARKGRAY);
    DrawTriangle(p1, p3, p2, DARKGRAY);
    DrawLineEx(p1, p4, 1.5f, LIGHTGRAY);
    DrawLineEx(p2, p3, 1.5f, LIGHTGRAY);
    DrawLineEx(p4, p3, 2.0f, GRAY);
}

static void draw_cannon_barrel(Vector2 center_px, Vector2 dir, float cooldown_ratio, float scale_px) {
    Vector2 barrel_end = {center_px.x + dir.x * scale_px * 0.72f, center_px.y + dir.y * scale_px * 0.72f};
    DrawLineEx(center_px, barrel_end, scale_px * 0.22f, BLACK);
    DrawLineEx(center_px, barrel_end, scale_px * 0.14f, LIGHTGRAY);
    DrawCircleV(center_px, scale_px * 0.24f, DARKGRAY);
    DrawCircleV(center_px, scale_px * 0.10f, (cooldown_ratio <= 0.0f) ? GREEN : RED);
}

static Vector2 local_to_world_px(float ship_x, float ship_y, float ship_angle, float lx, float ly) {
    float c = cosf(ship_angle);
    float s = sinf(ship_angle);
    return (Vector2){(ship_x + (lx * c - ly * s)) * PPM, (ship_y + (lx * s + ly * c)) * PPM};
}

static Color get_block_base_color(uint8_t type, bool is_core, bool is_mine) {
    if (type == BLOCK_THRUSTER) return DARKBLUE;
    if (type == BLOCK_CANNON) return MAROON;
    if (type == BLOCK_STORAGE) return (Color){45, 95, 75, 255};
    if (is_core) return is_mine ? GOLD : ORANGE;
    return GRAY;
}
void render_net_flight_scene(const ServerStatePacket* state, bool connected,
                             const uint8_t map_type[WORLD_GRID_H][WORLD_GRID_W],
                             const uint8_t map_hp[WORLD_GRID_H][WORLD_GRID_W]) {
    if (!connected) {
        DrawText("Connecting to server...", 480, 340, 28, YELLOW);
        return;
    }

    Camera2D cam = {0};
    cam.target = (Vector2){state->cam_x * PPM, state->cam_y * PPM};
    cam.offset = (Vector2){640.0f, 360.0f};
    cam.rotation = 0.0f;
    cam.zoom = 1.0f;

    BeginMode2D(cam);

    // 0. Фоновая сетка мира
    int start_x = (int)floorf(state->cam_x - VIEW_RADIUS_X);
    int end_x = (int)ceilf(state->cam_x + VIEW_RADIUS_X);
    int start_y = (int)floorf(state->cam_y - VIEW_RADIUS_Y);
    int end_y = (int)ceilf(state->cam_y + VIEW_RADIUS_Y);

    // 2. Видимые блоки карты из локальной копии
    for (int y = start_y; y <= end_y; y++) {
        for (int x = start_x; x <= end_x; x++) {
            if (x < 0 || x >= WORLD_GRID_W || y < 0 || y >= WORLD_GRID_H) continue;
            uint8_t t = map_type[y][x];
            if (t == WORLD_TILE_EMPTY) continue;

            int px = x * (int)PPM;
            int py = y * (int)PPM;

            if (t == WORLD_TILE_INDESTRUCTIBLE) {
                DrawRectangle(px, py, (int)PPM, (int)PPM, (Color){48, 52, 62, 255});
                DrawRectangleLines(px, py, (int)PPM, (int)PPM, (Color){30, 34, 42, 255});
            } else if (t == WORLD_TILE_HULL) {
                float hp_ratio = (float)map_hp[y][x] / HP_HULL;
                Color c = ColorBrightness((Color){95, 105, 118, 255}, -0.45f * (1.0f - hp_ratio));
                DrawRectangle(px, py, (int)PPM, (int)PPM, c);
                DrawRectangleLines(px, py, (int)PPM, (int)PPM, BLACK);
            }
        }
    }


    // 1. Отрисовка 3 общих ангаров
    for (int h = 0; h < HANGAR_COUNT; h++) {
        const NetHangarInfo* hg = &state->hangars[h];
        Vector2 hpos = {hg->x * PPM, hg->y * PPM};
        float r_px = HANGAR_RADIUS * PPM;
        bool is_docked = (state->docked_hangar_id == h);

        Color zone_col = is_docked ? LIME : SKYBLUE;
        DrawCircleV(hpos, r_px, Fade(zone_col, 0.12f));
        DrawCircleLines((int)hpos.x, (int)hpos.y, r_px, Fade(zone_col, 0.65f));
        DrawText(TextFormat("HANGAR #%d", h + 1), (int)(hpos.x - 42), (int)(hpos.y - r_px - 22), 16,
                 zone_col);
        DrawText(TextFormat("S:%d M:%d F:%d", hg->my_stock.steel, hg->my_stock.mech, hg->my_stock.fuel),
                 (int)(hpos.x - 48), (int)(hpos.y + r_px + 6), 14, LIGHTGRAY);
    }

    // 3. Видимые свободные ресурсы в мире
    for (uint16_t i = 0; i < state->visible_res_count; i++) {
        const NetWorldResource* res = &state->visible_resources[i];
        draw_resource_octagon((Vector2){res->x * PPM, res->y * PPM}, res->type, res->angle * RAD2DEG, PPM);
    }

    // 4. Видимые корабли
    for (int s = 0; s < MAX_PLAYERS; s++) {
        const NetShipState* ship = &state->ships[s];
        if (!ship->connected || !ship->visible) continue;

        float angle_deg = ship->angle * RAD2DEG;
        bool is_mine = (s == state->your_player_id);

        for (int i = 0; i < ship->block_count; i++) {
            const NetBlockState* b = &ship->blocks[i];
            if (!b->active) continue;

            Vector2 pos_px =
                local_to_world_px(ship->pos_x, ship->pos_y, ship->angle, (float)b->gx, (float)b->gy);
            Rectangle rect = {pos_px.x, pos_px.y, PPM, PPM};
            Vector2 origin = {PPM * 0.5f, PPM * 0.5f};

            Color c = get_block_base_color(b->type, (b->gx == 0 && b->gy == 0), is_mine);
            float hp_ratio = (b->max_hp > 0) ? ((float)b->hp / (float)b->max_hp) : 1.0f;
            c = ColorBrightness(c, -0.45f * (1.0f - hp_ratio));
            DrawRectanglePro(rect, origin, angle_deg, c);
        }

        for (int i = 0; i < ship->block_count; i++) {
            const NetBlockState* b = &ship->blocks[i];
            if (!b->active) continue;

            Vector2 pos_px =
                local_to_world_px(ship->pos_x, ship->pos_y, ship->angle, (float)b->gx, (float)b->gy);
            float world_dir_angle = ship->angle + b->angle;
            Vector2 world_dir = {cosf(world_dir_angle), sinf(world_dir_angle)};

            float throttle = (float)b->throttle_u8 / 255.0f;
            float cd_ratio = (float)b->cd_u8 / 255.0f;

            if (b->type == BLOCK_THRUSTER) {
                draw_nozzle_world(pos_px, world_dir, throttle, PPM);
            } else if (b->type == BLOCK_CANNON) {
                draw_cannon_barrel(pos_px, world_dir, cd_ratio, PPM);
            } else if (b->type == BLOCK_STORAGE) {

                if (b->hp < b->max_hp) {
                    float w = PPM * 0.8f;
                    float ratio = (float)b->hp / (float)b->max_hp;
                    DrawRectangle((int)(pos_px.x - w * 0.5f), (int)(pos_px.y - PPM * 0.65f), (int)w, 4,
                                  BLACK);
                    DrawRectangle((int)(pos_px.x - w * 0.5f), (int)(pos_px.y - PPM * 0.65f), (int)(w * ratio),
                                  4, LIME);
                }
            }

            int cx = (int)(ship->com_x * PPM);
            int cy = (int)(ship->com_y * PPM);
            DrawCircle(cx, cy, 4.0f, RED);
            if (is_mine) DrawCircleLines(cx, cy, 12.0f, GREEN);
        }

        // 5. Видимые снаряды
        for (int i = 0; i < MAX_PROJECTILES; i++) {
            const NetProjectileState* pr = &state->projectiles[i];
            if (!pr->active) continue;
            Vector2 p_px = {pr->x * PPM, pr->y * PPM};
            Vector2 tail_px = {(pr->x - pr->vx * 0.03f) * PPM, (pr->y - pr->vy * 0.03f) * PPM};
            DrawLineEx(tail_px, p_px, 4.0f, ORANGE);
            DrawCircleV(p_px, 3.5f, YELLOW);
        }

        EndMode2D();

        // Подсчет ресурсов в трюме корабля для HUD
        int s_cnt = 0, m_cnt = 0, f_cnt = 0;
        const NetShipState* my_ship = &state->ships[state->your_player_id];
        for (int i = 0; i < my_ship->block_count; i++) {
            if (!my_ship->blocks[i].active || my_ship->blocks[i].type != BLOCK_STORAGE) continue;
            for (int r = 0; r < my_ship->blocks[i].stored_count; r++) {
                uint8_t rt = my_ship->blocks[i].stored_res[r];
                if (rt == RES_STEEL)
                    s_cnt++;
                else if (rt == RES_MECH)
                    m_cnt++;
                else if (rt == RES_FUEL)
                    f_cnt++;
            }
        }

        DrawText(TextFormat("[Player #%d] Cargo -> S:%d M:%d F:%d | Next +1 Res: "
                            "%.0fs | [R] Scuttle & Respawn",
                            state->your_player_id + 1, s_cnt, m_cnt, f_cnt, state->next_income_sec),
                 20, 20, 19, RAYWHITE);

        if (state->docked_hangar_id >= 0) {
            DrawText(TextFormat("DOCKED AT HANGAR #%d — PRESS [TAB] TO UNLOAD "
                                "CARGO & EDIT SHIP",
                                state->docked_hangar_id + 1),
                     310, 670, 20, LIME);
        } else {
            DrawText("Fly into a HANGAR zone to edit ship", 470, 670, 18, GRAY);
        }
    }
}

void render_editor_scene(const ShipEditor* ed, Vector2 grid_center_px, float cell_size_px) {
    float time_now = (float)GetTime();

    for (int y = -GRID_RADIUS; y <= GRID_RADIUS; y++) {
        for (int x = -GRID_RADIUS; x <= GRID_RADIUS; x++) {
            int px = (int)(grid_center_px.x + x * cell_size_px - cell_size_px * 0.5f);
            int py = (int)(grid_center_px.y + y * cell_size_px - cell_size_px * 0.5f);
            DrawRectangleLines(px, py, (int)cell_size_px, (int)cell_size_px, (Color){45, 55, 70, 255});
        }
    }

    for (int i = 0; i < ed->count; i++) {
        const NetBlueprintBlock* b = &ed->blocks[i];
        float cx = grid_center_px.x + b->gx * cell_size_px;
        float cy = grid_center_px.y + b->gy * cell_size_px;

        Color c = get_block_base_color(b->type, (b->gx == 0 && b->gy == 0), true);
        DrawRectangle((int)(cx - cell_size_px * 0.5f + 1), (int)(cy - cell_size_px * 0.5f + 1),
                      (int)cell_size_px - 2, (int)cell_size_px - 2, c);

        Vector2 dir = {cosf(b->angle), sinf(b->angle)};
        if (b->type == BLOCK_THRUSTER) {
            draw_nozzle_world((Vector2){cx, cy}, dir, 0.0f, cell_size_px);
            DrawLineEx((Vector2){cx, cy},
                       (Vector2){cx + dir.x * cell_size_px * 0.6f, cy + dir.y * cell_size_px * 0.6f}, 2.0f,
                       GREEN);
        } else if (b->type == BLOCK_CANNON) {
            draw_cannon_barrel((Vector2){cx, cy}, dir, 0.0f, cell_size_px);
        } else if (b->type == BLOCK_STORAGE) {
            DrawCircleLines((int)cx, (int)cy, cell_size_px * 0.5f, Fade(LIME, 0.45f));
            draw_storage_contents((Vector2){cx, cy}, b->stored_res, b->stored_count, time_now, cell_size_px);
        }
    }

    Vector2 mouse = GetMousePosition();
    int gx = (int)roundf((mouse.x - grid_center_px.x) / cell_size_px);
    int gy = (int)roundf((mouse.y - grid_center_px.y) / cell_size_px);
    if (gx >= -GRID_RADIUS && gx <= GRID_RADIUS && gy >= -GRID_RADIUS && gy <= GRID_RADIUS) {
        float cx = grid_center_px.x + gx * cell_size_px;
        float cy = grid_center_px.y + gy * cell_size_px;
        DrawRectangleLinesEx(
            (Rectangle){cx - cell_size_px * 0.5f, cy - cell_size_px * 0.5f, cell_size_px, cell_size_px}, 2.0f,
            YELLOW);

        Vector2 dir = {cosf(ed->brush_angle), sinf(ed->brush_angle)};
        if (ed->selected_tool == BLOCK_THRUSTER)
            draw_nozzle_world((Vector2){cx, cy}, dir, 0.0f, cell_size_px);
        else if (ed->selected_tool == BLOCK_CANNON)
            draw_cannon_barrel((Vector2){cx, cy}, dir, 0.0f, cell_size_px);
    }

    Vector2 com = editor_compute_com(ed);
    int com_x = (int)(grid_center_px.x + com.x * cell_size_px);
    int com_y = (int)(grid_center_px.y + com.y * cell_size_px);
    DrawCircle(com_x, com_y, 6.0f, RED);
    DrawCircleLines(com_x, com_y, 10.0f, RED);

    DrawText(TextFormat("HANGAR #%d STORAGE:  Steel: %d  |  Mech: %d  |  Fuel: %d", ed->active_hangar_id + 1,
                        ed->hangar_stock.steel, ed->hangar_stock.mech, ed->hangar_stock.fuel),
             20, 18, 22, GOLD);
    DrawText("[1] Shield (2 Steel)   [2] Thruster (1 Steel, 1 Fuel)   [3] "
             "Cannon (1 Steel, 1 Mech, 1 Fuel)   [4] Storage (1 Steel, 1 Mech)",
             20, 48, 18, SKYBLUE);
    DrawText("LMB - Build / Rotate | RMB - Salvage (Refunds to Hangar) | "
             "Wheel/QE - Angle | TAB - Launch!",
             20, 74, 18, LIGHTGRAY);
}
