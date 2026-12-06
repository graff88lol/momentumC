#include "render.h"
#include <math.h>

#define MAX_PARTICLES 256

typedef struct {
    bool active;
    Vector2 pos_m;
    Vector2 vel_m;
    float life;
    float max_life;
    float size_px;
    Color color;
} VisualParticle;

static VisualParticle g_particles[MAX_PARTICLES];
static float g_prev_sim_time = -1.0f;

static void spawn_particle(Vector2 pos_m, Vector2 vel_m, float life, float size_px, Color col) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (!g_particles[i].active) {
            g_particles[i] = (VisualParticle){true, pos_m, vel_m, life, life, size_px, col};
            return;
        }
    }
}

static void update_and_draw_particles(float dt) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        VisualParticle* p = &g_particles[i];
        if (!p->active) continue;

        p->life -= dt;
        if (p->life <= 0.0f) {
            p->active = false;
            continue;
        }

        p->pos_m.x += p->vel_m.x * dt;
        p->pos_m.y += p->vel_m.y * dt;
        p->vel_m.x *= 0.96f;
        p->vel_m.y *= 0.96f;

        float alpha = p->life / p->max_life;
        float radius = p->size_px * (0.4f + 0.6f * alpha);
        DrawCircleV((Vector2){p->pos_m.x * PPM, p->pos_m.y * PPM}, radius, Fade(p->color, alpha));
    }
}

static Color get_resource_color(uint8_t res_type) {
    if (res_type == RES_STEEL) return (Color){180, 190, 205, 255};
    if (res_type == RES_MECH)  return (Color){230, 130, 40, 255};
    if (res_type == RES_FUEL)  return (Color){50, 200, 240, 255};
    return WHITE;
}

static void draw_resource_octagon(Vector2 center_px, uint8_t res_type, float angle_deg, float scale_px) {
    float radius = scale_px / 5.0f;
    Color col = get_resource_color(res_type);
    DrawPoly(center_px, 8, radius, angle_deg, col);
    DrawPolyLinesEx(center_px, 8, radius, angle_deg, 1.5f, BLACK);
}

