#pragma once

#include "editor.h"
#include "protocol.h"

void render_net_flight_scene(const ServerStatePacket* state, bool connected,
                             const uint8_t map_type[WORLD_GRID_H][WORLD_GRID_W],
                             const uint8_t map_hp[WORLD_GRID_H][WORLD_GRID_W]);
void render_editor_scene(const ShipEditor* ed, Vector2 grid_center_px, float cell_size_px);
