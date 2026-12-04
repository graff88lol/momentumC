#include "editor.h"
#include "net.h"
#include "protocol.h"
#include "raylib.h"
#include "render.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef enum { MODE_FLIGHT, MODE_EDITOR } GameMode;

static void send_blueprint(UdpSocket* sock, const struct sockaddr_in* srv_addr, const ShipEditor* ed) {
    ClientBlueprintPacket pkt = {0};
    pkt.pkt_type = PKT_CLIENT_BLUEPRINT;
    pkt.hangar_id = (uint8_t)ed->active_hangar_id;
    pkt.updated_stock = ed->hangar_stock;
    pkt.block_count = (uint8_t)ed->count;
    memcpy(pkt.blocks, ed->blocks, sizeof(NetBlueprintBlock) * ed->count);
    net_send_to(sock, &pkt, sizeof(pkt), srv_addr);
}

int main(int argc, char** argv) {
    // Запуск: ./build/client [IP_СЕРВЕРА] [ПОРТ]
    const char* server_ip = (argc > 1) ? argv[1] : "127.0.0.1";
    uint16_t server_port = (argc > 2) ? (uint16_t)atoi(argv[2]) : SERVER_PORT;

    struct sockaddr_in srv_addr;
    if (!net_resolve_addr(server_ip, server_port, &srv_addr)) {
        fprintf(stderr, "Invalid server IP: %s\n", server_ip);
        return 1;
    }

    UdpSocket sock;
    if (!net_open_client(&sock)) {
        fprintf(stderr, "Failed to open client UDP socket\n");
        return 1;
    }

    SetRandomSeed((unsigned int)time(NULL));
    InitWindow(1280, 720, TextFormat("MomentumC Client -> %s:%u", server_ip, server_port));
    SetTargetFPS(60);

    ShipEditor editor;
    editor_init(&editor);

    ServerStatePacket net_state = {0};
    bool has_state = false;
    GameMode mode = MODE_FLIGHT;

    Vector2 editor_center = {640.0f, 380.0f};
    float editor_cell_px = 44.0f;
    uint8_t recv_buf[16384];

    while (!WindowShouldClose()) {
        // 1. Читаем все пришедшие от сервера пакеты состояния (берем самый
        // свежий)
        struct sockaddr_in from;
        int bytes;
        size_t min_pkt_size = offsetof(ServerStatePacket, visible_tiles);
        while ((bytes = net_recv_from(&sock, recv_buf, sizeof(recv_buf), &from)) > 0) {
            if (recv_buf[0] == PKT_SERVER_STATE && (size_t)bytes >= min_pkt_size) {
                memset(&net_state, 0, sizeof(net_state));
                size_t copy_len = ((size_t)bytes < sizeof(net_state)) ? (size_t)bytes : sizeof(net_state);
                memcpy(&net_state, recv_buf, copy_len);
                has_state = true;
            }
        }

        // 2. Переключение Полет <-> Редактор
        // Внутри цикла while (!WindowShouldClose()) в src/client_main.c:
        if (IsKeyPressed(KEY_TAB)) {
            if (mode == MODE_FLIGHT && has_state && net_state.docked_hangar_id >= 0) {
                int hid = net_state.docked_hangar_id;
                editor_enter_hangar(&editor, hid, net_state.hangars[hid].my_stock,
                                    &net_state.ships[net_state.your_player_id]);

                uint8_t enter_pkt = PKT_CLIENT_ENTER_HANGAR;
                net_send_to(&sock, &enter_pkt, 1, &srv_addr);
                mode = MODE_EDITOR;
            } else if (mode == MODE_EDITOR) {
                send_blueprint(&sock, &srv_addr, &editor);
                mode = MODE_FLIGHT;
            }
        }

        if (mode == MODE_FLIGHT && IsKeyPressed(KEY_R)) {
            uint8_t respawn_pkt = PKT_CLIENT_RESPAWN;
            net_send_to(&sock, &respawn_pkt, 1, &srv_addr);
        }

        // 3. Обработка ввода и отправка команд на сервер
        ClientInputPacket input = {0};
        input.pkt_type = PKT_CLIENT_INPUT;

        if (mode == MODE_FLIGHT) {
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
            editor_update(&editor, editor_center, editor_cell_px);
        }

        // Шлем пакет каждый кадр (работает и как heartbeat, чтобы сервер не
        // отключил по таймауту в редакторе)
        net_send_to(&sock, &input, sizeof(input), &srv_addr);

        // 4. Рендер
        BeginDrawing();
        ClearBackground((Color){18, 22, 28, 255});

        if (mode == MODE_FLIGHT) {
            render_net_flight_scene(&net_state, has_state);
        } else {
            render_editor_scene(&editor, editor_center, editor_cell_px);
        }

        EndDrawing();
    }

    net_close(&sock);
    CloseWindow();
    return 0;
}