static void draw_storage_contents(Vector2 block_center_px, const uint8_t* stored_res, uint8_t count, float time_sec, float scale_px) {
    if (count == 0) return;

    float orbit_radius = scale_px * 0.5f;
    float base_angle = time_sec * (2.0f * PI / 3.0f);
    float step = (2.0f * PI) / (float)count;

    for (uint8_t i = 0; i < count; i++) {
        float a = base_angle + step * (float)i;
        Vector2 item_pos = {
            block_center_px.x + cosf(a) * orbit_radius,
            block_center_px.y + sinf(a) * orbit_radius
        };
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

    Vector2 p1 = {center_px.x + exhaust.x * inner_dist - perp.x * w_in,  center_px.y + exhaust.y * inner_dist - perp.y * w_in};
    Vector2 p2 = {center_px.x + exhaust.x * inner_dist + perp.x * w_in,  center_px.y + exhaust.y * inner_dist + perp.y * w_in};
    Vector2 p3 = {center_px.x + exhaust.x * outer_dist + perp.x * w_out, center_px.y + exhaust.y * outer_dist + perp.y * w_out};
    Vector2 p4 = {center_px.x + exhaust.x * outer_dist - perp.x * w_out, center_px.y + exhaust.y * outer_dist - perp.y * w_out};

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
    return (Vector2){
        (ship_x + (lx * c - ly * s)) * PPM,
        (ship_y + (lx * s + ly * c)) * PPM
    };
}

// Рисует текст и сразу после него иконку ресурса; возвращает конечную X-координату
static int draw_text_with_res_icon(const char* text, int x, int y, int font_size, Color text_col, uint8_t res_type) {
    DrawText(text, x, y, font_size, text_col);
    int w = MeasureText(text, font_size);
    float icon_scale = (float)font_size * 1.9f;
    Vector2 icon_center = {(float)(x + w) + icon_scale * 0.25f + 3.0f, (float)y + (float)font_size * 0.48f};
    draw_resource_octagon(icon_center, res_type, 22.5f, icon_scale);
    return (int)(icon_center.x + icon_scale * 0.25f + 6.0f);
}

static Color get_block_base_color(uint8_t type, bool is_core, bool is_mine) {
    if (type == BLOCK_THRUSTER) return DARKBLUE;
    if (type == BLOCK_CANNON)   return MAROON;
    if (type == BLOCK_STORAGE)  return (Color){45, 95, 75, 255};
    if (type == BLOCK_FUEL_TANK) return (Color){25, 115, 160, 255};
    if (is_core) return is_mine ? GOLD : ORANGE;
    return GRAY;
}

static void draw_offscreen_indicator(Vector2 cam_world_m, Vector2 target_world_m, Color col, const char* label) {
    float dx_px = (target_world_m.x - cam_world_m.x) * PPM;
    float dy_px = (target_world_m.y - cam_world_m.y) * PPM;

    // Если цель уже видна на экране (1280x720) — стрелка не нужна
    if (fabsf(dx_px) <= 610.0f && fabsf(dy_px) <= 330.0f) return;

    float ang = atan2f(dy_px, dx_px);
    float cos_a = cosf(ang);
    float sin_a = sinf(ang);

    // Пересечение луча из центра (640, 360) с прямоугольником с отступом 42px от краев
    float max_x = 640.0f - 42.0f;
    float max_y = 360.0f - 42.0f;
    float tx = (fabsf(cos_a) > 1e-4f) ? (max_x / fabsf(cos_a)) : 1e9f;
    float ty = (fabsf(sin_a) > 1e-4f) ? (max_y / fabsf(sin_a)) : 1e9f;
    float t = (tx < ty) ? tx : ty;

    Vector2 tip = {640.0f + cos_a * t, 360.0f + sin_a * t};
    Vector2 back = {tip.x - cos_a * 16.0f, tip.y - sin_a * 16.0f};
    Vector2 perp = {-sin_a, cos_a};
    Vector2 left = {back.x + perp.x * 9.0f, back.y + perp.y * 9.0f};
    Vector2 right = {back.x - perp.x * 9.0f, back.y - perp.y * 9.0f};

    DrawTriangle(tip, left, right, col);
    DrawTriangleLines(tip, left, right, BLACK);

    float dist_m = hypotf(target_world_m.x - cam_world_m.x, target_world_m.y - cam_world_m.y);
    const char* txt = TextFormat("%s (%.0fm)", label, dist_m);
    int tw = MeasureText(txt, 14);
    Vector2 text_pos = {tip.x - cos_a * 28.0f - tw * 0.5f, tip.y - sin_a * 24.0f - 7.0f};
    DrawText(txt, (int)text_pos.x, (int)text_pos.y, 14, col);
}
void render_sim_flight_scene(const SimWorld* sim, bool connected, uint8_t my_id, float next_income_sec) {
    if (!connected || !sim->players[my_id].connected) {
        DrawText("Connecting to server...", 480, 340, 28, YELLOW);
        return;
    }
    float dt = (g_prev_sim_time >= 0.0f) ? (sim->sim_time - g_prev_sim_time) : (1.0f / 60.0f);
    if (dt < 0.0f || dt > 0.1f) dt = 1.0f / 60.0f;
    g_prev_sim_time = sim->sim_time;

    const SimPlayer* me = &sim->players[my_id];
    b2Vec2 cam_m;
    if (me->in_hangar) {
        cam_m = sim->hangars[me->current_hangar_id].pos;
    } else if (b2Body_IsValid(me->body_id)) {
        cam_m = b2Body_GetWorldCenter(me->body_id);
    } else {
        cam_m = me->spawn_pos;
    }

    Camera2D cam = {0};
    cam.target = (Vector2){cam_m.x * PPM, cam_m.y * PPM};
    cam.offset = (Vector2){640.0f, 360.0f};
    cam.rotation = 0.0f;
    cam.zoom = 1.0f;

    BeginMode2D(cam);

    int start_x = (int)floorf(cam_m.x - VIEW_RADIUS_X);
    int end_x   = (int)ceilf(cam_m.x + VIEW_RADIUS_X);
    int start_y = (int)floorf(cam_m.y - VIEW_RADIUS_Y);
    int end_y   = (int)ceilf(cam_m.y + VIEW_RADIUS_Y);

    for (int y = start_y; y <= end_y; y++) {
        for (int x = start_x; x <= end_x; x++) {
            if (x < 0 || x >= WORLD_GRID_W || y < 0 || y >= WORLD_GRID_H) continue;
            DrawRectangleLines(x * (int)PPM, y * (int)PPM, (int)PPM, (int)PPM, (Color){26, 32, 40, 255});
        }
    }

    int docked_hid = sim_get_docked_hangar(sim, my_id);

    for (int h = 0; h < HANGAR_COUNT; h++) {
        const SimHangar* hg = &sim->hangars[h];
        Vector2 hpos = {hg->pos.x * PPM, hg->pos.y * PPM};
        float r_px = HANGAR_RADIUS * PPM;
        bool is_docked = (docked_hid == h);

        Color zone_col = is_docked ? LIME : SKYBLUE;
        DrawCircleV(hpos, r_px, Fade(zone_col, 0.12f));
        DrawCircleLines((int)hpos.x, (int)hpos.y, r_px, Fade(zone_col, 0.65f));
        DrawText(TextFormat("HANGAR #%d", h + 1), (int)(hpos.x - 42), (int)(hpos.y - r_px - 22), 16, zone_col);
        HangarStock st = sim->hangars[h].player_stocks[my_id];
        int hx = (int)(hpos.x - 68);
        int hy = (int)(hpos.y + r_px + 6);
        hx = draw_text_with_res_icon(TextFormat("S:%d", st.steel), hx, hy, 14, LIGHTGRAY, RES_STEEL);
        hx = draw_text_with_res_icon(TextFormat("M:%d", st.mech),  hx, hy, 14, LIGHTGRAY, RES_MECH);
        draw_text_with_res_icon(TextFormat("F:%d", st.fuel),       hx, hy, 14, LIGHTGRAY, RES_FUEL);
    }

    for (int y = start_y; y <= end_y; y++) {
        for (int x = start_x; x <= end_x; x++) {
            if (x < 0 || x >= WORLD_GRID_W || y < 0 || y >= WORLD_GRID_H) continue;
            const SimWorldTile* t = &sim->world[y][x];
            if (t->type == WORLD_TILE_EMPTY) continue;

            int px = x * (int)PPM;
            int py = y * (int)PPM;
            if (t->type == WORLD_TILE_INDESTRUCTIBLE) {
                DrawRectangle(px, py, (int)PPM, (int)PPM, (Color){48, 52, 62, 255});
                DrawRectangleLines(px, py, (int)PPM, (int)PPM, (Color){30, 34, 42, 255});
            } else if (t->type == WORLD_TILE_HULL) {
                float hp_ratio = t->hp / HP_HULL;
                Color c = ColorBrightness((Color){95, 105, 118, 255}, -0.45f * (1.0f - hp_ratio));
                DrawRectangle(px, py, (int)PPM, (int)PPM, c);
                DrawRectangleLines(px, py, (int)PPM, (int)PPM, BLACK);
            }
        }
    }

    for (int r = 0; r < MAX_WORLD_RESOURCES; r++) {
        if (!sim->resources[r].active || !b2Body_IsValid(sim->resources[r].body_id)) continue;
        b2Vec2 rpos = b2Body_GetPosition(sim->resources[r].body_id);
        float rang = b2Rot_GetAngle(b2Body_GetRotation(sim->resources[r].body_id));
        draw_resource_octagon((Vector2){rpos.x * PPM, rpos.y * PPM}, sim->resources[r].type, rang * RAD2DEG, PPM);
    }

    for (int s = 0; s < MAX_PLAYERS; s++) {
        const SimPlayer* ship = &sim->players[s];
        if (!ship->connected || ship->in_hangar || !b2Body_IsValid(ship->body_id)) continue;

        b2Vec2 spos = b2Body_GetPosition(ship->body_id);
        float sang = b2Rot_GetAngle(b2Body_GetRotation(ship->body_id));
        b2Vec2 scom = b2Body_GetWorldCenter(ship->body_id);
        float angle_deg = sang * RAD2DEG;
        bool is_mine = (s == (int)my_id);

        for (int i = 0; i < ship->block_count; i++) {
            const SimBlock* b = &ship->blocks[i];
            if (!b->active) continue;

            Vector2 pos_px = local_to_world_px(spos.x, spos.y, sang, (float)b->bp.gx, (float)b->bp.gy);
            Rectangle rect = {pos_px.x, pos_px.y, PPM, PPM};
            Vector2 origin = {PPM * 0.5f, PPM * 0.5f};

            Color c = get_block_base_color(b->bp.type, (b->bp.gx == 0 && b->bp.gy == 0), is_mine);
            float hp_ratio = (b->max_hp > 0.0f) ? (b->hp / b->max_hp) : 1.0f;
            c = ColorBrightness(c, -0.45f * (1.0f - hp_ratio));
            DrawRectanglePro(rect, origin, angle_deg, c);
        }

        for (int i = 0; i < ship->block_count; i++) {
            const SimBlock* b = &ship->blocks[i];
            if (!b->active) continue;

            Vector2 pos_px = local_to_world_px(spos.x, spos.y, sang, (float)b->bp.gx, (float)b->bp.gy);
            float world_dir_angle = sang + b->bp.angle;
            Vector2 world_dir = {cosf(world_dir_angle), sinf(world_dir_angle)};


            if (b->bp.type == BLOCK_THRUSTER) {
                draw_nozzle_world(pos_px, world_dir, b->throttle, PPM);
            } else if (b->bp.type == BLOCK_CANNON) {
                draw_cannon_barrel(pos_px, world_dir, b->cooldown / CANNON_COOLDOWN, PPM);
            } else if (b->bp.type == BLOCK_STORAGE) {
                DrawCircleLines((int)pos_px.x, (int)pos_px.y, PPM * 0.5f, Fade(LIME, 0.35f));
                draw_storage_contents(pos_px, b->bp.stored_res, b->bp.stored_count, sim->sim_time, PPM);
            } else if (b->bp.type == BLOCK_FUEL_TANK) {
                float fr = b->fuel / FUEL_TANK_CAPACITY;
                if (fr < 0.0f) fr = 0.0f;
                if (fr > 1.0f) fr = 1.0f;
                DrawCircleLines((int)pos_px.x, (int)pos_px.y, PPM * 0.34f, SKYBLUE);
                if (fr > 0.01f) {
                    DrawCircleV(pos_px, PPM * 0.28f * fr, (Color){60, 215, 255, 255});
                }
            }

            if (b->hp < b->max_hp) {
                float w = PPM * 0.8f;
                float ratio = b->hp / b->max_hp;

    // Дым и искры от поврежденных блоков корабля
    float hp_ratio = b->hp / b->max_hp;
    if (hp_ratio < 0.65f && GetRandomValue(0, 100) < (int)((1.0f - hp_ratio) * 35.0f)) {
        Vector2 wpos = {pos_px.x / PPM, pos_px.y / PPM};
        Vector2 pvel = {(float)GetRandomValue(-12, 12) * 0.1f, (float)GetRandomValue(-25, -8) * 0.1f};
        spawn_particle(wpos, pvel, 0.65f, (float)GetRandomValue(4, 8), (hp_ratio < 0.35f) ? DARKGRAY : GRAY);
        if (hp_ratio < 0.35f && GetRandomValue(0, 100) < 40) {
            Vector2 svel = {(float)GetRandomValue(-35, 35) * 0.1f, (float)GetRandomValue(-35, 35) * 0.1f};
            spawn_particle(wpos, svel, 0.28f, 2.5f, ORANGE);
        }
    }
                DrawRectangle((int)(pos_px.x - w * 0.5f), (int)(pos_px.y - PPM * 0.65f), (int)w, 4, BLACK);
                DrawRectangle((int)(pos_px.x - w * 0.5f), (int)(pos_px.y - PPM * 0.65f), (int)(w * ratio), 4, LIME);
            }
        }

        int cx = (int)(scom.x * PPM);
        int cy = (int)(scom.y * PPM);
        DrawCircle(cx, cy, 4.0f, RED);
        if (is_mine) DrawCircleLines(cx, cy, 12.0f, GREEN);
    }
    for (int i = 0; i < MAX_PROJECTILES; i++) {
        const SimProjectile* pr = &sim->projs[i];
        if (!pr->active) continue;
        Vector2 p_px = {pr->pos.x * PPM, pr->pos.y * PPM};
        Vector2 tail_px = {(pr->pos.x - pr->vel.x * 0.04f) * PPM, (pr->pos.y - pr->vel.y * 0.04f) * PPM};
        DrawLineEx(tail_px, p_px, 5.0f, ORANGE);
        DrawCircleV(p_px, 4.5f, YELLOW);
    }

    for (int i = 0; i < MAX_DEBRIS; i++) {
        const SimDebris* d = &sim->debris[i];
        if (!d->active || !b2Body_IsValid(d->body_id)) continue;

        b2Vec2 dpos = b2Body_GetPosition(d->body_id);
        float dang = b2Rot_GetAngle(b2Body_GetRotation(d->body_id));
        Vector2 pos_px = {dpos.x * PPM, dpos.y * PPM};

        Color c = get_block_base_color(d->bp.type, false, false);
        float hp_ratio = (d->max_hp > 0.0f) ? (d->hp / d->max_hp) : 1.0f;
        c = ColorBrightness(c, -0.55f * (1.0f - hp_ratio));
        DrawRectanglePro((Rectangle){pos_px.x, pos_px.y, PPM, PPM}, (Vector2){PPM * 0.5f, PPM * 0.5f}, dang * RAD2DEG, c);
        DrawRectangleLines((int)(pos_px.x - PPM * 0.5f), (int)(pos_px.y - PPM * 0.5f), (int)PPM, (int)PPM, DARKGRAY);

        // ---> ВСТАВЛЯТЬ СЮДА <---
        // Горящий дым и искры от распадающихся обломков
        if (GetRandomValue(0, 100) < 45) {
            Vector2 pvel = {(float)GetRandomValue(-15, 15) * 0.1f, (float)GetRandomValue(-28, -10) * 0.1f};
            spawn_particle((Vector2){dpos.x, dpos.y}, pvel, 0.55f, 5.5f, (GetRandomValue(0, 1) == 0) ? ORANGE : DARKGRAY);
        }
        if (d->hp <= DEBRIS_DECAY_PER_SEC * 0.05f) {
            // Финальный микро-взрыв при полном распаде обломка
            for (int k = 0; k < 10; k++) {
                Vector2 evel = {(float)GetRandomValue(-50, 50) * 0.1f, (float)GetRandomValue(-50, 50) * 0.1f};
                spawn_particle((Vector2){dpos.x, dpos.y}, evel, 0.40f, 4.5f, (k % 2 == 0) ? YELLOW : RED);
            }
        }
    }
update_and_draw_particles(dt);
    EndMode2D();

    Vector2 cam_v = {cam_m.x, cam_m.y};
    for (int h = 0; h < HANGAR_COUNT; h++) {
        draw_offscreen_indicator(cam_v, (Vector2){sim->hangars[h].pos.x, sim->hangars[h].pos.y},
                                 SKYBLUE, TextFormat("H#%d", h + 1));
    }
    for (int s = 0; s < MAX_PLAYERS; s++) {
        if (s == (int)my_id || !sim->players[s].connected || sim->players[s].in_hangar) continue;
        if (!b2Body_IsValid(sim->players[s].body_id)) continue;
        b2Vec2 epos = b2Body_GetWorldCenter(sim->players[s].body_id);
        draw_offscreen_indicator(cam_v, (Vector2){epos.x, epos.y}, RED, "ENEMY");
    }

    int s_cnt = 0, m_cnt = 0, f_cnt = 0;
    for (int i = 0; i < me->block_count; i++) {
        if (!me->blocks[i].active || me->blocks[i].bp.type != BLOCK_STORAGE) continue;
        for (int r = 0; r < me->blocks[i].bp.stored_count; r++) {
            uint8_t rt = me->blocks[i].bp.stored_res[r];
            if (rt == RES_STEEL) s_cnt++;
            else if (rt == RES_MECH) m_cnt++;
            else if (rt == RES_FUEL) f_cnt++;
        }
    }

    int hud_x = 20;
    const char* prefix = TextFormat("[Player #%d] Cargo -> ", my_id + 1);
    DrawText(prefix, hud_x, 20, 19, RAYWHITE);
    hud_x += MeasureText(prefix, 19);

    hud_x = draw_text_with_res_icon(TextFormat("S:%d", s_cnt), hud_x, 20, 19, RAYWHITE, RES_STEEL);
    hud_x = draw_text_with_res_icon(TextFormat("M:%d", m_cnt), hud_x, 20, 19, RAYWHITE, RES_MECH);
    hud_x = draw_text_with_res_icon(TextFormat("F:%d", f_cnt), hud_x, 20, 19, RAYWHITE, RES_FUEL);

    DrawText(TextFormat(" | Next +1 Res: %.0fs | [R] Scuttle & Respawn", next_income_sec),
             hud_x, 20, 19, RAYWHITE);

    if (docked_hid >= 0) {
        DrawText(TextFormat("DOCKED AT HANGAR #%d — PRESS [TAB] TO UNLOAD CARGO & EDIT SHIP",
                 docked_hid + 1), 310, 670, 20, LIME);
    } else {
        DrawText("Fly into a HANGAR zone to edit ship", 470, 670, 18, GRAY);
    }

    // Поиск центрального ядра (0,0) и расчёт общего состояния корабля
    float core_hp = 0.0f;
    float core_max_hp = HP_HULL;
    int alive_blocks = 0;
    for (int i = 0; i < me->block_count; i++) {
        if (!me->blocks[i].active) continue;
        alive_blocks++;
        if (me->blocks[i].bp.gx == 0 && me->blocks[i].bp.gy == 0) {
            core_hp = me->blocks[i].hp;
            core_max_hp = me->blocks[i].max_hp;
        }
    }

    if (!me->in_hangar) {
        float core_ratio = (core_max_hp > 0.0f) ? (core_hp / core_max_hp) : 0.0f;
        int bar_x = 20, bar_y = 50, bar_w = 220, bar_h = 18;

        DrawRectangle(bar_x, bar_y, bar_w, bar_h, (Color){30, 34, 42, 220});
        Color bar_col = (core_ratio > 0.5f) ? GOLD : ((core_ratio > 0.25f) ? ORANGE : RED);
        DrawRectangle(bar_x + 2, bar_y + 2, (int)((bar_w - 4) * core_ratio), bar_h - 4, bar_col);
        DrawRectangleLines(bar_x, bar_y, bar_w, bar_h, RAYWHITE);
        DrawText(TextFormat("CORE HP: %.0f / %.0f  (Blocks: %d)", core_hp, core_max_hp, alive_blocks),
                 bar_x + bar_w + 12, bar_y + 1, 17, bar_col);

        // Считаем текущее и максимальное топливо во всех живых баках корабля
        float total_fuel = 0.0f;
        float max_fuel = 0.0f;
        for (int i = 0; i < me->block_count; i++) {
            if (me->blocks[i].active && me->blocks[i].bp.type == BLOCK_FUEL_TANK) {
                total_fuel += me->blocks[i].fuel;
                max_fuel += FUEL_TANK_CAPACITY;
            }
        }

        int fbar_y = bar_y + 24;
        float fuel_ratio = (max_fuel > 0.0f) ? (total_fuel / max_fuel) : 0.0f;
        Color fcol = (fuel_ratio > 0.25f) ? (Color){50, 200, 240, 255} : ORANGE;
        if (total_fuel <= 0.1f) fcol = RED;

        DrawRectangle(bar_x, fbar_y, bar_w, bar_h, (Color){30, 34, 42, 220});
        DrawRectangle(bar_x + 2, fbar_y + 2, (int)((bar_w - 4) * fuel_ratio), bar_h - 4, fcol);
        DrawRectangleLines(bar_x, fbar_y, bar_w, bar_h, RAYWHITE);
        DrawText(TextFormat("FUEL: %.0f / %.0f%s", total_fuel, max_fuel,
                 (total_fuel <= 0.1f) ? "  [EMPTY!]" : ""),
                 bar_x + bar_w + 12, fbar_y + 1, 17, fcol);

        // Мигающее предупреждение о критическом состоянии ядра
        if (core_hp <= 0.0f || core_ratio <= 0.30f) {
            bool blink = ((int)(sim->sim_time * 6.0f) % 2) == 0;
            if (blink) {
                const char* warn = (core_hp <= 0.0f)
                    ? "CORE DESTROYED! PRESS [R] TO RESPAWN"
                    : "WARNING: CRITICAL CORE DAMAGE! RETURN TO HANGAR";
                int ww = MeasureText(warn, 22);
                DrawText(warn, 640 - ww / 2, 105, 22, RED);
            }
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
            DrawLineEx((Vector2){cx, cy}, (Vector2){cx + dir.x * cell_size_px * 0.6f, cy + dir.y * cell_size_px * 0.6f}, 2.0f, GREEN);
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
    int ed_x = 20;
    const char* ed_title = TextFormat("HANGAR #%d STORAGE:  ", ed->active_hangar_id + 1);
    DrawText(ed_title, ed_x, 18, 22, GOLD);
    ed_x += MeasureText(ed_title, 22);

    ed_x = draw_text_with_res_icon(TextFormat("Steel: %d", ed->hangar_stock.steel), ed_x, 18, 22, GOLD, RES_STEEL);
    DrawText(" | ", ed_x, 18, 22, GRAY);
    ed_x += MeasureText(" | ", 22);

    ed_x = draw_text_with_res_icon(TextFormat("Mech: %d", ed->hangar_stock.mech), ed_x, 18, 22, GOLD, RES_MECH);
    DrawText(" | ", ed_x, 18, 22, GRAY);
    ed_x += MeasureText(" | ", 22);

    draw_text_with_res_icon(TextFormat("Fuel: %d", ed->hangar_stock.fuel), ed_x, 18, 22, GOLD, RES_FUEL);
    int bx = 20, by = 48;
    bx = draw_text_with_res_icon("[1] Shield: 2", bx, by, 18, SKYBLUE, RES_STEEL);
    DrawText("  ", bx, by, 18, SKYBLUE); bx += 14;

    bx = draw_text_with_res_icon("[2] Thruster: 1", bx, by, 18, SKYBLUE, RES_STEEL);
    bx = draw_text_with_res_icon("1", bx, by, 18, SKYBLUE, RES_FUEL);
    DrawText("  ", bx, by, 18, SKYBLUE); bx += 14;

    bx = draw_text_with_res_icon("[3] Cannon: 1", bx, by, 18, SKYBLUE, RES_STEEL);
    bx = draw_text_with_res_icon("1", bx, by, 18, SKYBLUE, RES_MECH);
    bx = draw_text_with_res_icon("1", bx, by, 18, SKYBLUE, RES_FUEL);
    DrawText("  ", bx, by, 18, SKYBLUE); bx += 14;

    bx = draw_text_with_res_icon("[4] Storage: 1", bx, by, 18, SKYBLUE, RES_STEEL);
    draw_text_with_res_icon("1", bx, by, 18, SKYBLUE, RES_MECH);
    DrawText("LMB - Build / Rotate | RMB - Salvage (Refunds to Hangar) | Wheel/QE - Angle | TAB - Launch!", 20, 74, 18, LIGHTGRAY);

    DrawText("  ", bx, by, 18, SKYBLUE); bx += 14;
    bx = draw_text_with_res_icon("[5] Tank: 1", bx, by, 18, SKYBLUE, RES_STEEL);
    draw_text_with_res_icon("2", bx, by, 18, SKYBLUE, RES_FUEL);
}
