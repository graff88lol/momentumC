#pragma once

#include "protocol.h"
#include "editor.h"

void render_net_flight_scene(const ServerStatePacket* state, bool connected);
void render_editor_scene(const ShipEditor* ed, Vector2 grid_center_px, float cell_size_px);

