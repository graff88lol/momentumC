#include "raylib.h"
#include "protocol.h"
#include "net.h"
#include "sim.h"
#include "editor.h"
#include "render.h"
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <time.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

typedef enum {
    MODE_FLIGHT,
    MODE_EDITOR
} GameMode;

static UdpSocket g_sock;
static struct sockaddr_in g_srv_addr;
static SimWorld g_sim;
static bool g_sim_ready = false;
static uint8_t g_my_pid = 0;
static float g_next_income_sec = 60.0f;

static ShipEditor g_editor;
static GameMode g_mode = MODE_FLIGHT;
static double g_ignore_hangar_until = 0.0;
static uint8_t g_recv_buf[4096];

static bool g_prev_srv_in_hangar = false;
static bool g_had_first_sync = false;

static void send_blueprint(void) {
    ClientBlueprintPacket pkt = {0};
    pkt.pkt_type = PKT_CLIENT_BLUEPRINT;
    pkt.hangar_id = (uint8_t)g_editor.active_hangar_id;
    pkt.updated_stock = g_editor.hangar_stock;
    pkt.block_count = (uint8_t)g_editor.count;
    memcpy(pkt.blocks, g_editor.blocks, sizeof(NetBlueprintBlock) * g_editor.count);
    net_send_to(&g_sock, &pkt, sizeof(pkt), &g_srv_addr);
}

