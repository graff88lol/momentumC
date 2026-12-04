#include "render.h"
#include <math.h>

static void draw_nozzle_world(Vector2 center_px, Vector2 thrust_dir, float throttle, float scale_px) {
    Vector2 exhaust = {-thrust_dir.x, -thrust_dir.y};
    Vector2 perp = {-exhaust.y, exhaust.x};

    float inner_dist = scale_px * 0.35f;
    float outer_dist = scale_px * 0.68f;
    float w_in = scale_px * 0.14f;
    float w_out = scale_px * 0.26f;

    Vector2 p1 = {center_px.x + exhaust.x * inner_dist - perp.x * w_in,  center_px.y + exhaust.y * inner_dist - perp.y * w_in};
    Vector2 p2 = {center_px.x + exhaust.x * inner_dist + perp.x * w_in,  center_px.y + exhaust.y * inner_dist + perp.y * w_in};
    Vector2 p3 = {center_px.x + exhaust.x * outer_dist + perp.x * w_out, center_px.y + exhaust.y * outer_dist + perp.y * w_out};
    Vector2 p4 = {center_px.x + exhaust.x * outer_dist - perp.x * w_out, center_px.y + exhaust.y * outer_dist - perp.y * w_out};

    if (throttle > 0.0f) {
        float flicker = (float)GetRandomValue(85, 135) / 100.0f;
        float flame_len = outer_dist + scale_px * 1.15f * throttle * flicker;
        Vector2 tip = {center_px.x + exhaust.x * flame_len, center_px.y + exhaust.y * flame_len};

        Vector2 nozzle_exit = {center_px.x + exhaust.x * outer_dist, center_px.y + exhaust.y * outer_dist};
        DrawCircleGradient(nozzle_exit, scale_px * 0.65f, Fade(ORANGE, 0.45f), BLANK);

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
    return (Vector2){
        (ship_x + (lx * c - ly * s)) * PPM,
        (ship_y + (lx * s + ly * c)) * PPM
    };
}

void render_net_flight_scene(const ServerStatePacket* state, bool connected) {
    // Стены арены со всех 4 сторон (толщина 1 метр = 32 px)
    Color wall_col = (Color){40, 50, 62, 255};
    DrawRectangle(0, 0, 1280, 32, wall_col);           // Потолок
    DrawRectangle(0, 720 - 32, 1280, 32, wall_col);    // Пол
    DrawRectangle(0, 0, 32, 720, wall_col);            // Левая стена
    DrawRectangle(1280 - 32, 0, 32, 720, wall_col);    // Правая стена

    if (!connected) {
        DrawText("Connecting to server...", 480, 340, 28, YELLOW);
        return;
    }

    for (int s = 0; s < MAX_PLAYERS; s++) {
        const NetShipState* ship = &state->ships[s];
        if (!ship->connected) continue;

        float angle_deg = ship->angle * RAD2DEG;

        // 1. Блоки
        for (int i = 0; i < ship->block_count; i++) {
            const NetBlockState* b = &ship->blocks[i];
            if (!b->active) continue;

            Vector2 pos_px = local_to_world_px(ship->pos_x, ship->pos_y, ship->angle, (float)b->gx, (float)b->gy);
            Rectangle rect = {pos_px.x, pos_px.y, PPM, PPM};
            Vector2 origin = {PPM * 0.5f, PPM * 0.5f};

            Color c = GRAY;
            if (b->type == BLOCK_THRUSTER) c = DARKBLUE;
            else if (b->type == BLOCK_CANNON) c = MAROON;
            else if (b->gx == 0 && b->gy == 0) c = (s == state->your_player_id) ? GOLD : ORANGE;

            float hp_ratio = (b->max_hp > 0.0f) ? (b->hp / b->max_hp) : 1.0f;
            c = ColorBrightness(c, -0.45f * (1.0f - hp_ratio));
            DrawRectanglePro(rect, origin, angle_deg, c);
        }

        // 2. Сопла, пушки и полоски ХП
        for (int i = 0; i < ship->block_count; i++) {
            const NetBlockState* b = &ship->blocks[i];
            if (!b->active) continue;

            Vector2 pos_px = local_to_world_px(ship->pos_x, ship->pos_y, ship->angle, (float)b->gx, (float)b->gy);
            float world_dir_angle = ship->angle + b->angle;
            Vector2 world_dir = {cosf(world_dir_angle), sinf(world_dir_angle)};

            if (b->type == BLOCK_THRUSTER) {
                draw_nozzle_world(pos_px, world_dir, b->throttle, PPM);
            } else if (b->type == BLOCK_CANNON) {
                draw_cannon_barrel(pos_px, world_dir, b->cooldown_ratio, PPM);
            }

            if (b->hp < b->max_hp) {
                float w = PPM * 0.8f;
                float ratio = b->hp / b->max_hp;
                DrawRectangle((int)(pos_px.x - w * 0.5f), (int)(pos_px.y - PPM * 0.65f), (int)w, 4, BLACK);
                DrawRectangle((int)(pos_px.x - w * 0.5f), (int)(pos_px.y - PPM * 0.65f), (int)(w * ratio), 4, LIME);
            }
        }

        // 3. ЦТ и кольцо вашего игрока
        int cx = (int)(ship->com_x * PPM);
        int cy = (int)(ship->com_y * PPM);
        DrawCircle(cx, cy, 4.0f, RED);
        if (s == state->your_player_id) {
            DrawCircleLines(cx, cy, 12.0f, GREEN);
        }
    }

    // 4. Снаряды
    for (int i = 0; i < MAX_PROJECTILES; i++) {
        const NetProjectileState* pr = &state->projectiles[i];
        if (!pr->active) continue;
        Vector2 p_px = {pr->x * PPM, pr->y * PPM};
        Vector2 tail_px = {(pr->x - pr->vx * 0.03f) * PPM, (pr->y - pr->vy * 0.03f) * PPM};
        DrawLineEx(tail_px, p_px, 4.0f, ORANGE);
        DrawCircleV(p_px, 3.5f, YELLOW);
    }

    DrawText(TextFormat("[ONLINE - You are Player #%d] WASD - Thrust | QE - Rotate | SPACE - Fire | TAB - Ship Editor",
             state->your_player_id + 1), 42, 38, 19, RAYWHITE);
}

void render_editor_scene(const ShipEditor* ed, Vector2 grid_center_px, float cell_size_px) {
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

        Color c = GRAY;
        if (b->type == BLOCK_THRUSTER) c = DARKBLUE;
        else if (b->type == BLOCK_CANNON) c = MAROON;
        else if (b->gx == 0 && b->gy == 0) c = GOLD;

        DrawRectangle((int)(cx - cell_size_px * 0.5f + 1), (int)(cy - cell_size_px * 0.5f + 1),
                      (int)cell_size_px - 2, (int)cell_size_px - 2, c);

        Vector2 dir = {cosf(b->angle), sinf(b->angle)};
        if (b->type == BLOCK_THRUSTER) {
            draw_nozzle_world((Vector2){cx, cy}, dir, 0.0f, cell_size_px);
            DrawLineEx((Vector2){cx, cy}, (Vector2){cx + dir.x * cell_size_px * 0.6f, cy + dir.y * cell_size_px * 0.6f}, 2.0f, GREEN);
        } else if (b->type == BLOCK_CANNON) {
            draw_cannon_barrel((Vector2){cx, cy}, dir, 0.0f, cell_size_px);
        }
    }

    Vector2 mouse = GetMousePosition();
    int gx = (int)roundf((mouse.x - grid_center_px.x) / cell_size_px);
    int gy = (int)roundf((mouse.y - grid_center_px.y) / cell_size_px);
    if (gx >= -GRID_RADIUS && gx <= GRID_RADIUS && gy >= -GRID_RADIUS && gy <= GRID_RADIUS) {
        float cx = grid_center_px.x + gx * cell_size_px;
        float cy = grid_center_px.y + gy * cell_size_px;
        DrawRectangleLinesEx((Rectangle){cx - cell_size_px * 0.5f, cy - cell_size_px * 0.5f, cell_size_px, cell_size_px}, 2.0f, YELLOW);

        Vector2 dir = {cosf(ed->brush_angle), sinf(ed->brush_angle)};
        if (ed->selected_tool == BLOCK_THRUSTER) draw_nozzle_world((Vector2){cx, cy}, dir, 0.0f, cell_size_px);
        else if (ed->selected_tool == BLOCK_CANNON) draw_cannon_barrel((Vector2){cx, cy}, dir, 0.0f, cell_size_px);
    }

    Vector2 com = editor_compute_com(ed);
    int com_x = (int)(grid_center_px.x + com.x * cell_size_px);
    int com_y = (int)(grid_center_px.y + com.y * cell_size_px);
    DrawCircle(com_x, com_y, 6.0f, RED);
    DrawCircleLines(com_x, com_y, 10.0f, RED);

    const char* tool_name = (ed->selected_tool == BLOCK_HULL) ? "HULL (40 HP)" :
                            (ed->selected_tool == BLOCK_THRUSTER) ? "THRUSTER (15 HP)" : "CANNON (40 HP, 10 DMG)";
    DrawText("[EDITOR] LMB - Place / Rotate | RMB - Delete | Wheel / QE - Brush Angle", 20, 20, 20, RAYWHITE);
    DrawText(TextFormat("Tool: [1] Hull  [2] Thruster  [3] Cannon -> %s | R - Random | TAB - Deploy to Server!", tool_name), 20, 48, 20, SKYBLUE);
}

