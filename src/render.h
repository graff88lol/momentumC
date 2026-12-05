#pragma once

#include "sim.h"
#include "editor.h"

void render_sim_flight_scene(const SimWorld* sim, bool ready, uint8_t my_pid, float next_income_sec);
void render_editor_scene(const ShipEditor* ed, Vector2 grid_center_px, float cell_size_px);
