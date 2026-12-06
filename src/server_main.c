#include "protocol.h"
#include "net.h"
#include "sim.h"
#include "server_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    struct sockaddr_in addr;
    double last_seen;
    uint16_t ack_revisions[MAX_PLAYERS];
} ServerNetPeer;

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static int find_or_register_player(SimWorld* sim, ServerNetPeer* peers, const struct sockaddr_in* from, double t) {
    // 1. Поиск уже подключённого игрока (НЕ трогаем его корабль!)
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (sim->players[i].connected &&
            peers[i].addr.sin_addr.s_addr == from->sin_addr.s_addr &&
            peers[i].addr.sin_port == from->sin_port) {
            peers[i].last_seen = t;
            return i;
        }
    }
    // 2. Регистрация нового игрока (ставим его в ангар только ОДИН раз при входе!)
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (!sim->players[i].connected) {
            memset(&sim->players[i], 0, sizeof(SimPlayer));
            memset(&peers[i], 0, sizeof(ServerNetPeer));

            sim->players[i].connected = true;
            sim->players[i].in_hangar = false;
            sim->players[i].current_hangar_id = i % HANGAR_COUNT;
            sim->players[i].spawn_pos = sim->spawn_points[i % MAX_PLAYERS];

            peers[i].addr = *from;
            peers[i].last_seen = t;

            for (int h = 0; h < HANGAR_COUNT; h++) {
                sim->hangars[h].player_stocks[i] = (HangarStock){5, 5, 5};
            }

            sim_build_default_ship(sim, i);
            sim_enter_hangar(sim, i, i % HANGAR_COUNT);
            server_ui_log("Player #%d connected in Hangar #%d!", i + 1, (i % HANGAR_COUNT) + 1);
            return i;
        }
    }
    return -1;
}

