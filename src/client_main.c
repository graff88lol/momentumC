#include "raylib.h"
#include "protocol.h"
#include "net.h"
#include "editor.h"
#include "render.h"
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <time.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

typedef enum { MODE_FLIGHT, MODE_EDITOR } GameMode;

static UdpSocket g_sock;
static struct sockaddr_in g_srv_addr;
static ShipEditor g_editor;
static ServerStatePacket g_net_state = {0};
static bool g_has_state = false;
static GameMode g_mode = MODE_FLIGHT;
static uint8_t g_recv_buf[16384];

static void send_blueprint(void) {
    ClientBlueprintPacket pkt = {0};
    pkt.pkt_type = PKT_CLIENT_BLUEPRINT;
    pkt.hangar_id = (uint8_t)g_editor.active_hangar_id;
    pkt.updated_stock = g_editor.hangar_stock;
    pkt.block_count = (uint8_t)g_editor.count;
    memcpy(pkt.blocks, g_editor.blocks, sizeof(NetBlueprintBlock) * g_editor.count);
    net_send_to(&g_sock, &pkt, sizeof(pkt), &g_srv_addr);
}

static void update_draw_frame(void) {
    struct sockaddr_in from;
    int bytes;
    size_t min_pkt_size = offsetof(ServerStatePacket, visible_tiles);

    while ((bytes = net_recv_from(&g_sock, g_recv_buf, sizeof(g_recv_buf), &from)) > 0) {
        if (g_recv_buf[0] == PKT_SERVER_STATE && (size_t)bytes >= min_pkt_size) {
            memset(&g_net_state, 0, sizeof(g_net_state));
            size_t copy_len = ((size_t)bytes < sizeof(g_net_state)) ? (size_t)bytes : sizeof(g_net_state);
            memcpy(&g_net_state, g_recv_buf, copy_len);
            g_has_state = true;
        }
    }

    Vector2 editor_center = {640.0f, 380.0f};
    float editor_cell_px = 44.0f;

    if (IsKeyPressed(KEY_TAB)) {
        if (g_mode == MODE_FLIGHT && g_has_state && g_net_state.docked_hangar_id >= 0) {
            int hid = g_net_state.docked_hangar_id;
            editor_enter_hangar(&g_editor, hid, g_net_state.hangars[hid].my_stock,
                                &g_net_state.ships[g_net_state.your_player_id]);
            uint8_t enter_pkt = PKT_CLIENT_ENTER_HANGAR;
            net_send_to(&g_sock, &enter_pkt, 1, &g_srv_addr);
            g_mode = MODE_EDITOR;
        } else if (g_mode == MODE_EDITOR) {
            send_blueprint();
            g_mode = MODE_FLIGHT;
        }
    }

    if (g_mode == MODE_FLIGHT && IsKeyPressed(KEY_R)) {
        uint8_t respawn_pkt = PKT_CLIENT_RESPAWN;
        net_send_to(&g_sock, &respawn_pkt, 1, &g_srv_addr);
    }

    ClientInputPacket input = {0};
    input.pkt_type = PKT_CLIENT_INPUT;

    if (g_mode == MODE_FLIGHT) {
        if (IsKeyDown(KEY_W))
            input.move_y = -1.0f;
        else if (IsKeyDown(KEY_S))
            input.move_y = 1.0f;
        else if (IsKeyDown(KEY_A))
            input.move_x = -1.0f;
        else if (IsKeyDown(KEY_D))
            input.move_x = 1.0f;
        else if (IsKeyDown(KEY_Q))
            input.torque = -1.0f;
        else if (IsKeyDown(KEY_E))
            input.torque = 1.0f;
        if (IsKeyDown(KEY_SPACE)) input.fire = 1;
    } else {
        editor_update(&g_editor, editor_center, editor_cell_px);
    }

    net_send_to(&g_sock, &input, sizeof(input), &g_srv_addr);

    BeginDrawing();
    ClearBackground((Color){18, 22, 28, 255});

    if (g_mode == MODE_FLIGHT) {
        render_net_flight_scene(&g_net_state, g_has_state);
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
    // В браузере отключим перехват TAB страницей, чтобы TAB открывал редактор
    EM_ASM({
        window.addEventListener(
            "keydown", function(e) {
                if (e.key == = "Tab" || e.key == = " ") e.preventDefault();
            });
    });
    emscripten_set_main_loop(update_draw_frame, 60, 1);
#else
    SetTargetFPS(60);
    while (!WindowShouldClose()) {
        update_draw_frame();
    }
#endif

    net_close(&g_sock);
    CloseWindow();
    return 0;
}
