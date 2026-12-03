#pragma once

#include "ship.h"
#include "editor.h"

void render_flight_scene(const Ship* ships, int ship_count, int active_ship_idx, const Projectile* projs, int max_projs);
void render_editor_scene(const ShipEditor* ed, int active_ship_idx, Vector2 grid_center_px, float cell_size_px);