int main(int argc, char** argv) {
    uint32_t seed = (uint32_t)time(NULL);
    srand(seed);
    uint16_t port = (argc > 1) ? (uint16_t)atoi(argv[1]) : SERVER_PORT;

    UdpSocket sock;
    if (!net_open_server(&sock, port)) {
        fprintf(stderr, "Failed to bind UDP port %u\n", port);
        return 1;
    }

    SimWorld sim;
    sim_init(&sim, seed);
    ServerNetPeer peers[MAX_PLAYERS] = {0};

    server_ui_init();
    server_ui_log("Server started on UDP :%u (WS :8080)", port);
    server_ui_log("Packet size: %zuB (base %zuB)",
                  sizeof(ServerStatePacket), offsetof(ServerStatePacket, blueprints));

    const float tick_dt = 1.0f / 60.0f;
    const float sim_dt  = tick_dt * SIM_TIME_SCALE;
    double start_time = now_sec();
    double last_income_time = start_time;
    uint32_t sim_tick = 0;
    uint8_t recv_buf[4096];

    while (1) {
        double frame_start = now_sec();

        if (frame_start - last_income_time >= RESOURCE_TICK_SEC) {
            last_income_time += RESOURCE_TICK_SEC;
            for (int p = 0; p < MAX_PLAYERS; p++) {
                if (!sim.players[p].connected) continue;
                for (int h = 0; h < HANGAR_COUNT; h++) {
                    sim.hangars[h].player_stocks[p].steel += 1;
                    sim.hangars[h].player_stocks[p].mech  += 1;
                    sim.hangars[h].player_stocks[p].fuel  += 1;
                }
            }
            server_ui_log("+1 resource added to all hangars");
        }

        struct sockaddr_in from;
        int bytes;
        while ((bytes = net_recv_from(&sock, recv_buf, sizeof(recv_buf), &from)) > 0) {
            int pid = find_or_register_player(&sim, peers, &from, frame_start);
            if (pid < 0) continue;

            uint8_t pkt_type = recv_buf[0];
            if (pkt_type == PKT_CLIENT_INPUT && bytes >= (int)sizeof(ClientInputPacket)) {
                memcpy(&sim.players[pid].last_input, recv_buf, sizeof(ClientInputPacket));
                memcpy(peers[pid].ack_revisions, sim.players[pid].last_input.ack_revisions, sizeof(peers[pid].ack_revisions));
            } else if (pkt_type == PKT_CLIENT_ENTER_HANGAR) {
                int docked = sim_get_docked_hangar(&sim, pid);
                if (docked >= 0) {
                    sim_enter_hangar(&sim, pid, docked);
                    server_ui_log("Player #%d entered Hangar #%d", pid + 1, docked + 1);
                }
            } else if (pkt_type == PKT_CLIENT_RESPAWN) {
                sim_respawn_player(&sim, pid);
                server_ui_log("Player #%d respawned at Hangar #%d", pid + 1, sim.players[pid].current_hangar_id + 1);
            } else if (pkt_type == PKT_CLIENT_BLUEPRINT && bytes >= (int)sizeof(ClientBlueprintPacket)) {
                ClientBlueprintPacket* bp_pkt = (ClientBlueprintPacket*)recv_buf;
                int hid = bp_pkt->hangar_id;
                if (sim.players[pid].in_hangar && hid >= 0 && hid < HANGAR_COUNT && hid == sim.players[pid].current_hangar_id) {
                    sim.hangars[hid].player_stocks[pid] = bp_pkt->updated_stock;
                    sim.players[pid].in_hangar = false;
                    sim.players[pid].spawn_pos = sim.hangars[hid].pos;
                    sim_build_player_ship(&sim, pid, sim.hangars[hid].pos, bp_pkt->blocks, bp_pkt->block_count);
                    server_ui_log("Player #%d launched from Hangar #%d", pid + 1, hid + 1);
                }
            }
        }

        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (sim.players[i].connected && (frame_start - peers[i].last_seen) > 10.0) {
                if (b2Body_IsValid(sim.players[i].body_id)) b2DestroyBody(sim.players[i].body_id);
                memset(&sim.players[i], 0, sizeof(SimPlayer));
                server_ui_log("Player #%d timed out", i + 1);
            }
        }

        sim_step(&sim, sim_dt);
        sim_tick++;

        for (int target = 0; target < MAX_PLAYERS; target++) {
            if (!sim.players[target].connected) continue;

            ServerStatePacket state = {0};
            state.pkt_type = PKT_SERVER_STATE;
            state.your_player_id = (uint8_t)target;
            state.world_seed = sim.world_seed;
            state.sim_tick = sim_tick;
            state.next_income_sec = (float)(RESOURCE_TICK_SEC - (frame_start - last_income_time));

            for (int h = 0; h < HANGAR_COUNT; h++) {
                state.my_hangar_stocks[h] = sim.hangars[h].player_stocks[target];
            }

            bool need_bp = false;
            for (int i = 0; i < MAX_PLAYERS; i++) {
                SimPlayer* sp = &sim.players[i];
                NetShipSync* ns = &state.ships[i];
                ns->connected = sp->connected ? 1 : 0;
                ns->in_hangar = sp->in_hangar ? 1 : 0;
                ns->current_hangar_id = (uint8_t)sp->current_hangar_id;
                ns->last_input = sp->last_input;
                ns->ship_revision = sp->ship_revision;

                if (sp->connected && !sp->in_hangar && b2Body_IsValid(sp->body_id)) {
                    b2Vec2 pos = b2Body_GetPosition(sp->body_id);
                    b2Vec2 vel = b2Body_GetLinearVelocity(sp->body_id);
                    b2Rot rot = b2Body_GetRotation(sp->body_id);
                    ns->pos_x = pos.x;
                    ns->pos_y = pos.y;
                    ns->vel_x = vel.x;
                    ns->vel_y = vel.y;
                    ns->angle = b2Rot_GetAngle(rot);
                    ns->ang_vel = b2Body_GetAngularVelocity(sp->body_id);
                }

                uint16_t mask = 0;
                for (int b = 0; b < sp->block_count && b < MAX_BLOCKS; b++) {
                    if (sp->blocks[b].active) mask |= (uint16_t)(1u << b);
                    ns->block_hp[b] = (uint8_t)sp->blocks[b].hp;
                }
                ns->active_mask = mask;

                if (sp->connected && peers[target].ack_revisions[i] != sp->ship_revision) {
                    need_bp = true;
                }
            }

            size_t send_len = offsetof(ServerStatePacket, blueprints);
            if (need_bp) {
                state.includes_blueprints = 1;
                for (int i = 0; i < MAX_PLAYERS; i++) {
                    SimPlayer* sp = &sim.players[i];
                    state.blueprints[i].revision = sp->ship_revision;
                    state.blueprints[i].block_count = (uint8_t)sp->block_count;
                    for (int b = 0; b < sp->block_count && b < MAX_BLOCKS; b++) {
                        state.blueprints[i].blocks[b] = sp->blocks[b].bp;
                    }
                }
                send_len = sizeof(ServerStatePacket);
            }

            net_send_to(&sock, &state, send_len, &peers[target].addr);
        }

        // Обновление терминального интерфейса ncurses (30 FPS)
        if ((sim_tick % 2) == 0) {
            double idle_times[MAX_PLAYERS] = {0};
            for (int i = 0; i < MAX_PLAYERS; i++) {
                if (sim.players[i].connected) idle_times[i] = frame_start - peers[i].last_seen;
            }

            bool regen_world = false;
            float next_inc = (float)(RESOURCE_TICK_SEC - (frame_start - last_income_time));
            if (!server_ui_update_and_draw(&sim, port, sim_tick, next_inc, idle_times, &regen_world)) {
                break;
            }

            if (regen_world) {
                uint32_t new_seed = (uint32_t)time(NULL) ^ (sim_tick * 2654435761u);
                sim_destroy(&sim);
                sim_init(&sim, new_seed);
                for (int i = 0; i < MAX_PLAYERS; i++) {
                    if (sim.players[i].connected) {
                        sim.players[i].in_hangar = false;
                        sim.players[i].current_hangar_id = i % HANGAR_COUNT;
                        sim.players[i].spawn_pos = sim.spawn_points[i % MAX_PLAYERS];
                        for (int h = 0; h < HANGAR_COUNT; h++) sim.hangars[h].player_stocks[i] = (HangarStock){5, 5, 5};
                        sim_build_default_ship(&sim, i);
                    }
                }
                server_ui_log("World regenerated (seed: %u)", new_seed);
            }
        }

double elapsed = now_sec() - frame_start;
if (elapsed < tick_dt) {
usleep((useconds_t)((tick_dt - elapsed) * 1e6));
}
}
server_ui_shutdown();
sim_destroy(&sim);
net_close(&sock);
return 0;
}