// Применяем эталонный снимок от сервера к локальной физике (мягкая коррекция без рывков)
static void apply_server_sync(const ServerStatePacket* st) {
    if (!g_sim_ready || g_sim.world_seed != st->world_seed) {
        if (g_sim_ready) sim_destroy(&g_sim);
        sim_init(&g_sim, st->world_seed);
        g_sim_ready = true;
    }

    g_my_pid = st->your_player_id;
    g_next_income_sec = st->next_income_sec;

    for (int h = 0; h < HANGAR_COUNT; h++) {
        g_sim.hangars[h].player_stocks[g_my_pid] = st->my_hangar_stocks[h];
    }

    for (int i = 0; i < MAX_PLAYERS; i++) {
        const NetShipSync* ns = &st->ships[i];
        SimPlayer* sp = &g_sim.players[i];

        if (!ns->connected) {
            if (sp->connected && b2Body_IsValid(sp->body_id)) b2DestroyBody(sp->body_id);
            memset(sp, 0, sizeof(SimPlayer));
            continue;
        }

        sp->connected = true;
        sp->current_hangar_id = ns->current_hangar_id;
        if (i != g_my_pid) {
            sp->last_input = ns->last_input;
        }

        // Если пришла новая ревизия чертежа — собираем блоки (даже если корабль в ангаре)
        // 1. Обновляем чертёж корабля, если пришла новая ревизия от сервера
        if (sp->ship_revision != ns->ship_revision &&
            st->includes_blueprints && st->blueprints[i].revision == ns->ship_revision) {
            sp->spawn_pos = (b2Vec2){ns->pos_x, ns->pos_y};
            sim_build_player_ship(&g_sim, i, sp->spawn_pos, st->blueprints[i].blocks, st->blueprints[i].block_count);
            sp->ship_revision = ns->ship_revision;
            if (ns->in_hangar) {
                sim_enter_hangar(&g_sim, i, ns->current_hangar_id);
            }
        }

        // 2. Если сервер говорит, что игрок в ангаре
        if (ns->in_hangar) {
            if (!sp->in_hangar) {
                sim_enter_hangar(&g_sim, i, ns->current_hangar_id);
            }
            // Открываем редактор ТОЛЬКО при первом входе или при переходе 0 -> 1 со стороны сервера!
            if (i == (int)g_my_pid && sp->ship_revision == ns->ship_revision &&
                (!g_had_first_sync || !g_prev_srv_in_hangar)) {
                editor_enter_hangar(&g_editor, ns->current_hangar_id,
                                    g_sim.hangars[ns->current_hangar_id].player_stocks[g_my_pid],
                                    &g_sim.players[g_my_pid]);
                g_mode = MODE_EDITOR;
                g_prev_srv_in_hangar = true;
                g_had_first_sync = true;
            }
            continue;
        }

        if (i == (int)g_my_pid) {
            g_prev_srv_in_hangar = false;
            g_had_first_sync = true;
        }

        // 3. Если сервер говорит, что игрок в полёте, а локально он ещё в ангаре или без тела
        if ((sp->in_hangar || !b2Body_IsValid(sp->body_id)) &&
            st->includes_blueprints && st->blueprints[i].revision == ns->ship_revision) {
            sp->in_hangar = false;
            sp->spawn_pos = (b2Vec2){ns->pos_x, ns->pos_y};
            sim_build_player_ship(&g_sim, i, sp->spawn_pos, st->blueprints[i].blocks, st->blueprints[i].block_count);
            sp->ship_revision = ns->ship_revision;
        }

        if (!sp->in_hangar && b2Body_IsValid(sp->body_id)) {
            b2Vec2 cur_pos = b2Body_GetPosition(sp->body_id);
            float dist_err = hypotf(ns->pos_x - cur_pos.x, ns->pos_y - cur_pos.y);

            // Если расхождение большое (> 0.6м) — ставим точно, если маленькое — плавно подтягиваем на 25%
            if (dist_err > 0.6f) {
                b2Body_SetTransform(sp->body_id, (b2Vec2){ns->pos_x, ns->pos_y}, b2MakeRot(ns->angle));
            } else if (dist_err > 0.03f) {
                b2Vec2 blended = {cur_pos.x + (ns->pos_x - cur_pos.x) * 0.25f,
                                  cur_pos.y + (ns->pos_y - cur_pos.y) * 0.25f};
                b2Body_SetTransform(sp->body_id, blended, b2MakeRot(ns->angle));
            }
            b2Body_SetLinearVelocity(sp->body_id, (b2Vec2){ns->vel_x, ns->vel_y});
            b2Body_SetAngularVelocity(sp->body_id, ns->ang_vel);

            // Синхронизируем ХП и разрушенные блоки
            // Синхронизируем ХП и разрушенные блоки
            bool any_block_lost = false;
            for (int b = 0; b < sp->block_count && b < MAX_BLOCKS; b++) {
                bool srv_alive = ((ns->active_mask >> b) & 1u) != 0;
                if (sp->blocks[b].active && !srv_alive) {
                    sp->blocks[b].active = false;
                    sp->blocks[b].hp = 0.0f;
                    b2DestroyShape(sp->blocks[b].shape_id, false);
                    any_block_lost = true;
                } else if (sp->blocks[b].active) {
                    sp->blocks[b].hp = (float)ns->block_hp[b];
                }
            }

            if (any_block_lost) {
                sim_detach_disconnected_blocks(&g_sim, sp);
            }
        }
    }
}
static void update_draw_frame(void) {
    struct sockaddr_in from;
    int bytes;
    size_t min_sync_size = offsetof(ServerStatePacket, blueprints);

    while ((bytes = net_recv_from(&g_sock, g_recv_buf, sizeof(g_recv_buf), &from)) > 0) {
        if (g_recv_buf[0] == PKT_SERVER_STATE && (size_t)bytes >= min_sync_size) {
            ServerStatePacket st = {0};
            size_t copy_len = ((size_t)bytes < sizeof(st)) ? (size_t)bytes : sizeof(st);
            memcpy(&st, g_recv_buf, copy_len);
            apply_server_sync(&st);
        }
    }

    Vector2 editor_center = {640.0f, 380.0f};
    float editor_cell_px = 44.0f;


    if (IsKeyPressed(KEY_TAB) && g_sim_ready) {
        int docked = sim_get_docked_hangar(&g_sim, g_my_pid);
        if (g_mode == MODE_FLIGHT && docked >= 0) {
            editor_enter_hangar(&g_editor, docked, g_sim.hangars[docked].player_stocks[g_my_pid], &g_sim.players[g_my_pid]);
            sim_enter_hangar(&g_sim, g_my_pid, docked);

            uint8_t enter_pkt = PKT_CLIENT_ENTER_HANGAR;
            net_send_to(&g_sock, &enter_pkt, 1, &g_srv_addr);
            g_mode = MODE_EDITOR;
        } else if (g_mode == MODE_EDITOR) {
            send_blueprint();
            g_mode = MODE_FLIGHT;
        }
    }


    if (g_mode == MODE_FLIGHT && g_sim_ready && IsKeyPressed(KEY_R)) {
        uint8_t respawn_pkt = PKT_CLIENT_RESPAWN;
        net_send_to(&g_sock, &respawn_pkt, 1, &g_srv_addr);
    }

ClientInputPacket input = {0};
input.pkt_type = PKT_CLIENT_INPUT;
if (g_sim_ready) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        input.ack_revisions[i] = g_sim.players[i].ship_revision;
    }
}

    if (g_mode == MODE_FLIGHT) {
        if (IsKeyDown(KEY_W))      input.move_y = -1.0f;
        else if (IsKeyDown(KEY_S)) input.move_y =  1.0f;
        else if (IsKeyDown(KEY_A)) input.move_x = -1.0f;
        else if (IsKeyDown(KEY_D)) input.move_x =  1.0f;
        else if (IsKeyDown(KEY_Q)) input.torque = -1.0f;
        else if (IsKeyDown(KEY_E)) input.torque =  1.0f;
        if (IsKeyDown(KEY_SPACE))  input.fire = 1;
    } else {
        editor_update(&g_editor, editor_center, editor_cell_px);
    }

    // Применяем свои кнопки локально мгновенно (без ожидания ответа сервера!)
    if (g_sim_ready) {
        g_sim.players[g_my_pid].last_input = input;
        sim_step(&g_sim, (1.0f / 60.0f) * SIM_TIME_SCALE);
    }

    net_send_to(&g_sock, &input, sizeof(input), &g_srv_addr);

    BeginDrawing();
    ClearBackground((Color){18, 22, 28, 255});

    if (g_mode == MODE_FLIGHT) {
        render_sim_flight_scene(&g_sim, g_sim_ready, g_my_pid, g_next_income_sec);
    } else {
        render_editor_scene(&g_editor, editor_center, editor_cell_px);
    }

    EndDrawing();
}

int main(int argc, char** argv) {
    const char* server_ip = (argc > 1) ? argv[1] : "127.0.0.1";
    uint16_t server_port = (argc > 2) ? (uint16_t)atoi(argv[2]) : SERVER_PORT;

    if (!net_resolve_addr(server_ip, server_port, &g_srv_addr)) {
        fprintf(stderr, "Invalid server IP: %s\n", server_ip);
        return 1;
    }

    if (!net_open_client(&g_sock)) {
        fprintf(stderr, "Failed to open client socket\n");
        return 1;
    }

    SetRandomSeed((unsigned int)time(NULL));
    InitWindow(1280, 720, "MomentumC");
    editor_init(&g_editor);

#ifdef __EMSCRIPTEN__
    emscripten_run_script(
        "window.addEventListener('keydown', function(e) {"
        "  if (e.key === 'Tab' || e.key === ' ') e.preventDefault();"
        "});"
    );
    emscripten_set_main_loop(update_draw_frame, 60, 1);
#else
    SetTargetFPS(60);
    while (!WindowShouldClose()) {
        update_draw_frame();
    }
#endif

    if (g_sim_ready) sim_destroy(&g_sim);
    net_close(&g_sock);
    CloseWindow();
    return 0;
}

