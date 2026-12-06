#pragma once

#include "sim.h"
#include <stdint.h>
#include <stdbool.h>

void server_ui_init(void);
void server_ui_shutdown(void);
void server_ui_log(const char* fmt, ...);

// Возвращает false, если оператор нажал 'q' / ESC для остановки сервера
bool server_ui_update_and_draw(const SimWorld* sim, uint16_t port, uint32_t sim_tick,
                               float next_income_sec, const double* last_seen_ago,
                               bool* out_regen_world);

